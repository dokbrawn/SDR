#include "backend.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <random>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

TxData g_tx;
std::vector<cplx> g_ref;

static std::vector<cplx> build_packet() {
    std::vector<cplx> pkt;
    const float k = 0.70710678f;
    for (int i = 0; i < NMARK; i++) {
        const cplx sym(BARKER13[i] * k, BARKER13[i] * k);
        for (int j = 0; j < SPS; j++) pkt.push_back(sym);
    }
    for (const char *c = NAME; *c; c++) {
        for (int bit = 7; bit >= 1; bit -= 2) {
            const int b0 = ((unsigned char)*c >> bit) & 1;
            const int b1 = ((unsigned char)*c >> (bit - 1)) & 1;
            const cplx sym(b0 ? -k : k, b1 ? -k : k);
            for (int j = 0; j < SPS; j++) pkt.push_back(sym);
        }
    }
    return pkt;
}

void init_tx() {
    const std::vector<cplx> pkt = build_packet();
    g_ref.clear();
    for (int k = 0; k < NSYM; k++) g_ref.push_back(pkt[(NMARK + k) * SPS]);

    g_tx.wave.assign(2 * TTI, cplx(0, 0));
    int at = 0;
    for (int i = (NPKT - GUARD) * SPS; i < PKT; i++) g_tx.wave[at++] = pkt[i];
    for (int r = 0; r < REPS; r++) {
        std::copy(pkt.begin(), pkt.end(), g_tx.wave.begin() + at);
        at += PKT;
    }
    for (int i = 0; i < GUARD * SPS; i++) g_tx.wave[at++] = pkt[i];

    auto quantize_cs16 = [](float v) -> int16_t {
        const long t = std::lround(v * TX_AMP) * (1L << TX_SHIFT);
        return (int16_t)std::clamp(t, -32768L, 32767L);
    };
    g_tx.pk.assign(2 * TTI, 0);
    for (int i = 0; i < TTI; i++) {
        g_tx.pk[2 * i] = quantize_cs16(g_tx.wave[i].real());
        g_tx.pk[2 * i + 1] = quantize_cs16(g_tx.wave[i].imag());
    }
}

static void set_err(Shared &S, const std::string &msg) {
    std::lock_guard<std::mutex> lk(S.m);
    S.err = msg;
    S.state = 3;
}

static void push_chunk(Shared &S, const int16_t *iq, int n) {
    std::lock_guard<std::mutex> lk(S.m);
    for (int i = 0; i < n; i++) {
        const size_t pos = (size_t)((S.total + i) % RING);
        S.ring[2 * pos] = iq[2 * i];
        S.ring[2 * pos + 1] = iq[2 * i + 1];
    }
    S.total += n;
}

uint64_t snapshot(Shared &S, std::vector<cplx> &x) {
    std::lock_guard<std::mutex> lk(S.m);
    const uint64_t cnt = std::min<uint64_t>(SNAP, S.total);
    const uint64_t start = S.total - cnt;
    x.resize(cnt);
    for (uint64_t i = 0; i < cnt; i++) {
        const size_t pos = (size_t)((start + i) % RING);
        x[i] = cplx(S.ring[2 * pos], S.ring[2 * pos + 1]);
    }
    return start;
}

static void record_step(Shared &S, FILE *&f, const int16_t *iq, int n) {
    const bool want = S.rec_req.load();
    if (want && !f) {
        f = fopen("rx_gui_rec.pcm", "wb");
        if (!f) {
            S.rec_req = false;
            set_err(S, std::string("Не удалось открыть rx_gui_rec.pcm: ") + strerror(errno));
            return;
        }
    }
    if (!want && f) {
        fclose(f);
        f = nullptr;
    }
    if (f && fwrite(iq, sizeof(int16_t), (size_t)2 * n, f) != (size_t)2 * n) {
        fclose(f);
        f = nullptr;
        S.rec_req = false;
        set_err(S, "Ошибка записи rx_gui_rec.pcm");
    }
}

