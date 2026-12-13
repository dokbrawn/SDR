#include "ui.h"
#include <SDL.h>
#include <cstring>

static const char *kTedShort[] = {"Энергия", "ZC", "Гарднер", "Мюллер и Мюллер"};
static const char *kTedHelp[] = {
    "Выбирается такт с максимальной энергией, дальше он не подстраивается.",
    "ZC (переходы через ноль): нужно 2 и более отсчёта на символ; без компенсации несущей не работает (гл. 6.4).",
    "Гарднер: 2 отсчёта на символ, фаза несущей не нужна; подходит для BPSK и QPSK (гл. 6.4.1).",
    "Мюллер и Мюллер: решающий детектор, формула (6.20), 1 отсчёт на символ; чувствителен к фазе несущей (гл. 6.4.2).",
};

void tape_pull(Shared &S, Ui &u) {
    std::lock_guard<std::mutex> lk(S.m);
    const uint64_t tot = S.total;
    if (tot < u.tape_seen) {
        u.tape_seen = 0;
        u.arch.clear();
        u.arch_base = 0;
        u.arch_cnt = 0;
        u.arch_mi = 32767; u.arch_Mi = -32768;
        u.arch_mq = 32767; u.arch_Mq = -32768;
        u.arch_pm = 0;
        u.marks_ms.clear();
        u.last_edge = 0;
    }
    auto push_arch = [&](int I, int Q) {
        u.arch_mi = std::min<int16_t>(u.arch_mi, (int16_t)I);
        u.arch_Mi = std::max<int16_t>(u.arch_Mi, (int16_t)I);
        u.arch_mq = std::min<int16_t>(u.arch_mq, (int16_t)Q);
        u.arch_Mq = std::max<int16_t>(u.arch_Mq, (int16_t)Q);
        const uint32_t p2 = (uint32_t)(I * I + Q * Q);
        if (p2 > u.arch_pm) u.arch_pm = p2;
        if (++u.arch_cnt == ARCH_STEP) {
            const uint16_t pm = (uint16_t)std::min<double>(65535.0, std::sqrt((double)u.arch_pm));
            u.arch.push_back(ArchBin{u.arch_mi, u.arch_Mi, u.arch_mq, u.arch_Mq, pm});
            if (u.arch.size() > ARCH_MAX) {
                const size_t drop = u.arch.size() - ARCH_MAX;
                u.arch.erase(u.arch.begin(), u.arch.begin() + drop);
                u.arch_base += drop;
            }
            u.arch_cnt = 0;
            u.arch_mi = 32767; u.arch_Mi = -32768;
            u.arch_mq = 32767; u.arch_Mq = -32768;
            u.arch_pm = 0;
        }
    };
    uint64_t from = u.tape_seen;
    if (tot - from > RING) {
        const uint64_t gap_to = tot - RING;
        const uint64_t gap_from = std::max<uint64_t>(from, gap_to > TAPE_MAX ? gap_to - TAPE_MAX : 0);
        for (uint64_t i = gap_from; i < gap_to; i++) {
            const size_t w = (size_t)(i % TAPE_MAX);
            u.tape[2 * w] = 0;
            u.tape[2 * w + 1] = 0;
            push_arch(0, 0);
        }
        from = gap_to;
    }
    for (uint64_t i = from; i < tot; i++) {
        const size_t w = (size_t)(i % TAPE_MAX), rr = (size_t)(i % RING);
        const int16_t I = S.ring[2 * rr], Q = S.ring[2 * rr + 1];
        u.tape[2 * w] = I;
        u.tape[2 * w + 1] = Q;
        push_arch(I, Q);
    }
    u.tape_seen = tot;
    const double cutoff = (double)(u.arch_base * ARCH_STEP) / (FS / 1000.0);
    while (!u.marks_ms.empty() && u.marks_ms.front() < cutoff) u.marks_ms.pop_front();
}

static void tape_decimate(Ui &u, int64_t j0, int64_t j1, int px, int64_t raw_first) {
    const int64_t nvis = j1 - j0;
    if (nvis < 2) {
        u.vx.clear(); u.vi.clear(); u.vq.clear(); u.vm.clear();
        return;
    }
    const int64_t min_step = (j0 < raw_first) ? ARCH_STEP : 1;
    const int64_t step = (j0 >= raw_first && nvis <= 4LL * px) ? 1 : std::max<int64_t>(min_step, nvis / std::max(1, px));
    const int64_t a0 = step > 1 ? (j0 / step) * step : j0;
    const int64_t a1 = step > 1 ? ((j1 + step - 1) / step) * step : j1;
    const int64_t end_s = std::min<int64_t>(a1, (int64_t)u.tape_seen);
    if (a0 == u.c_j0 && a1 == u.c_j1 && end_s == u.c_end && step == u.c_step && px == u.c_px) return;
    u.c_j0 = a0;
    u.c_j1 = a1;
    u.c_end = end_s;
    u.c_step = step;
    u.c_px = px;

    const double kms = FS / 1000.0;
    u.vx.clear();
    u.vi.clear();
    u.vq.clear();
    u.vm.clear();

    if (step == 1 && j0 >= raw_first) {
        for (int64_t j = j0; j < j1; j++) {
            const size_t w = (size_t)(j % TAPE_MAX);
            const int I = u.tape[2 * w], Q = u.tape[2 * w + 1];
            u.vx.push_back((double)j / kms);
            u.vi.push_back(I);
            u.vq.push_back(Q);
            u.vm.push_back(std::hypot((double)I, (double)Q));
        }
        return;
    }

    const int64_t arch_first = (int64_t)(u.arch_base * ARCH_STEP);
    for (int64_t a = a0; a < a1; a += step) {
        const int64_t e = std::min<int64_t>(u.tape_seen, a + step);
        if (e <= arch_first) continue;
        const int64_t s = std::max(a, arch_first);
        int mi = 32767, Mi = -32768, mq = 32767, Mq = -32768;
        int64_t pm_raw = 0;
        uint16_t pm_arch = 0;

        const int64_t raw_s = std::max(s, raw_first);
        if (s < raw_s) {
            const int64_t b0 = s / ARCH_STEP;
            const int64_t b1 = std::min<int64_t>((int64_t)(u.arch_base + u.arch.size()), (raw_s + ARCH_STEP - 1) / ARCH_STEP);
            for (int64_t b = b0; b < b1; b++) {
                const ArchBin &ab = u.arch[(size_t)(b - u.arch_base)];
                mi = std::min<int>(mi, ab.mi);
                Mi = std::max<int>(Mi, ab.Mi);
                mq = std::min<int>(mq, ab.mq);
                Mq = std::max<int>(Mq, ab.Mq);
                if (ab.pm > pm_arch) pm_arch = ab.pm;
            }
        }
        if (raw_s < e) {
            size_t w = (size_t)(raw_s % TAPE_MAX);
            for (int64_t j = raw_s; j < e; j++) {
                const int I = u.tape[2 * w], Q = u.tape[2 * w + 1];
                if (++w == TAPE_MAX) w = 0;
                mi = std::min(mi, I);
                Mi = std::max(Mi, I);
                mq = std::min(mq, Q);
                Mq = std::max(Mq, Q);
                pm_raw = std::max<int64_t>(pm_raw, (int64_t)I * I + (int64_t)Q * Q);
            }
        }
        const double xc = (double)(s + e) * 0.5 / kms;
        const double mg = std::max((double)pm_arch, std::sqrt((double)pm_raw));
        u.vx.push_back(xc); u.vi.push_back(mi); u.vq.push_back(mq); u.vm.push_back(mg);
        u.vx.push_back(xc); u.vi.push_back(Mi); u.vq.push_back(Mq); u.vm.push_back(mg);
    }
}

