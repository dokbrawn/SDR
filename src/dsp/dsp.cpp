#include "backend.h"
#include "costas.h"
#include "timing.h"

namespace {

std::vector<cplx> moving_average(const std::vector<cplx> &x, int L) {
    const int N = (int)x.size();
    std::vector<cd> prefix(N + 1, cd(0, 0));
    for (int i = 0; i < N; i++) prefix[i + 1] = prefix[i] + cd(x[i]);

    std::vector<cplx> y(N);
    for (int n = 0; n < N; n++) {
        const int a = std::max(0, n - L / 2);
        const int b = std::min(N, n - L / 2 + L);
        y[n] = cplx(prefix[b] - prefix[a]) / (float)(b - a);
    }
    return y;
}

double estimate_coarse_cfo(const std::vector<cplx> &xd, int a, int b) {
    const int L = b - a;
    int N = 1;
    while (N < 2 * L && N < 8192) N <<= 1;

    std::vector<cd> z(N, cd(0, 0));
    for (int i = 0; i < L && i < N; i++) {
        cd q = cd(xd[a + i]);
        q *= q;
        q *= q;
        z[i] = q;
    }
    fftx(z);

    int best = 0;
    double best_mag = -1.0;
    for (int i = 0; i < N; i++) {
        const double mag = std::abs(z[i]);
        if (mag > best_mag) {
            best_mag = mag;
            best = i;
        }
    }
    const int idx = best > N / 2 ? best - N : best;
    return idx * (FS / N) / 4.0;
}

struct MarkerResult {
    std::vector<float> rho;
    std::vector<cplx> c;
    std::vector<int> pos;
    double best = 0.0, phase = 0.0;
};

MarkerResult find_barker_markers(const std::vector<cplx> &s, double thr) {
    MarkerResult m;
    const int n = (int)s.size();
    const int K = n - NMARK + 1;
    if (K <= 0) return m;

    m.rho.assign(K, 0.f);
    m.c.assign(K, cplx(0, 0));
    std::vector<double> prefix_energy(n + 1, 0.0);
    for (int i = 0; i < n; i++) prefix_energy[i + 1] = prefix_energy[i] + std::norm(s[i]);

    const float h = 0.70710678f;
    for (int k = 0; k < K; k++) {
        cplx acc(0, 0);
        for (int i = 0; i < NMARK; i++) {
            acc += s[k + i] * cplx(BARKER13[i] * h, -BARKER13[i] * h);
        }
        const double e = prefix_energy[k + NMARK] - prefix_energy[k];
        m.c[k] = acc;
        m.rho[k] = e > 0 ? (float)(std::abs(acc) / std::sqrt(e * NMARK)) : 0.f;
    }

    std::vector<int> candidates;
    for (int k = 0; k < K; k++) {
        if (m.rho[k] < thr || k + NPKT > n) continue;
        bool is_peak = true;
        for (int j = std::max(0, k - NPKT / 2); j <= std::min(K - 1, k + NPKT / 2) && is_peak; j++) {
            if (m.rho[j] > m.rho[k] || (m.rho[j] == m.rho[k] && j < k)) is_peak = false;
        }
        if (is_peak) candidates.push_back(k);
    }
    if (candidates.empty()) return m;

    int best_pos = candidates[0];
    for (int k : candidates) {
        if (m.rho[k] > m.rho[best_pos]) best_pos = k;
    }
    for (int k : candidates) {
        int d = ((k - best_pos) % NPKT + NPKT) % NPKT;
        if (d > NPKT / 2) d -= NPKT;
        if (std::abs(d) <= 1) m.pos.push_back(k);
    }

    cplx sum(0, 0);
    for (int k : m.pos) {
        sum += m.c[k];
        m.best = std::max<double>(m.best, m.rho[k]);
    }
    m.phase = std::arg(sum);
    return m;
}

Decoded decode_frames(const std::vector<cplx> &s, const MarkerResult &mk) {
    Decoded d;
    const int m = (int)g_ref.size();
    std::vector<int> neg0(m, 0), neg1(m, 0);
    int ok = 0, tot = 0, frames = 0;

    for (int k : mk.pos) {
        const float amp = std::abs(mk.c[k]);
        if (amp <= 0) continue;
        const cplx rot = std::conj(mk.c[k]) / amp;
        frames++;
        for (int i = 0; i < m; i++) {
            const cplx v = s[k + NMARK + i] * rot;
            const bool n0 = v.real() < 0;
            const bool n1 = v.imag() < 0;
            neg0[i] += n0;
            neg1[i] += n1;
            ok += (n0 == (g_ref[i].real() < 0) && n1 == (g_ref[i].imag() < 0));
            tot++;
        }
    }
    if (!frames) return d;

    std::vector<int> bits(2 * m);
    for (int i = 0; i < m; i++) {
        bits[2 * i] = neg0[i] * 2 > frames;
        bits[2 * i + 1] = neg1[i] * 2 > frames;
    }
    for (int i = 0; i + 8 <= 2 * m; i += 8) {
        int ch = 0;
        for (int j = 0; j < 8; j++) ch = (ch << 1) | bits[i + j];
        d.text += (ch >= 32 && ch < 127) ? (char)ch : '?';
    }
    d.match = 100.0 * ok / tot;
    d.nerr = tot - ok;
    d.n = tot;
    return d;
}

std::vector<float> build_envelope(const std::vector<cplx> &x, Result &r) {
    const int N = (int)x.size();

    float dc_i = 0.f, dc_q = 0.f;
    if (N > 0) {
        std::vector<float> tmp(N);
        for (int i = 0; i < N; i++) tmp[i] = x[i].real();
        std::nth_element(tmp.begin(), tmp.begin() + N / 2, tmp.end());
        dc_i = tmp[N / 2];

        for (int i = 0; i < N; i++) tmp[i] = x[i].imag();
        std::nth_element(tmp.begin(), tmp.begin() + N / 2, tmp.end());
        dc_q = tmp[N / 2];
    }

    const cplx dc_median(dc_i, dc_q);
    double peak = 0.0;
    int clip_count = 0;
    std::vector<cplx> abs_buf(N);

    for (int i = 0; i < N; i++) {
        abs_buf[i] = cplx(std::abs(x[i] - dc_median), 0.f);
        const double mag = std::max(std::fabs(x[i].real()), std::fabs(x[i].imag()));
        peak = std::max(peak, mag);
        if (mag >= CLIP_LEVEL) clip_count++;
    }
    r.peak = peak;
    r.clip = N ? 100.0 * clip_count / N : 0.0;

    const std::vector<cplx> env_c = moving_average(abs_buf, 20);
    std::vector<float> env(N);
    for (int i = 0; i < N; i++) env[i] = env_c[i].real();
    return env;
}

std::vector<std::pair<int, int>> detect_bursts(const std::vector<float> &env, float &emax) {
    std::vector<std::pair<int, int>> bursts;
    const int N = (int)env.size();
    if (N < 2 * TTI) return bursts;

    emax = *std::max_element(env.begin(), env.end());
    std::vector<float> srt(env);
    std::nth_element(srt.begin(), srt.begin() + N / 10, srt.end());
    const float noise_floor = srt[N / 10];
    if (!(emax > 30.f && emax > 5.f * noise_floor)) return bursts;

    const float thr = 0.3f * emax;
    for (int i = 0; i < N;) {
        if (env[i] > thr) {
            const int a = i;
            while (i < N && env[i] > thr) i++;
            const int len = i - a;
            if (a >= 20 && i <= N - 20 && len >= BURST_LEN * 0.85 && len <= BURST_LEN * 1.15) {
                bursts.push_back({a, i});
            }
        } else {
            i++;
        }
    }
    return bursts;
}

double process_burst(const std::vector<cplx> &y, int a, int b, bool is_last,
                     const Params &p, Result &r, std::vector<cplx> &out_syms) {
    const int N = (int)y.size();
    const int i0 = a + 3 * SPS;
    const int i1 = b - 3 * SPS;

    double es[SPS] = {0};
    int ec[SPS] = {0};
    for (int i = i0; i < i1; i++) {
        const int o = (i - i0) % SPS;
        es[o] += std::norm(y[i]);
        ec[o]++;
    }
    double en[SPS] = {0};
    double emx = 0.0;
    int best = 0;
    for (int o = 0; o < SPS; o++) {
        en[o] = ec[o] ? es[o] / ec[o] : 0.0;
        if (en[o] > emx) {
            emx = en[o];
            best = o;
        }
    }
    if (is_last) {
        for (int o = 0; o < SPS; o++) r.energy[o] = emx > 0 ? en[o] / emx : 0.0;
        r.best = best;
    }

    const int off = p.auto_off ? best : std::clamp(p.offset, 0, SPS - 1);
    std::vector<cplx> syms;
    std::vector<int> pos;

    if (p.sync == 0) {
        for (int i = i0 + off; i < i1; i += SPS) {
            syms.push_back(y[i]);
            pos.push_back(i);
        }
    } else {
        SyncOut so;
        TimingPLL pll;
        if (p.sync == 2) {
            pll.run(y, i0, i1, SPS, p.sync - 1, p.bloop, p.zeta, p.gd, off, so);
        } else {
            const int s0 = std::max(0, i0 - 3);
            std::vector<cplx> yb(y.begin() + s0, y.begin() + i1);
            cd m4(0, 0);
            for (int i = i0 - s0; i < (int)yb.size(); i++) {
                const cd q = cd(yb[i]) * cd(yb[i]);
                m4 += q * q;
            }
            if (std::norm(m4) > 0.0) {
                const double phi = (std::arg(m4) - M_PI) / 4.0;
                const cplx rot((float)std::cos(-phi), (float)std::sin(-phi));
                for (auto &v : yb) v *= rot;
            }
            pll.run(yb, i0 - s0, (int)yb.size(), SPS, p.sync - 1, p.bloop, p.zeta, p.gd, off, so);
            for (int &q : so.pos) q += s0;
        }
        syms = std::move(so.s);
        pos = std::move(so.pos);
        if (is_last) {
            r.ted_err = std::move(so.err);
            r.mu = std::move(so.mu);
        }
    }

    for (int q : pos) {
        if (q >= 0 && q < N) {
            r.sx.push_back((float)q);
            r.sy.push_back(y[q].real());
        }
    }
    if (syms.size() < (size_t)NPKT) return 0.0;

    std::vector<cplx> cor = std::move(syms);
    double fine = 0.0;
    if (p.comp_cfo) {
        CostasOut co;
        CostasPLL cpll;
        std::vector<cplx> norm_syms = cor;
        double pw2 = 0.0;
        for (const auto &v : norm_syms) pw2 += std::norm(v);
        pw2 = std::sqrt(pw2 / norm_syms.size());
        if (pw2 > 0.0) {
            for (auto &v : norm_syms) v /= (float)pw2;
        }
        cpll.run(norm_syms, p.cfo_bloop, p.cfo_zeta, co);
        cor = std::move(co.s);
        fine = co.freq_hz;
        if (is_last) {
            r.fine_hz = fine;
            r.phase_deg = co.phase_deg;
        }
    }

    const MarkerResult mk = find_barker_markers(cor, p.mark_thr);
    if (is_last) {
        r.dec = decode_frames(cor, mk);
        r.corr = mk.rho;
        r.mark_pos = mk.pos;
        r.nframes = (int)mk.pos.size();
        r.mark_best = mk.best;
        r.mark_deg = mk.phase * 180.0 / M_PI;
    }
    if (!mk.pos.empty()) {
        const cplx rot((float)std::cos(-mk.phase), (float)std::sin(-mk.phase));
        for (auto &v : cor) v *= rot;
    }
    out_syms.insert(out_syms.end(), cor.begin(), cor.end());
    return fine;
}

}