namespace {

struct Proc {
    pid_t pid = -1;
    int log_fd = -1;
    std::string role;
    bool active = false;
    bool ready = false;
    bool dead = false;
    int status = 0;
    std::string linebuf;
    std::deque<std::string> tail;
};

void close_fd(int &fd) {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

std::string backend_path() {
    if (const char *e = getenv("PLUTO_MAIN")) return e;
    char buf[4096];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = 0;
        const std::string p(buf);
        const size_t k = p.rfind('/');
        if (k != std::string::npos) {
            const std::string dir = p.substr(0, k + 1);
            if (access((dir + "pluto_link").c_str(), X_OK) == 0) return dir + "pluto_link";
            if (access((dir + "main").c_str(), X_OK) == 0) return dir + "main";
            return dir + "pluto_link";
        }
    }
    return "./pluto_link";
}

bool spawn_proc(Proc &p, const std::string &dir, const std::vector<std::string> &args,
                const char *role, std::string &why) {
    std::vector<char *> argv;
    for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);

    int lg[2];
    if (pipe2(lg, O_CLOEXEC) != 0) {
        why = std::string("pipe: ") + strerror(errno);
        return false;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        why = std::string("fork: ") + strerror(errno);
        close(lg[0]);
        close(lg[1]);
        return false;
    }
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGINT);
        if (chdir(dir.c_str()) != 0) _exit(126);
        const int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (nul >= 0) {
            dup2(nul, 0);
            if (nul > 2) close(nul);
        }
        dup2(lg[1], 1);
        dup2(lg[1], 2);
        execv(argv[0], argv.data());
        _exit(127);
    }
    close(lg[1]);
    fcntl(lg[0], F_SETFL, fcntl(lg[0], F_GETFL) | O_NONBLOCK);
    p = Proc();
    p.pid = pid;
    p.log_fd = lg[0];
    p.role = role;
    p.active = true;
    return true;
}

void proc_read_log(Proc &p) {
    if (p.log_fd < 0) return;
    char tmp[1024];
    for (int it = 0; it < 16; it++) {
        const ssize_t n = read(p.log_fd, tmp, sizeof(tmp));
        if (n <= 0) {
            if (n == 0) close_fd(p.log_fd);
            return;
        }
        for (ssize_t i = 0; i < n; i++) {
            if (tmp[i] != '\n') {
                if (p.linebuf.size() < 400) p.linebuf.push_back(tmp[i]);
                continue;
            }
            if (p.linebuf.find("Start Full-Duplex Loop") != std::string::npos) p.ready = true;
            if (!p.linebuf.empty()) {
                p.tail.push_back(p.linebuf);
                if (p.tail.size() > 8) p.tail.pop_front();
            }
            p.linebuf.clear();
        }
    }
}

void proc_poll_exit(Proc &p) {
    if (!p.active || p.dead) return;
    int st = 0;
    if (waitpid(p.pid, &st, WNOHANG) == p.pid) {
        p.dead = true;
        p.status = st;
    }
}

std::string describe_exit(const Proc &p) {
    std::string s = p.role + ": процесс pluto_link завершился";
    if (WIFEXITED(p.status)) {
        const int c = WEXITSTATUS(p.status);
        s += (c == 127) ? " (не удалось запустить)" : " с кодом " + std::to_string(c);
    } else if (WIFSIGNALED(p.status)) {
        s += " по сигналу " + std::to_string(WTERMSIG(p.status));
    }
    const size_t from = p.tail.size() > 3 ? p.tail.size() - 3 : 0;
    for (size_t i = from; i < p.tail.size(); i++) s += (i == from ? ". " : " | ") + p.tail[i];
    return s;
}