void update_naive(Ui &u) {
    const Result &r = u.res;
    u.nx.clear();
    u.ny.clear();
    if (!r.signal || r.mfi.empty()) return;
    const int N = (int)r.mfi.size();
    double e2 = 0.0;
    for (size_t b = 0; b + 1 < r.edges.size(); b += 2) {
        const int i0 = (int)r.edges[b] + 3 * SPS, i1 = (int)r.edges[b + 1] - 3 * SPS;
        for (int i = i0 + u.naive_off; i < i1 && i < N; i += SPS) {
            u.nx.push_back(r.mfi[i]);
            u.ny.push_back(r.mfq[i]);
            e2 += (double)r.mfi[i] * r.mfi[i] + (double)r.mfq[i] * r.mfq[i];
        }
    }
    if (u.nx.empty()) return;
    const float rms = (float)std::sqrt(e2 / u.nx.size());
    if (rms <= 0) return;
    for (size_t i = 0; i < u.nx.size(); i++) {
        u.nx[i] /= rms;
        u.ny[i] /= rms;
    }
}

static void draw_constellation_plot(const char *id, ImVec2 sz, const float *nx, const float *ny, int nn,
                                    const std::deque<Trail> *trail, ImVec4 pt_col) {
    static std::vector<float> cx1, cy1, cx05, cy05;
    if (cx1.empty()) {
        for (int i = 0; i <= 96; i++) {
            const float a = 2.f * (float)M_PI * i / 96.f;
            cx1.push_back(std::cos(a));
            cy1.push_back(std::sin(a));
            cx05.push_back(0.5f * std::cos(a));
            cy05.push_back(0.5f * std::sin(a));
        }
    }
    const ImPlotFlags pf = ImPlotFlags_Equal | ImPlotFlags_NoTitle | ImPlotFlags_NoLegend |
                           ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    ImGui::PushID(id);
    const float fs = ImGui::GetFontSize();
    const float guess_asp = std::max(0.35f, (sz.x - fs * 2.8f) / std::max(20.f, sz.y - fs * 2.4f));
    float *asp = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("asp"), guess_asp);
    const double hx = *asp >= 1.f ? 1.55 * (*asp) : 1.55;
    const double hy = *asp >= 1.f ? 1.55 : 1.55 / std::max(0.25f, *asp);
    if (ImPlot::BeginPlot(id, sz, pf)) {
        ImPlot::SetupAxes("I", "Q");
        ImPlot::SetupAxesLimits(-hx, hx, -hy, hy, ImPlotCond_Always);
        const double zero = 0.0;
        const ImVec4 axis_col(kDim.x, kDim.y, kDim.z, 0.30f);
        inf_lines("##ax_v", &zero, 1, axis_col, 1.0f);
        inf_lines_h("##ax_h", &zero, 1, axis_col, 1.0f);
        line_c("##c05", cx05.data(), cy05.data(), (int)cx05.size(), ImVec4(kBorder.x, kBorder.y, kBorder.z, 0.45f), 1.0f);
        line_c("##c10", cx1.data(), cy1.data(), (int)cx1.size(), ImVec4(kDim.x, kDim.y, kDim.z, 0.42f), 1.2f);
        const float k = 0.70710678f;
        const float ix[4] = {k, -k, -k, k}, iy[4] = {k, k, -k, -k};
        scatter("идеал", ix, iy, 4, 7.f, ImVec4(kText.x, kText.y, kText.z, 0.78f));

        if (trail) {
            const int nt = (int)trail->size();
            for (int t_idx = 0; t_idx < nt; t_idx++) {
                const float age = nt > 1 ? (float)t_idx / (nt - 1) : 1.f;
                const Trail &tr = (*trail)[t_idx];
                if (!tr.x.empty()) {
                    scatter("##sym", tr.x.data(), tr.y.data(), (int)tr.x.size(),
                            2.8f + 0.8f * age, ImVec4(pt_col.x, pt_col.y, pt_col.z, 0.14f + 0.80f * age * age));
                }
            }
        } else if (nx && ny && nn > 0) {
            scatter("такт", nx, ny, nn, 3.2f, pt_col);
        }
        const ImVec2 psz = ImPlot::GetPlotSize();
        if (psz.x > 10.f && psz.y > 10.f) *asp = psz.x / psz.y;
        ImPlot::EndPlot();
    }
    ImGui::PopID();
}

static void draw_eye_plot(const char *id, ImVec2 sz, const Result &r, int max_traces, float &ym_smooth) {
    const ImPlotFlags pf = ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    const int n = (int)r.mfi.size();
    const int cnt = std::min<int>((int)r.sx.size(), max_traces);
    const int first = (int)r.sx.size() - cnt;
    float ym = 0.f;
    for (int j = first; j < (int)r.sx.size(); j++) {
        const int c = (int)r.sx[j];
        if (c - SPS < 0 || c + SPS >= n) continue;
        for (int k = 0; k < 2 * SPS + 1; k++) ym = std::max(ym, std::fabs(r.mfi[c - SPS + k]));
    }
    const float target_ym = ym > 0.f ? ym * 1.15f : 300.f;
    approach(ym_smooth, target_ym, 8.f);
    const float y_lim = std::max(1.f, ym_smooth);
    if (ImPlot::BeginPlot(id, sz, pf)) {
        ImPlot::SetupAxes("отсчёты от строба", "I");
        ImPlot::SetupAxisLimits(ImAxis_X1, -SPS, SPS, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -y_lim, y_lim, ImPlotCond_Always);
        const double zero = 0.0;
        inf_lines_h("##eye_z", &zero, 1, ImVec4(kDim.x, kDim.y, kDim.z, 0.30f), 1.0f);

        static float xs[2 * SPS + 1], ys[2 * SPS + 1];
        for (int k = 0; k < 2 * SPS + 1; k++) xs[k] = (float)(k - SPS);
        for (int j = first; j < (int)r.sx.size(); j++) {
            const int c = (int)r.sx[j];
            if (c - SPS < 0 || c + SPS >= n) continue;
            for (int k = 0; k < 2 * SPS + 1; k++) ys[k] = r.mfi[c - SPS + k];
            const float age = cnt > 1 ? (float)(j - first) / (cnt - 1) : 1.f;
            line_c("##eye", xs, ys, 2 * SPS + 1, ImVec4(kI.x, kI.y, kI.z, 0.12f + 0.45f * age), 1.3f);
        }
        inf_lines("строб", &zero, 1, ImVec4(kGood.x, kGood.y, kGood.z, 0.85f), 1.8f);
        ImPlot::EndPlot();
    }
}