void process(const std::vector<cplx> &x, const Params &p, Result &r) {
    const int N = (int)x.size();
    r = Result();

    const std::vector<float> env = build_envelope(x, r);
    float emax = 0.f;
    const auto bursts = detect_bursts(env, emax);
    if (bursts.empty()) return;

    cd dc(0, 0);
    int noise_samples = 0;
    for (int i = 0; i < N; i++) {
        if (env[i] < 0.15f * emax) {
            dc += cd(x[i]);
            noise_samples++;
        }
    }
    dc = (p.remove_dc && noise_samples >= 50) ? (dc / (double)noise_samples) : cd(0, 0);
    r.dc_re = dc.real();
    r.dc_im = dc.imag();

    std::vector<cplx> xd(N);
    for (int i = 0; i < N; i++) xd[i] = x[i] - cplx(dc);

    if (p.comp_cfo) {
        double coarse = 0.0;
        for (const auto &bu : bursts) {
            coarse += estimate_coarse_cfo(xd, bu.first + 3 * SPS, bu.second - 3 * SPS);
        }
        coarse /= bursts.size();
        r.coarse_hz = coarse;
        for (int i = 0; i < N; i++) {
            const double ph = -2.0 * M_PI * coarse * i / FS;
            xd[i] *= cplx((float)std::cos(ph), (float)std::sin(ph));
        }
    }

    const std::vector<cplx> y = moving_average(xd, SPS);
    r.mfi.resize(N);
    r.mfq.resize(N);
    for (int i = 0; i < N; i++) {
        r.mfi[i] = y[i].real();
        r.mfq[i] = y[i].imag();
    }

    std::vector<cplx> all_syms;
    double last_fine = 0.0;
    for (size_t bi = 0; bi < bursts.size(); bi++) {
        const int a = bursts[bi].first;
        const int b = bursts[bi].second;
        r.edges.push_back(a);
        r.edges.push_back(b);
        last_fine = process_burst(y, a, b, bi + 1 == bursts.size(), p, r, all_syms);
    }
    if (all_syms.empty()) return;

    double pw = 0.0;
    for (const auto &v : all_syms) pw += std::norm(v);
    pw = std::sqrt(pw / all_syms.size());
    if (pw <= 0.0) return;

    double e2 = 0.0;
    const float k = 0.70710678f;
    for (const auto &v : all_syms) {
        const cplx u = v / (float)pw;
        r.px.push_back(u.real());
        r.py.push_back(u.imag());
        const cplx ideal(u.real() >= 0 ? k : -k, u.imag() >= 0 ? k : -k);
        e2 += std::norm(u - ideal);
    }
    if (p.comp_cfo) r.evm = 100.0 * std::sqrt(e2 / all_syms.size());
    r.cfo_hz = r.coarse_hz + last_fine;
    r.nbursts = (int)bursts.size();
    r.nsym = (int)all_syms.size();
    r.signal = true;
}