std::vector<std::string> find_plutos(std::string &err) {
    std::vector<std::string> uris;
    FILE *f = popen("SoapySDRUtil --find=\"driver=plutosdr\" 2>/dev/null", "r");
    if (!f) {
        err = "не удалось запустить SoapySDRUtil";
        return uris;
    }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        const char *k = strstr(line, "uri = ");
        if (!k) continue;
        std::string u(k + 6);
        while (!u.empty() && (u.back() == '\n' || u.back() == '\r' || u.back() == ' ')) u.pop_back();
        if (!u.empty()) uris.push_back(u);
    }
    const int rc = pclose(f);
    if (rc != 0 && uris.empty()) err = "SoapySDRUtil завершился с ошибкой";
    std::sort(uris.begin(), uris.end());
    uris.erase(std::unique(uris.begin(), uris.end()), uris.end());
    return uris;
}

bool write_tx_file(const std::string &path) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    const size_t n = g_tx.pk.size();
    const bool ok = fwrite(g_tx.pk.data(), sizeof(int16_t), n, f) == n;
    return fclose(f) == 0 && ok;
}

std::string fmt1(double v) {
    char b[32];
    snprintf(b, sizeof(b), "%.1f", v);
    return b;
}

struct SessionIO {
    Shared &S;
    Proc rx, tx;
    int rx_fifo = -1, tx_fifo = -1;
    std::vector<int16_t> sbuf = std::vector<int16_t>(2 * 16384);
    size_t have = 0;
    FILE *rec = nullptr;
    explicit SessionIO(Shared &s) : S(s) {}
};

void pump_io(SessionIO &io) {
    proc_read_log(io.rx);
    proc_read_log(io.tx);
    char junk[4096];
    while (read(io.tx_fifo, junk, sizeof(junk)) > 0) {}
    for (int it = 0; it < 16; it++) {
        const ssize_t n = read(io.rx_fifo, (uint8_t *)io.sbuf.data() + io.have,
                               io.sbuf.size() * sizeof(int16_t) - io.have);
        if (n <= 0) break;
        io.have += (size_t)n;
        const size_t frames = io.have / 4;
        if (!frames) continue;
        push_chunk(io.S, io.sbuf.data(), (int)frames);
        record_step(io.S, io.rec, io.sbuf.data(), (int)frames);
        const size_t used = frames * 4;
        memmove(io.sbuf.data(), (uint8_t *)io.sbuf.data() + used, io.have - used);
        io.have -= used;
    }
    proc_poll_exit(io.rx);
    proc_poll_exit(io.tx);
}

void halt_proc(SessionIO &io, Proc &p) {
    if (!p.active) return;
    kill(p.pid, SIGINT);
    for (int phase = 0; phase < 3 && !p.dead; phase++) {
        const int ticks = (phase == 0) ? 100 : 40;
        for (int i = 0; i < ticks && !p.dead; i++) {
            pump_io(io);
            if (!p.dead) usleep(50000);
        }
        if (!p.dead) kill(p.pid, phase == 0 ? SIGTERM : SIGKILL);
    }
    if (!p.dead) {
        int st = 0;
        waitpid(p.pid, &st, 0);
        p.dead = true;
    }
    close_fd(p.log_fd);
    p.active = false;
}

bool launch_worker(Proc &p, const std::string &dir, const std::string &be,
                   const char *mode, const std::string &uri, double g_tx_db, double g_rx_db,
                   const char *role, std::string &why) {
    for (int t = 0; t < 3; t++) {
        if (spawn_proc(p, dir, {be, mode, uri, fmt1(g_tx_db), fmt1(g_rx_db)}, role, why)) return true;
        usleep(200000);
    }
    return false;
}

}