static void draw_marker_plot(const char *id, ImVec2 sz, const Result &r, double mark_thr) {
    const ImPlotFlags pf = ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    if (ImPlot::BeginPlot(id, sz, pf)) {
        const int n = (int)r.corr.size();
        ImPlot::SetupAxes("символ k", "ρ");
        ImPlot::SetupAxisLimits(ImAxis_X1, -2.5, std::max(n, 1) + 1.5, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -0.02, 1.08, ImPlotCond_Always);
        if (n > 1) {
            static std::vector<float> xs;
            if ((int)xs.size() < n) {
                const size_t o = xs.size();
                xs.resize(n);
                for (size_t i = o; i < xs.size(); i++) xs[i] = (float)i;
            }
            shaded_c("##corr_fill", xs.data(), r.corr.data(), n, 0.0, kI, 0.15f);
            line_c("ρ", xs.data(), r.corr.data(), n, kI, 1.6f);
            inf_lines_h("порог", &mark_thr, 1, kWarn, 1.4f);

            std::vector<float> px, py;
            for (int k : r.mark_pos) {
                if (k >= 0 && k < n) {
                    px.push_back((float)k);
                    py.push_back(r.corr[k]);
                }
            }
            if (!px.empty()) scatter("пакеты", px.data(), py.data(), (int)px.size(), 7.f, kGood);
        } else {
            inf_lines_h("порог", &mark_thr, 1, kWarn, 1.4f);
        }
        ImPlot::EndPlot();
    }
}

static void draw_spectrum_plot(const char *id, ImVec2 sz, const Waterfall &wf) {
    static std::vector<float> fx;
    if (fx.empty()) {
        fx.resize(WF_COLS);
        for (int k = 0; k < WF_COLS; k++) fx[k] = -500.f + 1000.f * (float)k / (WF_COLS - 1);
    }
    const auto mm = std::minmax_element(wf.spec_db.begin(), wf.spec_db.end());
    const float ylo = std::floor(*mm.first / 5.f) * 5.f - 2.f;
    const float yhi = std::max(ylo + 15.f, std::ceil(*mm.second / 5.f) * 5.f + 4.f);

    const ImPlotFlags pf = ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    if (ImPlot::BeginPlot(id, sz, pf)) {
        ImPlot::SetupAxes("кГц", "дБ");
        ImPlot::SetupAxisLimits(ImAxis_X1, -500.0, 500.0, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, ylo, yhi, ImPlotCond_Always);
        const double zero = 0.0;
        inf_lines("##cfo0", &zero, 1, ImVec4(kDim.x, kDim.y, kDim.z, 0.30f), 1.0f);
        shaded_c("##sp_fill", fx.data(), wf.spec_db.data(), WF_COLS, ylo, kAccent, 0.16f);
        line_c("спектр", fx.data(), wf.spec_db.data(), WF_COLS, kAccent, 1.6f);
        ImPlot::EndPlot();
    }
}

template <class DrawFn>
static void overview_pane(const char *id, const char *title, const char *badge, ImVec4 badge_col,
                          ImVec2 sz, int target_scene, int &scene_out, DrawFn draw_body) {
    const float fs = ImGui::GetFontSize();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float pad = fs * 0.55f;
    const float head_h = fs * 1.50f;
    const ImVec2 by(p0.x, p0.y + head_h);

    ImGui::BeginChild(id, sz, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImGui::SetCursorPos(ImVec2(pad, 0.f));
    ImGui::PushID(id);
    if (ImGui::InvisibleButton("##hdr", ImVec2(sz.x - 2 * pad, head_h))) scene_out = target_scene;
    const bool hov = ImGui::IsItemHovered();
    ImGui::PopID();

    dl->AddRectFilled(p0, p0 + sz, C32(kBgPanel));
    dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, by.y), C32(hov ? mix(kBgWell, kBorder, 0.48f) : mix(kBgWell, kBorder, 0.24f)));
    dl->AddLine(ImVec2(p0.x, by.y), ImVec2(p0.x + sz.x, by.y), C32(hov ? kAccent : kBorder, 0.85f), 1.f);
    dl->AddRect(p0, p0 + sz, C32(hov ? mix(kBorder, kAccent, 0.65f) : kBorder));
    dl->AddRectFilled(p0, ImVec2(p0.x + 3.f, by.y), C32(hov ? kWhite : kAccent));

    const ImVec2 tts = ImGui::CalcTextSize(title);
    const ImVec2 bts = ImGui::CalcTextSize(badge);
    const float tx = p0.x + pad * 1.25f;
    const float bx = p0.x + sz.x - pad * 1.25f - bts.x;
    dl->AddText(ImVec2(tx, p0.y + (head_h - tts.y) * 0.5f), C32(hov ? kWhite : kText), title);
    dl->AddRectFilled(ImVec2(bx - fs * 0.4f, p0.y + 3.f), ImVec2(bx + bts.x + fs * 0.4f, by.y - 3.f),
                      C32(kBgWell, 0.78f));
    dl->AddRect(ImVec2(bx - fs * 0.4f, p0.y + 3.f), ImVec2(bx + bts.x + fs * 0.4f, by.y - 3.f),
                C32(badge_col, 0.45f));
    dl->AddText(ImVec2(bx, p0.y + (head_h - bts.y) * 0.5f), C32(badge_col), badge);

    ImGui::SetCursorPos(ImVec2(pad, head_h + pad * 0.35f));
    draw_body(ImVec2(std::max(80.f, sz.x - 2 * pad), std::max(80.f, sz.y - head_h - pad * 0.9f)));
    ImGui::EndChild();
}

void scene_overview(Ui &u, ImVec2 avail) {
    const float fs = ImGui::GetFontSize();
    const float gap = fs * 0.65f;
    const float pw = std::max(140.f, (avail.x - gap) * 0.5f);
    const float ph = std::max(120.f, (avail.y - gap) * 0.5f);

    char b_sym[48], b_sync[48], b_mark[48], b_spec[48];
    if (u.res.signal && u.res.evm >= 0) snprintf(b_sym, sizeof b_sym, "EVM %.1f%%", u.res.evm);
    else snprintf(b_sym, sizeof b_sym, "ожидание");

    snprintf(b_sync, sizeof b_sync, "%s", kTedShort[std::clamp(u.prm.sync, 0, 3)]);
    snprintf(b_mark, sizeof b_mark, "пакеты: %d  ρ=%.2f", u.res.nframes, u.res.mark_best);
    if (u.res.signal) snprintf(b_spec, sizeof b_spec, "CFO %+.0f Гц", u.res.cfo_hz);
    else snprintf(b_spec, sizeof b_spec, "±500 кГц");

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    overview_pane("##ov_sym", "02 · созвездие", b_sym, u.res.signal ? kGood : kDim,
                  ImVec2(pw, ph), 2, u.scene, [&](ImVec2 ps) {
        draw_constellation_plot("##ov_c", ps, nullptr, nullptr, 0, &u.trail, kGood);
    });
    ImGui::SameLine(0, gap);
    overview_pane("##ov_sync", "03 · глаз-диаграмма", b_sync, kI,
                  ImVec2(pw, ph), 3, u.scene, [&](ImVec2 ps) {
        draw_eye_plot("##ov_e", ps, u.res, g_lite ? 30 : 60, u.eye_ym);
    });

    overview_pane("##ov_mark", "04 · маркер Баркера", b_mark, u.res.nframes ? kGood : kWarn,
                  ImVec2(pw, ph), 4, u.scene, [&](ImVec2 ps) {
        draw_marker_plot("##ov_m", ps, u.res, u.prm.mark_thr);
    });
    ImGui::SameLine(0, gap);
    overview_pane("##ov_spec", "05 · спектр", b_spec, kAccent,
                  ImVec2(pw, ph), 5, u.scene, [&](ImVec2 ps) {
        draw_spectrum_plot("##ov_s", ps, u.wf);
    });
    ImGui::PopStyleVar();
}

void scene_time(Ui &u, ImVec2 avail) {
    const float fs = ImGui::GetFontSize(), kms = (float)(FS / 1000.0);
    static const char *spans[] = {"10 мс", "50 мс", "200 мс", "1 с", "2 с"};
    static const float span_v[] = {10.f, 50.f, 200.f, 1000.f, 2000.f};
    const float bh = fs * 1.65f;
    if (segmented("span", spans, 5, u.span_idx, fs * 3.6f, bh)) {
        u.span_ms = span_v[u.span_idx];
        u.follow = !u.paused;
    }
    ImGui::SameLine(0, fs);
    if (pill("I", u.show_i, ImVec2(fs * 2.4f, bh), kI)) u.show_i = !u.show_i;
    ImGui::SameLine();
    if (pill("Q", u.show_q, ImVec2(fs * 2.4f, bh), kQ)) u.show_q = !u.show_q;
    ImGui::SameLine();
    if (pill("|x|", u.show_abs, ImVec2(fs * 2.8f, bh), kText)) u.show_abs = !u.show_abs;
    ImGui::SameLine();
    if (pill("Пакеты", u.show_edges, ImVec2(fs * 5.4f, bh), kGood)) u.show_edges = !u.show_edges;
    const float follow_a = anim(ImGui::GetID("fa"), (!u.follow && !u.paused) ? 1.f : 0.f, 12.f);
    if (follow_a > 0.02f) {
        ImGui::SameLine(0, fs);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, follow_a);
        if (pill("Вернуться к текущему", true, ImVec2(fs * 11.f, bh))) u.follow = true;
        ImGui::PopStyleVar();
    }
    ImGui::Dummy(ImVec2(0, fs * 0.35f));

    const double t_end = (double)u.tape_seen / kms;
    const int64_t raw_avail = (int64_t)std::min<uint64_t>(u.tape_seen, (uint64_t)TAPE_MAX);
    const int64_t raw_first = (int64_t)u.tape_seen - raw_avail;
    const int64_t arch_first = (int64_t)(u.arch_base * ARCH_STEP);
    const int64_t first_abs = std::min(raw_first, arch_first);
    const float peak_t = u.res.peak > 0 ? (float)std::max(100.0, u.res.peak * 1.25) : 300.f;
    approach(u.ym_s, peak_t, 4.f);
    const ImPlotFlags pf = ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    if (ImPlot::BeginPlot("##tape", ImVec2(-1, -1), pf)) {
        ImPlot::SetupAxes("мс", "АЦП");
        ImPlot::SetupAxisLimits(ImAxis_X1, t_end - u.span_ms, t_end, u.follow ? ImPlotCond_Always : ImPlotCond_Once);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -u.ym_s, u.ym_s, (u.paused || !u.follow) ? ImPlotCond_Once : ImPlotCond_Always);
        if (u.follow && ImPlot::IsPlotHovered() &&
            (ImGui::IsMouseDragging(ImGuiMouseButton_Left) || ImGui::GetIO().MouseWheel != 0.f)) {
            u.follow = false;
        }
        if (u.show_edges && !u.marks_ms.empty()) {
            static std::vector<double> vm;
            vm.assign(u.marks_ms.begin(), u.marks_ms.end());
            inf_lines("пакеты", vm.data(), (int)vm.size(), ImVec4(kGood.x, kGood.y, kGood.z, 0.40f), 1.4f);
        }
        const ImPlotRect lim = ImPlot::GetPlotLimits();
        const int px = std::max(100, (int)ImPlot::GetPlotSize().x);
        const int64_t j0 = std::clamp((int64_t)std::floor(lim.X.Min * kms), first_abs, (int64_t)u.tape_seen);
        const int64_t j1 = std::clamp((int64_t)std::ceil(lim.X.Max * kms), first_abs, (int64_t)u.tape_seen);
        tape_decimate(u, j0, j1, px, raw_first);
        const int n = (int)u.vx.size();
        if (n > 1) {
            if (u.show_i) line_c("I", u.vx.data(), u.vi.data(), n, kI, 1.6f);
            if (u.show_q) line_c("Q", u.vx.data(), u.vq.data(), n, kQ, 1.6f);
            if (u.show_abs) line_c("|x|", u.vx.data(), u.vm.data(), n, ImVec4(kText.x, kText.y, kText.z, 0.65f), 1.3f);
        }
        if (u.paused) {
            ImPlot::GetPlotDrawList()->AddText(ImPlot::GetPlotPos() + ImVec2(fs * 0.65f, fs * 0.45f), C32(kWarn),
                                               "[PAUSE] График можно двигать и масштабировать");
        }
        ImPlot::EndPlot();
    }
    (void)avail;
}

void scene_symbols(Ui &u, ImVec2 avail) {
    const float fs = ImGui::GetFontSize();
    const float gap = fs, col_w = std::max(100.f, (avail.x - gap) * 0.5f);
    const char *ted_name = kTedShort[std::clamp(u.prm.sync, 0, 3)];
    const float x0 = ImGui::GetCursorPosX();
    const float hdr_y = ImGui::GetCursorPosY();

    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x0 + col_w);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kQ, "без синхронизации");
    ImGui::SameLine(0, fs * 0.7f);
    ImGui::TextColored(kDim, "Сдвиг:");
    ImGui::SameLine();
    const float sw = std::max(80.f, x0 + col_w - ImGui::GetCursorPosX());
    if (navi_slider_i("##off", &u.naive_off, 0, SPS - 1, "такт %d/9", sw)) update_naive(u);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Выбор фазы отсчёта (0..9 из 10 отсчётов на символ). Без петель времени и Костаса сдвиг частоты вращает точки.");
    }
    ImGui::TextColored(kDim, "Берётся каждый 10-й отсчёт без петель времени и Костаса — сдвиг частоты крутит созвездие.");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float h_left = ImGui::GetCursorPosY() - hdr_y;

    ImGui::SetCursorPos(ImVec2(x0 + col_w + gap, hdr_y));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x0 + col_w * 2.f + gap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("после синхронизации");
    ImGui::SameLine();
    ImGui::TextColored(kAccent, "(%s + Костас)", ted_name);
    if (u.res.signal && u.res.evm >= 0) {
        char eb[24];
        snprintf(eb, sizeof eb, "EVM %.1f%%", u.res.evm);
        const float ew = ImGui::CalcTextSize(eb).x;
        const float rx = x0 + col_w * 2.f + gap - ew;
        if (rx > ImGui::GetCursorPosX() + fs * 0.5f) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(rx);
            ImGui::TextColored(u.res.evm < 18.0 ? kGood : kWarn, "%s", eb);
        }
    }
    ImGui::TextColored(kDim, "Петля времени (%s) ловит центр символа, петля Костаса убирает CFO — 4 точки QPSK.", ted_name);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float h_right = ImGui::GetCursorPosY() - hdr_y;

    const float plot_y = hdr_y + std::max(h_left, h_right) + fs * 0.25f;
    ImGui::SetCursorPos(ImVec2(x0, plot_y));
    const float plot_h = std::max(120.f, ImGui::GetContentRegionAvail().y);
    draw_constellation_plot("##naive", ImVec2(col_w, plot_h), u.nx.data(), u.ny.data(), (int)u.nx.size(),
                            nullptr, ImVec4(kQ.x, kQ.y, kQ.z, 0.78f));
    ImGui::SameLine(0, gap);
    draw_constellation_plot("##synced", ImVec2(col_w, plot_h), nullptr, nullptr, 0, &u.trail, kGood);
}