static void sim_loop(Shared &S) {
    std::mt19937 rng(1);
    std::normal_distribution<float> nd(0.f, 1.f);
    std::vector<int16_t> buf(2 * TTI);
    uint64_t n = 0, k = 0;
    const double cfo = 3155.0;
    FILE *rec = nullptr;
    auto next = std::chrono::steady_clock::now();

    while (!S.stop) {
        const double g = S.gain_req.load(), gt = S.tx_gain_req.load();
        const bool on = S.tx_req.load();
        const float amp = 40.f * (float)std::pow(10.0, (g - 20.0) / 20.0)
                        * (float)std::pow(10.0, (gt - 30.0) / 20.0);
        const float sigma = 0.5f * (float)std::pow(10.0, (g - 20.0) / 45.0);

        for (int i = 0; i < TTI; i++, n++) {
            cplx s = (on && k % 2 == 0) ? g_tx.wave[i] * amp : cplx(0, 0);
            const double ph = 2.0 * M_PI * cfo * (double)n / FS + 0.5;
            s *= cplx((float)std::cos(ph), (float)std::sin(ph));
            s += cplx(-5.7f, -6.6f) + sigma * cplx(nd(rng), nd(rng));
            buf[2 * i] = (int16_t)std::clamp(std::lround(s.real()), -2048L, 2047L);
            buf[2 * i + 1] = (int16_t)std::clamp(std::lround(s.imag()), -2048L, 2047L);
        }
        k++;
        push_chunk(S, buf.data(), TTI);
        record_step(S, rec, buf.data(), TTI);
        next += std::chrono::microseconds(TTI);
        const auto now = std::chrono::steady_clock::now();
        if (now - next > std::chrono::milliseconds(50)) next = now;
        std::this_thread::sleep_until(next);
    }
    if (rec) fclose(rec);
}