void scene_sync(Ui &u, ImVec2 avail) {
    const Result &r = u.res;
    Params &p = u.prm;
    const float fs = ImGui::GetFontSize(), bh = fs * 1.65f;
    float ted_w = 0;
    for (const char *n : kTedShort) ted_w = std::max(ted_w, ImGui::CalcTextSize(n).x);
    segmented("ted", kTedShort, 4, p.sync, ted_w + fs * 1.8f, bh);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kTedHelp[std::clamp(p.sync, 0, 3)]);
    ImGui::SameLine(0, fs * 1.5f);
    ImGui::AlignTextToFramePadding();
    if (p.sync == 0) {
        ImGui::TextColored(kDim, "Авто-такт");
        ImGui::SameLine();
        toggle("autooff", &p.auto_off);
        if (!p.auto_off) {
            ImGui::SameLine();
            navi_slider_i("##offs", &p.offset, 0, SPS - 1, "такт %d", fs * 11.f);
        }
    } else {
        ImGui::TextColored(kDim, "B_loop");
        ImGui::SameLine();
        navi_slider_d("##bloop", &p.bloop, 0.001, 0.2, "%.3f", fs * 13.f, true);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Полоса петли B_loop. Больше: быстрее захват, больше шума.");
    }
    ImGui::Dummy(ImVec2(0, fs * 0.35f));

    const float gap = fs;
    const float left_w = std::max(100.f, (avail.x - gap) * 0.5f);
    const float h = std::max(120.f, ImGui::GetContentRegionAvail().y);
    draw_eye_plot("глаз-диаграмма", ImVec2(left_w, h), r, g_lite ? 40 : 90, u.eye_ym);

    ImGui::SameLine(0, gap);
    ImGui::BeginGroup();
    const float rh = (h - ImGui::GetStyle().ItemSpacing.y) * 0.5f;
    const float rw = ImGui::GetContentRegionAvail().x;
    const ImPlotFlags pf = ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText;
    if (p.sync == 0) {
        if (ImPlot::BeginPlot("Энергия по фазе отсчёта", ImVec2(rw, h), pf)) {
            ImPlot::SetupAxes("смещение, отсчёты", "E / Emax");
            ImPlot::SetupAxesLimits(-0.5, SPS - 0.5, 0, 1.05, ImPlotCond_Always);
            static double xs[SPS], ys[SPS];
            for (int i = 0; i < SPS; i++) {
                xs[i] = i;
                ys[i] = r.energy[i];
            }
            ImPlot::PlotBars("E", xs, ys, SPS, 0.7);
            ImPlot::EndPlot();
        }
    } else {
        if (ImPlot::BeginPlot("Ошибка детектора e(k)", ImVec2(rw, rh), pf)) {
            ImPlot::SetupAxes("символ k", "e", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
            const double zero = 0.0;
            inf_lines_h("##ez", &zero, 1, ImVec4(kDim.x, kDim.y, kDim.z, 0.35f), 1.0f);
            if (!r.ted_err.empty()) line_idx("e", r.ted_err.data(), (int)r.ted_err.size(), kWarn);
            ImPlot::EndPlot();
        }
        if (ImPlot::BeginPlot("Дробная задержка μ(k)", ImVec2(rw, rh), pf)) {
            ImPlot::SetupAxes("символ k", "μ", ImPlotAxisFlags_AutoFit, 0);
            ImPlot::SetupAxisLimits(ImAxis_Y1, 0, 1, ImPlotCond_Always);
            const double half = 0.5;
            inf_lines_h("##muh", &half, 1, ImVec4(kDim.x, kDim.y, kDim.z, 0.35f), 1.0f);
            if (!r.mu.empty()) line_idx("μ", r.mu.data(), (int)r.mu.size(), kGood);
            ImPlot::EndPlot();
        }
    }
    ImGui::EndGroup();
}

void scene_marker(Ui &u, ImVec2 avail) {
    const Result &r = u.res;
    const float fs = ImGui::GetFontSize();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kDim, "порог");
    ImGui::SameLine();
    navi_slider_d("##mthr", &u.prm.mark_thr, 0.3, 0.95, "%.2f", fs * 12.f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Пик корреляции выше порога считается началом пакета.");
    ImGui::SameLine(0, fs * 1.5f);
    ImGui::TextColored(r.nframes ? kGood : kWarn, "пакетов: %d", r.nframes);
    if (r.nframes) {
        ImGui::SameLine(0, fs);
        ImGui::TextColored(kDim, "ρ %.2f   ФАЗА %+.0f°", r.mark_best, r.mark_deg);
    }
    ImGui::Dummy(ImVec2(0, fs * 0.35f));
    draw_marker_plot("##corr", ImVec2(-1, -1), r, u.prm.mark_thr);
    (void)avail;
}

void scene_waterfall(Ui &u, ImVec2 avail) {
    const float fs = ImGui::GetFontSize(), bh = fs * 1.65f;
    static const char *modes[] = {"мощность", "спектр"};
    segmented("wfmode", modes, 2, u.wf_mode, fs * 7.f, bh);
    ImGui::SameLine(0, fs * 1.2f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kDim, u.wf_mode ? "Полоса ±500 кГц (БПФ 256)" : "Профиль мощности (2 TTI = 3.84 мс)");
    ImGui::Dummy(ImVec2(0, fs * 0.35f));

    const float rem_h = std::max(160.f, ImGui::GetContentRegionAvail().y);
    if (u.wf_mode) {
        const float spec_h = std::max(90.f, rem_h * 0.28f);
        draw_spectrum_plot("##wf_top", ImVec2(std::max(120.f, avail.x - fs * 5.5f), spec_h), u.wf);
        ImGui::Dummy(ImVec2(0, fs * 0.25f));
    }

    static std::vector<float> img(WF_ROWS * WF_COLS), t;
    static uint64_t revision = UINT64_MAX;
    static float lo, hi;
    if (revision != u.wf.revision) {
        revision = u.wf.revision;
        t = u.wf.db;
        std::nth_element(t.begin(), t.begin() + t.size() / 20, t.end());
        lo = t[t.size() / 20];
        std::nth_element(t.begin(), t.begin() + t.size() * 99 / 100, t.end());
        hi = std::max(t[t.size() * 99 / 100], lo + 1.f);
        for (size_t i = 0; i < img.size(); i++)
            img[i] = std::clamp((u.wf.db[i] - lo) / (hi - lo), 0.f, 1.f);
    }

    const float hm_h = std::max(100.f, ImGui::GetContentRegionAvail().y);
    const double x_min = u.wf_mode ? -500.0 : 0.0;
    const double x_max = u.wf_mode ? 500.0 : (2.0 * TTI / (FS / 1000.0));
    ImPlot::PushColormap(navi_colormap());
    if (ImPlot::BeginPlot("##wf", ImVec2(std::max(120.f, avail.x - fs * 5.5f), hm_h),
                          ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText)) {
        ImPlot::SetupAxes(u.wf_mode ? "частота, кГц" : "время, мс", "история",
                          ImPlotAxisFlags_NoGridLines, ImPlotAxisFlags_NoGridLines);
        ImPlot::SetupAxisLimits(ImAxis_X1, x_min, x_max, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, 0, WF_ROWS, ImPlotCond_Always);
        ImPlot::PlotHeatmap("##h", img.data(), WF_ROWS, WF_COLS, 0, 1, nullptr,
                            ImPlotPoint(x_min, 0), ImPlotPoint(x_max, WF_ROWS));
        ImPlot::EndPlot();
    }
    ImGui::SameLine();
    ImPlot::ColormapScale("##sc", lo, hi, ImVec2(fs * 4.5f, hm_h), "%.0f дБ");
    ImPlot::PopColormap();
}

static void toast_state(Shared &S, bool sim, int &st, std::string &txt, ImVec4 &col, bool &pulse) {
    st = S.state.load();
    pulse = false;
    if (st == 3) {
        txt = "ошибка";
        col = kBad;
    } else if (st == 2) {
        txt = sim ? "SIM" : "LIVE";
        col = kGood;
        pulse = true;
    } else {
        static const char *dots[] = {"", ".", "..", "..."};
        txt = std::string("LINK") + dots[(int)(g_time * 3) % 4];
        col = kWarn;
        pulse = true;
    }
}

void top_bar(Ui &u, Shared &S, bool sim, float W, float y0, float bh, float mg) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float fs = ImGui::GetFontSize(), ib = fs * 1.55f, iy = y0 + (bh - ib) * 0.5f;
    u.drag_h = y0 + bh;
    navi_panel(dl, ImVec2(mg, y0), ImVec2(W - mg, y0 + bh), false, kAccent);

    float xr = W - mg - fs * 0.45f - ib;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    if (square_button("wclose", ib, [](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            icon_close(l, c, r * 1.35f, col);
        })) {
        u.win_cmd = 3;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Закрыть");

    xr -= ib + fs * 0.25f;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    if (square_button("wmax", ib, [](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            icon_max(l, c, r * 1.25f, col);
        })) {
        u.win_cmd = 2;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Развернуть / восстановить");

    xr -= ib + fs * 0.25f;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    if (square_button("wmin", ib, [](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            icon_min(l, c, r * 1.25f, col);
        })) {
        u.win_cmd = 1;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Свернуть");

    xr -= fs * 0.45f;
    dl->AddLine(ImVec2(xr, iy + 2.f), ImVec2(xr, iy + ib - 2.f), C32(kBorder), 1.f);

    xr -= ib + fs * 0.45f;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    u.gear_rot += g_dt * (u.drawer ? 2.2f : 0.f);
    if (square_button("gear", ib, [&](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            icon_gear(l, c, r * 1.45f, col, u.gear_rot);
        })) {
        u.drawer = !u.drawer;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Настройки (S)");

    xr -= ib + fs * 0.4f;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    if (square_button("pause", ib, [&](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            if (u.paused) icon_play(l, c, r * 1.35f, col);
            else icon_pause(l, c, r * 1.35f, col);
        })) {
        u.paused = !u.paused;
        ev("пауза %s", u.paused ? "ON" : "OFF");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(u.paused ? "Продолжить (Пробел)" : "Пауза (Пробел)");

    int st = 0;
    std::string txt;
    ImVec4 col;
    bool pulse = false;
    toast_state(S, sim, st, txt, col, pulse);
    if (u.paused) {
        txt = "PAUSE";
        col = kWarn;
        pulse = false;
    }
    const float tw = ImGui::CalcTextSize(txt.c_str()).x, pw = tw + fs * 2.4f;
    xr -= pw + fs * 0.4f;
    ImGui::SetCursorScreenPos(ImVec2(xr, iy));
    ImGui::PushID("status");
    const bool click = ImGui::InvisibleButton("##st", ImVec2(pw, ib));
    ImGui::PopID();
    if (click && st == 3) u.drawer = true;

    const ImVec2 sp(xr, iy);
    dl->AddRectFilled(sp, sp + ImVec2(pw, ib), C32(mix(kBgWell, col, 0.14f)), 2.f);
    dl->AddRect(sp, sp + ImVec2(pw, ib), C32(col, 0.55f), 2.f);
    led(dl, sp + ImVec2(fs * 0.95f, ib * 0.5f), fs * 0.24f, col, pulse);
    dl->AddText(sp + ImVec2(fs * 1.75f, (ib - ImGui::GetTextLineHeight()) * 0.5f), C32(col), txt.c_str());

    const float lx = mg + fs * 0.75f;
    const char *brand = "pluto · qpsk";
    const ImVec2 bsz = ImGui::CalcTextSize(brand);
    dl->AddText(ImVec2(lx, iy + (ib - bsz.y) * 0.5f), C32(kText), brand);
    const float scenes_l = lx + bsz.x + fs * 1.1f;
    float item_w = 0;
    for (const char *s : kSceneName) item_w = std::max(item_w, ImGui::CalcTextSize(s).x);
    item_w += fs * 1.35f;
    const float max_seg_w = std::max(fs * 9.f, xr - scenes_l - fs * 0.6f);
    item_w = std::min(item_w, max_seg_w / kNumScenes);
    const float seg_w = item_w * kNumScenes;
    const float sx = scenes_l + std::max(0.f, (max_seg_w - seg_w) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(sx, iy));
    int sel = u.scene;
    if (segmented("scenes", kSceneName, kNumScenes, sel, item_w, ib)) u.scene = sel;
}

static void stat_block(ImDrawList *dl, ImVec2 p, const char *label, const char *value, ImVec4 vc, float fs) {
    dl->AddText(p, C32(kDim), label);
    dl->AddText(ImGui::GetFont(), fs * 1.15f, p + ImVec2(0, ImGui::GetTextLineHeight() + 1.f), C32(vc), value);
}

void bottom_bar(Ui &u, Shared &S, float W, float y0, float bh, float mg) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const Result &r = u.res;
    const float fs = ImGui::GetFontSize(), pad = fs * 0.9f;
    const bool locked = r.signal && r.dec.n > 0 && r.dec.match >= 90.0;
    const bool weak = r.signal && !locked;
    navi_panel(dl, ImVec2(mg, y0), ImVec2(W - mg, y0 + bh), locked, locked ? kGood : kAccent);

    if (locked && !u.was_locked) u.lock_t = 0.f;
    u.was_locked = locked;
    u.lock_t = std::min(1.f, u.lock_t + g_dt / 1.2f);

    const float cell_h = bh - fs * 0.95f;
    const float cell_w = cell_h * 0.92f;
    const float cell_gap = fs * 0.22f;
    const float cy0 = y0 + (bh - cell_h) * 0.5f;
    float x = mg + pad;
    const int nl = (int)strlen(NAME);
    for (int i = 0; i < nl; i++) {
        const char want = NAME[i];
        const char got = (r.signal && i < (int)r.dec.text.size()) ? r.dec.text[i] : 0;
        const bool ok = got == want && r.signal;
        ImGui::PushID(i);
        const float a = anim(ImGui::GetID("l"), ok ? 1.f : 0.f, 9.f);
        ImGui::PopID();
        if (ok && !u.glyph_ready[i]) u.glyph_settle[i] = g_time;
        u.glyph_ready[i] = ok;

        const ImVec2 ca(x, cy0), cb(x + cell_w, cy0 + cell_h);
        const ImVec4 border_col = ok ? mix(kBorder, kGood, a) : (got ? kWarn : kBorder);
        dl->AddRectFilled(ca, cb, C32(mix(kBgWell, kGood, 0.10f * a), 0.98f));
        dl->AddRect(ca, cb, C32(border_col, ok ? 0.85f : 0.65f));
        if (ok) dl->AddRectFilled(ImVec2(ca.x, cb.y - 2.f), cb, C32(kGood, 0.9f * a));

        char b[2] = {got ? got : '.', 0};
        if (ok && g_time - u.glyph_settle[i] < 0.18) {
            static const char noise[] = "abcdefghijklmnopqrstuvwxyz0123456789";
            const int tick = (int)(g_time * 31.0 + i * 13);
            b[0] = noise[tick % (sizeof(noise) - 1)];
        }
        const ImVec4 tc = ok ? mix(kText, kGood, a) : (got ? kWarn : ImVec4(kDim.x, kDim.y, kDim.z, 0.55f));
        const float gsz = fs * (1.28f + 0.10f * a);
        const ImVec2 gts = ImGui::GetFont()->CalcTextSizeA(gsz, FLT_MAX, 0.f, b);
        dl->AddText(ImGui::GetFont(), gsz,
                    ImVec2(ca.x + (cell_w - gts.x) * 0.5f, ca.y + (cell_h - gts.y) * 0.5f),
                    C32(tc), b);
        x += cell_w + cell_gap;
    }
    x += pad * 0.8f;

    const float ty = y0 + (bh - fs * 1.25f) * 0.5f;
    const float tog_w = fs * 1.25f * 2.15f;
    const float rec_w = tog_w + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize("запись").x;
    const float tx_w = tog_w + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize("передача").x;
    const float rec_x = W - mg - pad - rec_w, tx_x = rec_x - fs * 1.4f - tx_w;

    {
        const ImVec4 bc = locked ? kGood : (weak ? kWarn : kDim);
        const char *msg = locked ? "connected" : (weak ? (r.nframes == 0 ? "no marker" : "bit errors") : "searching");
        const float cw = ImGui::CalcTextSize(msg).x + fs * 2.2f, ch = fs * 1.75f, cy = y0 + (bh - ch) * 0.5f;
        if (x + cw + pad < tx_x) {
            dl->AddRectFilled(ImVec2(x, cy), ImVec2(x + cw, cy + ch), C32(mix(kBgWell, bc, 0.10f)));
            dl->AddRect(ImVec2(x, cy), ImVec2(x + cw, cy + ch), C32(bc, 0.65f));
            led(dl, ImVec2(x + fs * 0.85f, cy + ch * 0.5f), fs * 0.22f, bc, locked || !r.signal);
            dl->AddText(ImVec2(x + fs * 1.6f, cy + (ch - ImGui::GetTextLineHeight()) * 0.5f), C32(bc), msg);
            x += cw + pad * 1.2f;
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(rec_x, ty));
    if (toggle("rec", &u.rec)) {
        S.rec_req = u.rec;
        ev("запись %s", u.rec ? "ON" : "OFF");
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(u.rec ? kBad : kDim, "запись");

    ImGui::SetCursorScreenPos(ImVec2(tx_x, ty));
    if (toggle("tx", &u.tx_on)) {
        S.tx_req = u.tx_on;
        ev("TX %s", u.tx_on ? "ON" : "OFF");
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(u.tx_on ? kGood : kDim, "передача");

    const float lw = ImGui::CalcTextSize("АЦП").x + ImGui::CalcTextSize("клип 99.9 %").x + fs * 1.2f;
    const float lx = tx_x - lw - pad * 1.4f;
    const bool show_level = lx > x + pad;
    if (show_level) {
        const float pk = clamp01((float)r.peak / 2048.f), a = anim(ImGui::GetID("lvl"), pk, 10.f);
        const bool clip = r.clip > 0;
        const float by = y0 + bh * 0.5f + fs * 0.42f, bw = fs * 0.45f;
        dl->AddText(ImVec2(lx, y0 + bh * 0.5f - fs * 1.15f), C32(clip ? kBad : kDim), "АЦП");
        char b[40];
        if (clip) snprintf(b, sizeof b, "клип %.1f %%", r.clip);
        else snprintf(b, sizeof b, "%.0f / 2048", r.peak);
        const float vw = ImGui::CalcTextSize(b).x;
        dl->AddText(ImVec2(lx + lw - vw, y0 + bh * 0.5f - fs * 1.15f), C32(clip ? kBad : kText), b);
        dl->AddRectFilled(ImVec2(lx, by), ImVec2(lx + lw, by + bw), C32(kBgWell));
        dl->AddRect(ImVec2(lx, by), ImVec2(lx + lw, by + bw), C32(kBorder));
        const ImVec4 lc = clip ? kBad : (a > 0.8f ? kWarn : kAccent);
        const int segs = 12;
        const float gap = 2.f, seg_w = (lw - gap * (segs - 1)) / segs;
        for (int j = 0; j < segs; j++) {
            const float sx = lx + j * (seg_w + gap);
            const bool on = (j + 1.f) / segs <= a;
            dl->AddRectFilled(ImVec2(sx, by + 1.f), ImVec2(sx + seg_w, by + bw - 1.f), C32(on ? lc : kBgWell));
        }
    }

    if (r.signal) {
        char v[3][32];
        snprintf(v[0], 32, "%.0f %%", r.dec.match);
        if (r.evm < 0) snprintf(v[1], 32, "—");
        else snprintf(v[1], 32, "%.1f %%", r.evm);
        snprintf(v[2], 32, "%+.0f Гц", r.cfo_hz);
        const char *lab[3] = {"match", "evm", "cfo"};
        const float lim = (show_level ? lx : tx_x) - pad;
        const float ty2 = y0 + bh * 0.5f - ImGui::GetTextLineHeight() * 1.05f - 2.f;
        float sx = x;
        for (int i = 0; i < 3; i++) {
            const float w = std::max(ImGui::CalcTextSize(lab[i]).x, ImGui::CalcTextSize("-0000 Гц").x * 1.15f) + fs * 1.2f;
            if (sx + w > lim) break;
            stat_block(dl, ImVec2(sx, ty2), lab[i], v[i], kText, fs);
            sx += w;
        }
    } else if (!u.tx_on && x + ImGui::CalcTextSize("включите передачу").x + pad < tx_x) {
        const float k = 0.5f + 0.5f * std::sin((float)g_time * 4.f);
        dl->AddText(ImVec2(x, y0 + (bh - ImGui::GetTextLineHeight()) * 0.5f),
                    C32(kWarn, 0.55f + 0.45f * k), "включите передачу");
    }

    if (!g_lite && u.lock_t < 1.f) {
        const float t = ease_out(u.lock_t), sw = fs * 8.f;
        const float sx = mg - sw + (W - 2 * mg + sw * 2) * t;
        const float al = 0.55f * std::sin(u.lock_t * (float)M_PI);
        dl->PushClipRect(ImVec2(mg + 2.f, y0), ImVec2(W - mg - 2.f, y0 + bh), true);
        dl->AddLine(ImVec2(sx, y0 + 1.f), ImVec2(sx + sw, y0 + 1.f), C32(kGood, al), 2.f);
        dl->AddLine(ImVec2(sx, y0 + bh - 1.f), ImVec2(sx + sw, y0 + bh - 1.f), C32(kGood, al), 2.f);
        dl->PopClipRect();
    }
}

void drawer_ui(Ui &u, Shared &S, const std::string &rxu, const std::string &txu, const std::string &note,
               uint64_t total, const std::vector<std::string> &blog, float W, float H) {
    const float fs = ImGui::GetFontSize();
    const float dw = std::min(W * 0.9f, fs * 23.f), t = ease_out(u.drawer_t);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("##dim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    if (!g_lite) ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), C32(kBgCanvas, 0.60f * t));
    if (u.drawer && ImGui::InvisibleButton("##dimclick", ImVec2(W - dw, H))) u.drawer = false;
    ImGui::End();
    ImGui::PopStyleVar(2);

    const float m = fs * 0.6f, px = W - (dw + m) * t;
    ImGui::SetNextWindowPos(ImVec2(px, m));
    ImGui::SetNextWindowSize(ImVec2(dw, H - 2 * m));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs * 1.1f, fs * 0.9f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("##drawer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    {
        const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        navi_panel(ImGui::GetWindowDrawList(), wp, wp + ws, true, kAccent);
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kAccent, "config");
    ImGui::SameLine(ImGui::GetWindowWidth() - fs * 2.9f);
    if (square_button("close", fs * 1.7f, [](ImDrawList *l, ImVec2 c, float r, ImU32 col, float) {
            icon_close(l, c, r * 1.5f, col);
        })) {
        u.drawer = false;
    }
    ImGui::Spacing();

    ImGui::SeparatorText("приём / передача");
    ImGui::TextColored(kDim, "Усиление приёма, дБ");
    bool rx_commit = false;
    navi_slider_f("##rxg", &u.rx_gain, 0.f, 73.f, "%.0f дБ", -1.f, false, &rx_commit);
    if (rx_commit) {
        S.gain_req = u.rx_gain;
        ev("gain RX -> %.0f дБ (перезапуск pluto_link)", u.rx_gain);
    }
    ImGui::TextColored(kDim, "Усиление передачи, дБ");
    bool tx_commit = false;
    navi_slider_f("##txg", &u.tx_gain, 0.f, 89.f, "%.0f дБ", -1.f, false, &tx_commit);
    if (tx_commit) {
        S.tx_gain_req = u.tx_gain;
        ev("gain TX -> %.0f дБ (перезапуск pluto_link)", u.tx_gain);
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(kDim, "Применяется при отпускании ползунка (перезапуск pluto_link ~1 с).");
    ImGui::PopTextWrapPos();

    ImGui::SeparatorText("экран");
    ImGui::TextColored(kDim, "Обновление графиков, Гц");
    navi_slider_f("##upd", &u.upd_hz, 0.5f, 30.f, "%.1f Гц", -1.f, true);
    ImGui::TextColored(kDim, "Масштаб интерфейса (%.0f×%.0f)", W, H);
    bool sc_commit = false;
    navi_slider_f("##scale", &u.ui_scale_edit, 0.75f, 2.50f, "x%.2f", -1.f, false, &sc_commit);
    if (sc_commit) {
        u.ui_scale = u.ui_scale_edit;
        scale_style(u.ui_scale);
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("crt");
    ImGui::SameLine();
    toggle("scan", &u.scanlines);
    ImGui::SameLine(0, fs * 1.0f);
    ImGui::TextUnformatted("lite");
    ImGui::SameLine();
    if (toggle("lite", &u.lite_user)) {
        g_lite = u.lite_user;
        sync_lite_style();
    }

    if (ImGui::CollapsingHeader("обработка dsp")) {
        ImGui::Checkbox("Убирать DC", &u.prm.remove_dc);
        ImGui::Checkbox("Компенсация CFO и фазы", &u.prm.comp_cfo);
        if (u.prm.sync != 0) {
            ImGui::TextColored(kDim, "ζ петли");
            navi_slider_d("##zeta", &u.prm.zeta, 0.3, 3.0, "%.2f");
            ImGui::TextColored(kDim, "G_D");
            navi_slider_d("##gd", &u.prm.gd, 0.2, 5.0, "%.2f", -1.f, true);
            ImGui::TextColored(kDim, "B_loop CFO");
            navi_slider_d("##cb", &u.prm.cfo_bloop, 0.001, 0.1, "%.4f", -1.f, true);
            ImGui::TextColored(kDim, "ζ CFO");
            navi_slider_d("##cz", &u.prm.cfo_zeta, 0.5, 3.0, "%.2f");
        } else {
            ImGui::TextColored(kDim, "Параметры петли появятся при выборе ZC, Гарднера или М и М.");
        }
    }

    if (ImGui::CollapsingHeader("диагностика")) {
        const ImGuiIO &io = ImGui::GetIO();
        const Result &r = u.res;
        ImGui::Text("%.1f FPS, DSP %.2f мс", io.Framerate, u.proc_ms);
        ImGui::TextColored(g_lite ? kWarn : kDim, "GL: %s", u.renderer.empty() ? "?" : u.renderer.c_str());
        ImGui::TextColored(kDim, "RX %s  TX %s", rxu.empty() ? "-" : rxu.c_str(), txu.empty() ? "-" : txu.c_str());
        if (!note.empty()) ImGui::TextColored(kDim, "Режим: %s", note.c_str());
        ImGui::TextColored(kDim, "Отсчётов: %llu", (unsigned long long)total);
        ImGui::TextColored(kDim, "DC %.1f %+.1fj | CFO %.0f/%.0f Гц | φ %.1f°",
                           r.dc_re, r.dc_im, r.coarse_hz, r.fine_hz, r.phase_deg);
        ImGui::PlotLines("##fps", u.fps_hist, 120, u.fps_pos, nullptr, 0, 120, ImVec2(-1, fs * 2.f));
        ImGui::BeginChild("##log", ImVec2(0, fs * 9.f), ImGuiChildFlags_Borders);
        for (const auto &l : blog) ImGui::TextColored(kAccent, "link  %s", l.c_str());
        for (const auto &l : g_events) ImGui::TextUnformatted(l.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.f);
        ImGui::EndChild();
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