void session_thread(Shared &S, Config cfg) {
    if (cfg.sim) {
        {
            std::lock_guard<std::mutex> lk(S.m);
            S.note = "симуляция";
        }
        S.state = 2;
        sim_loop(S);
        return;
    }

    const std::string be = backend_path();
    if (access(be.c_str(), X_OK) != 0) {
        set_err(S, "Не найден pluto_link: " + be + ". Соберите его или задайте путь в переменной PLUTO_MAIN.");
        return;
    }

    std::string rx_uri = cfg.rx_uri, tx_uri = cfg.tx_uri, note;
    if (rx_uri.empty()) {
        std::string lerr;
        const auto uris = find_plutos(lerr);
        if (S.stop) return;
        if (uris.empty()) {
            set_err(S, "Платы Pluto не найдены (поиск через SoapySDRUtil). Проверьте USB-кабель и права доступа (udev)." +
                           (lerr.empty() ? std::string() : " " + lerr));
            return;
        }
        rx_uri = uris[cfg.swap && uris.size() > 1 ? 1 : 0];
        if (uris.size() >= 2) {
            tx_uri = uris[cfg.swap ? 0 : 1];
            note = "найдено плат: " + std::to_string(uris.size());
            if (uris.size() > 2) note += " (используются первые две)";
        } else {
            note = "найдена одна плата: работает только приём";
        }
    } else if (tx_uri.empty()) {
        note = "задана одна плата: работает только приём";
    }
    {
        std::lock_guard<std::mutex> lk(S.m);
        S.rx_uri = rx_uri;
        S.tx_uri = tx_uri;
        S.note = note;
    }

    char tpl[] = "/tmp/pluto_gui_XXXXXX";
    if (!mkdtemp(tpl)) {
        set_err(S, "Не удалось создать рабочий каталог в /tmp");
        return;
    }
    const std::string dir = tpl;
    const std::string f_tx = dir + "/tx_name.pcm";
    const std::string f_rx = dir + "/rx_from_800.pcm";
    const std::string f_tx_rx = dir + "/rx_from_840.pcm";
    SessionIO io(S);
    auto cleanup_dir = [&]() {
        close_fd(io.rx_fifo);
        close_fd(io.tx_fifo);
        unlink(f_tx.c_str());
        unlink(f_rx.c_str());
        unlink(f_tx_rx.c_str());
        rmdir(dir.c_str());
    };

    if (!write_tx_file(f_tx) || mkfifo(f_rx.c_str(), 0600) != 0 || mkfifo(f_tx_rx.c_str(), 0600) != 0) {
        set_err(S, std::string("Не удалось подготовить файлы обмена с main: ") + strerror(errno));
        cleanup_dir();
        return;
    }
    io.rx_fifo = open(f_rx.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    io.tx_fifo = open(f_tx_rx.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (io.rx_fifo < 0 || io.tx_fifo < 0) {
        set_err(S, std::string("Не удалось открыть канал обмена с main: ") + strerror(errno));
        cleanup_dir();
        return;
    }
    fcntl(io.rx_fifo, F_SETPIPE_SZ, 1 << 20);
    fcntl(io.tx_fifo, F_SETPIPE_SZ, 1 << 20);

    const bool has_tx = !tx_uri.empty();
    double g_run = S.gain_req.load(), tg_run = S.tx_gain_req.load();
    std::string fail, why;
    if (!launch_worker(io.rx, dir, be, "rx", rx_uri, 0.0, g_run, "приём", why) ||
        (has_tx && !launch_worker(io.tx, dir, be, "tx", tx_uri, tg_run, 30.0, "передача", why))) {
        fail = "Не удалось запустить main: " + why;
    }

    auto t0 = std::chrono::steady_clock::now();
    bool all_ready = false;
    while (!S.stop && fail.empty()) {
        pump_io(io);
        const double g = S.gain_req.load(), tg = S.tx_gain_req.load();
        const bool txr = S.tx_req.load();

        if (io.rx.active && g != g_run) {
            halt_proc(io, io.rx);
            g_run = g;
            all_ready = false;
            t0 = std::chrono::steady_clock::now();
            if (!S.stop && !launch_worker(io.rx, dir, be, "rx", rx_uri, 0.0, g_run, "приём", why)) {
                fail = "Не удалось запустить main: " + why;
            }
        }
        if (has_tx && fail.empty() && !S.stop) {
            if (io.tx.active && (!txr || tg != tg_run)) {
                halt_proc(io, io.tx);
            }
            if (!io.tx.active && txr) {
                tg_run = tg;
                all_ready = false;
                t0 = std::chrono::steady_clock::now();
                if (!launch_worker(io.tx, dir, be, "tx", tx_uri, tg_run, 30.0, "передача", why)) {
                    fail = "Не удалось запустить main: " + why;
                }
            }
        }
        for (Proc *p : {&io.rx, &io.tx}) {
            if (p->active && p->dead && fail.empty()) fail = describe_exit(*p);
        }
        if (!all_ready) {
            if (io.rx.ready && (!has_tx || io.tx.ready || !S.tx_req)) {
                all_ready = true;
                if (S.state.load() != 3) S.state = 2;
            } else if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(30) && fail.empty()) {
                fail = "main не запустился за 30 с";
                for (Proc *p : {&io.rx, &io.tx}) {
                    if (p->active && !p->ready) {
                        fail += ". " + describe_exit(*p);
                        break;
                    }
                }
            }
        }
        {
            std::lock_guard<std::mutex> lk(S.m);
            S.log.clear();
            for (const Proc *p : {&io.rx, &io.tx}) {
                const size_t from = p->tail.size() > 3 ? p->tail.size() - 3 : 0;
                for (size_t i = from; i < p->tail.size(); i++) {
                    S.log.push_back(p->role + ": " + p->tail[i]);
                }
            }
        }
        pollfd pf = {io.rx_fifo, POLLIN, 0};
        poll(&pf, 1, 5);
    }

    if (!fail.empty() && !S.stop) set_err(S, fail);
    halt_proc(io, io.rx);
    halt_proc(io, io.tx);
    if (io.rec) fclose(io.rec);
    cleanup_dir();
}
