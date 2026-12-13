#include "ui.h"
#include <SDL.h>
#include <cstdarg>
#include <cstring>
#include <type_traits>
#include <unistd.h>

float g_dt = 1.f / 60.f;
double g_time = 0;
bool g_lite = false;
std::deque<std::string> g_events;

void ev(const char *fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    char t[32];
    snprintf(t, sizeof t, "[%6.1f] ", g_time);
    g_events.push_back(std::string(t) + b);
    if (g_events.size() > 300) g_events.pop_front();
}

void corner_brackets(ImDrawList *dl, ImVec2 a, ImVec2 b, float len, ImU32 col, float thick) {
    const float l = std::min(len, std::min((b.x - a.x) * 0.25f, (b.y - a.y) * 0.25f));
    dl->AddLine(ImVec2(a.x, a.y + l), a, col, thick);
    dl->AddLine(a, ImVec2(a.x + l, a.y), col, thick);
    dl->AddLine(ImVec2(b.x - l, a.y), ImVec2(b.x, a.y), col, thick);
    dl->AddLine(ImVec2(b.x, a.y), ImVec2(b.x, a.y + l), col, thick);
    dl->AddLine(ImVec2(a.x, b.y - l), ImVec2(a.x, b.y), col, thick);
    dl->AddLine(ImVec2(a.x, b.y), ImVec2(a.x + l, b.y), col, thick);
    dl->AddLine(ImVec2(b.x - l, b.y), b, col, thick);
    dl->AddLine(ImVec2(b.x, b.y - l), b, col, thick);
}

void navi_panel(ImDrawList *dl, ImVec2 a, ImVec2 b, bool active, ImVec4 tint) {
    dl->AddRectFilled(a, b, C32(kBgPanel), 0.f);
    const ImVec4 edge = active ? mix(kBorder, tint, 0.65f) : kBorder;
    dl->AddRect(a, b, C32(edge), 0.f, 0, 1.f);
    dl->AddRectFilled(a, ImVec2(a.x + (active ? 3.f : 2.f), b.y), C32(tint, active ? 0.90f : 0.42f));
    if (!g_lite) {
        dl->AddLine(ImVec2(a.x + 2.f, a.y + 1.f), ImVec2(b.x - 1.f, a.y + 1.f), C32(kI, active ? 0.22f : 0.09f), 1.f);
    }
}

void backdrop(ImVec2 sz) {
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const ImVec4 top(0.055f, 0.063f, 0.094f, 1.f), bottom(0.018f, 0.020f, 0.030f, 1.f);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), sz, C32(top), C32(top), C32(bottom), C32(bottom));
    if (g_lite) return;

    const float t = (float)g_time, gr = std::min(sz.x, sz.y);
    const float breath = 1.f + 0.15f * std::sin(t * 0.45f);
    const ImVec2 warm(sz.x * 0.10f, sz.y * 0.92f), cold(sz.x * 0.86f, sz.y * 0.10f);
    for (int k = 0; k < 13; k++) {
        dl->AddCircleFilled(warm, gr * (0.08f + 0.035f * k) * breath, C32(kAccent, 0.010f), 48);
        if (k < 9) dl->AddCircleFilled(cold, gr * (0.06f + 0.03f * k), C32(kI, 0.007f), 48);
    }

    const ImU32 pole = C32(kDim, 0.20f);
    const float px[2] = {sz.x * 0.06f, sz.x * 0.94f}, bars[2] = {sz.y * 0.13f, sz.y * 0.21f};
    const float arm = sz.x * 0.032f, hook = arm * 0.85f;
    for (float x : px) {
        dl->AddLine(ImVec2(x, sz.y * 0.05f), ImVec2(x, sz.y), pole, 4.f);
        for (float y : bars) {
            dl->AddLine(ImVec2(x - arm, y), ImVec2(x + arm, y), pole, 2.4f);
            for (float s : {-1.f, 1.f})
                dl->AddRectFilled(ImVec2(x + s * hook - 2.f, y - 6.f), ImVec2(x + s * hook + 2.f, y), pole);
        }
    }
    struct Wire { float x0, y0, x1, y1, sag; bool paper; };
    const Wire wires[] = {
        {px[0] - hook, bars[0], px[1] - hook, bars[0], 0.09f, false},
        {px[0] + hook, bars[0], px[1] + hook, bars[0], 0.11f, true},
        {px[0] - hook, bars[1], px[1] - hook, bars[1], 0.14f, false},
        {px[0] + hook, bars[1], px[1] + hook, bars[1], 0.18f, true},
        {px[1] + hook, bars[0], sz.x * 1.25f, bars[0] + sz.y * 0.06f, 0.05f, false},
        {-sz.x * 0.25f, bars[1] + sz.y * 0.04f, px[0] - hook, bars[1], 0.06f, true},
    };
    int k = 0;
    for (const Wire &w : wires) {
        const float sway = 3.f * std::sin(t * 0.63f + 1.7f * k++);
        const ImVec2 a(w.x0, w.y0), b(w.x1, w.y1);
        const float mid_y = (a.y + b.y) * 0.5f + w.sag * sz.y + sway;
        const ImVec2 c((a.x + b.x) * 0.5f + sway * 0.5f, 2.f * mid_y - (a.y + b.y) * 0.5f);
        dl->AddBezierQuadratic(a, c, b, w.paper ? C32(kText, 0.07f) : C32(kBorder, 0.5f), 1.1f, 64);
    }

    for (float x = 96.f; x < sz.x; x += 96.f) {
        for (float y = 96.f; y < sz.y; y += 96.f) {
            dl->AddLine(ImVec2(x - 3.f, y), ImVec2(x + 3.f, y), C32(kBorder, 0.18f), 1.f);
            dl->AddLine(ImVec2(x, y - 3.f), ImVec2(x, y + 3.f), C32(kBorder, 0.18f), 1.f);
        }
    }
}

void layer_plate(const Ui &u, ImVec2 sz) {
    const float t = (float)(g_time - u.scene_t0);
    if (g_lite || t < 0.f || t > 2.15f) return;
    const float a = t < 0.15f ? t / 0.15f : (t < 1.35f ? 1.f : std::max(0.f, 1.f - (t - 1.35f) / 0.8f));
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float fs = ImGui::GetFontSize(), big = fs * 2.4f;
    const char *name = kSceneName[std::clamp(u.scene, 0, kNumScenes - 1)];
    char head[32];
    snprintf(head, sizeof head, "сцена %.2s", name);
    const float jx = t < 0.25f ? std::sin(t * 140.f) * 3.f : 0.f;
    const ImVec2 p(sz.x * 0.07f + jx, sz.y * 0.60f);
    const ImVec2 hs = ImGui::GetFont()->CalcTextSizeA(big, 1e9f, 0.f, head);
    const ImVec2 ns = ImGui::CalcTextSize(name + 3);
    const ImVec2 b(p.x + std::max(hs.x, ns.x) + fs * 1.6f, p.y + hs.y + ns.y + fs * 0.9f);
    dl->AddRectFilled(p, b, C32(kBgCanvas, 0.55f * a));
    dl->AddRectFilled(p, ImVec2(p.x + 3.f, b.y), C32(kAccent, a));
    dl->AddText(ImGui::GetFont(), big, ImVec2(p.x + fs * 0.8f, p.y + fs * 0.35f), C32(kWhite, a), head);
    dl->AddText(ImVec2(p.x + fs * 0.8f, p.y + fs * 0.45f + hs.y), C32(kText, 0.8f * a), name + 3);
}

bool pill(const char *label, bool on, ImVec2 sz, ImVec4 tint) {
    ImGui::PushID(label);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##b", sz);
    const bool hov = ImGui::IsItemHovered();
    const float h = anim(ImGui::GetID("h"), hov ? 1.f : 0.f);
    const float a = anim(ImGui::GetID("a"), on ? 1.f : 0.f);
    const ImVec2 b = p + sz;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, b, C32(mix(kBgWell, tint, 0.16f * a + 0.08f * h), 0.96f), 0.f);
    dl->AddRect(p, b, C32(mix(kBorder, tint, std::max(a * 0.90f, h * 0.60f))), 0.f);
    if (a > 0.05f) {
        dl->AddRectFilled(ImVec2(p.x + 2.f, p.y + 4.f), ImVec2(p.x + 4.f, b.y - 4.f), C32(tint, a));
    }
    const char *vis_end = std::strstr(label, "##");
    const ImVec2 ts = ImGui::CalcTextSize(label, vis_end);
    dl->AddText(ImVec2(p.x + (sz.x - ts.x) * 0.5f + 2.f * a, p.y + (sz.y - ts.y) * 0.5f),
                C32(mix(kDim, kText, std::max(a, h * 0.8f))), label, vis_end);
    ImGui::PopID();
    return clicked;
}

bool segmented(const char *id, const char *const *items, int n, int &sel, float item_w, float h) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float w = item_w * n;
    dl->AddRectFilled(p, p + ImVec2(w, h), C32(kBgWell), 0.f);
    dl->AddRect(p, p + ImVec2(w, h), C32(kBorder), 0.f);

    const float x = anim(ImGui::GetID("x"), sel * item_w, 18.f);
    const ImVec2 sa = p + ImVec2(x + 1.f, 1.f);
    const ImVec2 sb = p + ImVec2(x + item_w - 1.f, h - 1.f);
    dl->AddRectFilled(sa, sb, C32(kAccent, 0.16f), 0.f);
    dl->AddRect(sa, sb, C32(kAccent, 0.70f), 0.f);
    dl->AddRectFilled(ImVec2(sa.x + 2.f, sb.y - 2.f), ImVec2(sb.x - 2.f, sb.y), C32(kAccent));

    bool changed = false;
    for (int i = 0; i < n; i++) {
        ImGui::SetCursorScreenPos(p + ImVec2(i * item_w, 0.f));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##s", ImVec2(item_w, h)) && sel != i) {
            sel = i;
            changed = true;
        }
        const bool hov = ImGui::IsItemHovered();
        const float t = anim(ImGui::GetID("t"), sel == i ? 1.f : 0.f, 16.f);
        const ImVec2 ts = ImGui::CalcTextSize(items[i]);
        dl->AddText(p + ImVec2(i * item_w + (item_w - ts.x) * 0.5f, (h - ts.y) * 0.5f),
                    C32(mix(hov ? kText : kDim, kText, t)), items[i]);
        if (i + 1 < n) {
            dl->AddLine(p + ImVec2((i + 1) * item_w, 4.f), p + ImVec2((i + 1) * item_w, h - 4.f), C32(kBorder, 0.6f));
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    return changed;
}

bool toggle(const char *id, bool *v) {
    ImGui::PushID(id);
    const float h = ImGui::GetFontSize() * 1.25f;
    const float w = h * 1.85f;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##t", ImVec2(w, h));
    if (clicked) *v = !*v;
    const float a = anim(ImGui::GetID("a"), *v ? 1.f : 0.f, 16.f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, p + ImVec2(w, h), C32(mix(kBgWell, kGood, 0.22f * a), 0.98f), 2.f);
    dl->AddRect(p, p + ImVec2(w, h), C32(mix(kBorder, kGood, 0.8f * a)), 2.f);
    const float pad = 3.f;
    const float kw = h - 2.f * pad;
    const float kx = p.x + pad + a * (w - h);
    dl->AddRectFilled(ImVec2(kx, p.y + pad), ImVec2(kx + kw, p.y + h - pad), C32(mix(kDim, kGood, a)), 1.f);
    ImGui::PopID();
    return clicked;
}

template <class T>
static bool navi_slider_impl(const char *id, T *v, T lo, T hi, const char *fmt, float w, bool log,
                             bool *committed = nullptr) {
    ImGui::PushID(id);
    const float fs = ImGui::GetFontSize();
    const float avail = w > 0.f ? w : std::max(80.f, ImGui::GetContentRegionAvail().x);
    const float h = fs * 1.35f;
    auto fmt_val = [&](char *dst, size_t n, T val) {
        if constexpr (std::is_integral_v<T>) snprintf(dst, n, fmt, (int)val);
        else snprintf(dst, n, fmt, (double)val);
    };
    char val_buf[48], max_buf[48];
    fmt_val(val_buf, sizeof val_buf, *v);
    fmt_val(max_buf, sizeof max_buf, hi);
    const float val_w = std::max(ImGui::CalcTextSize(val_buf).x, ImGui::CalcTextSize(max_buf).x) + fs * 0.5f;
    const float track_w = std::max(44.f, avail - val_w - fs * 0.5f);

    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##sl", ImVec2(avail, h));
    const bool hov = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();

    double norm = 0.0;
    if (hi > lo) {
        if (log && lo > 0 && hi > 0) {
            norm = std::log((double)*v / (double)lo) / std::log((double)hi / (double)lo);
        } else {
            norm = ((double)*v - (double)lo) / ((double)hi - (double)lo);
        }
    }
    norm = clamp01((float)norm);

    bool changed = false;
    if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left) && track_w > 1.f) {
        const double t = clamp01((ImGui::GetIO().MousePos.x - p.x) / track_w);
        const double raw = (log && lo > 0 && hi > 0)
            ? (double)lo * std::pow((double)hi / (double)lo, t)
            : (double)lo + t * ((double)hi - (double)lo);
        T next_val;
        if constexpr (std::is_integral_v<T>) next_val = (T)std::llround(raw);
        else next_val = (T)raw;
        next_val = std::clamp(next_val, lo, hi);
        if (next_val != *v) {
            *v = next_val;
            changed = true;
            if (hi > lo && !log) norm = ((double)*v - (double)lo) / ((double)hi - (double)lo);
            else norm = t;
        }
    }
    bool *ed = ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("ed"), false);
    if (changed) *ed = true;
    if (!active && *ed) {
        *ed = false;
        if (committed) *committed = true;
    }

    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float cy = p.y + h * 0.5f;
    const float th = std::max(4.f, fs * 0.27f);
    const ImVec2 ta(p.x, cy - th * 0.5f);
    const ImVec2 tb(p.x + track_w, cy + th * 0.5f);
    dl->AddRectFilled(ta, tb, C32(kBgWell), 1.f);
    dl->AddRect(ta, tb, C32(mix(kBorder, kAccent, (hov || active) ? 0.7f : 0.f)), 1.f);

    const float fx = p.x + (float)norm * track_w;
    if (fx > p.x + 1.f) {
        dl->AddRectFilled(ta, ImVec2(fx, tb.y), C32(kAccent, active ? 0.75f : 0.50f), 1.f);
    }
    const float kw = std::max(3.f, fs * 0.18f);
    const float kh = h * 0.78f;
    dl->AddRectFilled(ImVec2(fx - kw * 0.5f, cy - kh * 0.5f), ImVec2(fx + kw * 0.5f, cy + kh * 0.5f),
                      C32(active ? kText : kAccent), 1.f);

    fmt_val(val_buf, sizeof val_buf, *v);
    const ImVec2 ts = ImGui::CalcTextSize(val_buf);
    dl->AddText(ImVec2(p.x + track_w + fs * 0.5f, cy - ts.y * 0.5f), C32(kText), val_buf);

    ImGui::PopID();
    return changed;
}

bool navi_slider_i(const char *id, int *v, int lo, int hi, const char *fmt, float w) {
    return navi_slider_impl(id, v, lo, hi, fmt, w, false, nullptr);
}

bool navi_slider_f(const char *id, float *v, float lo, float hi, const char *fmt, float w, bool log, bool *committed) {
    return navi_slider_impl(id, v, lo, hi, fmt, w, log, committed);
}

bool navi_slider_d(const char *id, double *v, double lo, double hi, const char *fmt, float w, bool log, bool *committed) {
    return navi_slider_impl(id, v, lo, hi, fmt, w, log, committed);
}

void led(ImDrawList *dl, ImVec2 c, float r, ImVec4 col, bool pulse) {
    if (pulse && !g_lite) {
        const float k = 0.5f + 0.5f * std::sin((float)g_time * 4.f);
        dl->AddRect(c - ImVec2(r * 1.8f, r * 1.8f), c + ImVec2(r * 1.8f, r * 1.8f), C32(col, 0.25f * k), 1.f);
    }
    dl->AddRectFilled(c - ImVec2(r, r), c + ImVec2(r, r), C32(col), 1.f);
}

void icon_play(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
    dl->AddTriangleFilled(ImVec2(c.x - r * 0.55f, c.y - r * 0.75f),
                          ImVec2(c.x - r * 0.55f, c.y + r * 0.75f),
                          ImVec2(c.x + r * 0.8f, c.y), col);
}

void icon_pause(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
    dl->AddRectFilled(ImVec2(c.x - r * 0.6f, c.y - r * 0.7f), ImVec2(c.x - r * 0.15f, c.y + r * 0.7f), col, 1.f);
    dl->AddRectFilled(ImVec2(c.x + r * 0.15f, c.y - r * 0.7f), ImVec2(c.x + r * 0.6f, c.y + r * 0.7f), col, 1.f);
}

void icon_gear(ImDrawList *dl, ImVec2 c, float r, ImU32 col, float rot) {
    for (int k = 0; k < 6; k++) {
        const float a = rot + k * (float)M_PI / 3.f;
        const float ca = std::cos(a), sa = std::sin(a);
        dl->AddLine(ImVec2(c.x + ca * r * 0.62f, c.y + sa * r * 0.62f),
                    ImVec2(c.x + ca * r * 1.02f, c.y + sa * r * 1.02f), col, std::max(1.8f, r * 0.28f));
    }
    dl->AddCircle(c, r * 0.58f, col, 20, std::max(1.6f, r * 0.22f));
    dl->AddCircleFilled(c, r * 0.18f, col, 12);
}

void icon_close(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
    dl->AddLine(ImVec2(c.x - r * 0.6f, c.y - r * 0.6f), ImVec2(c.x + r * 0.6f, c.y + r * 0.6f), col, 2.f);
    dl->AddLine(ImVec2(c.x - r * 0.6f, c.y + r * 0.6f), ImVec2(c.x + r * 0.6f, c.y - r * 0.6f), col, 2.f);
}

void icon_min(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
    dl->AddLine(ImVec2(c.x - r * 0.65f, c.y + r * 0.35f), ImVec2(c.x + r * 0.65f, c.y + r * 0.35f), col, 2.f);
}

void icon_max(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
    dl->AddRect(ImVec2(c.x - r * 0.60f, c.y - r * 0.60f), ImVec2(c.x + r * 0.60f, c.y + r * 0.60f), col, 0.f, 0, 1.8f);
}

void scatter(const char *l, const float *x, const float *y, int n, float sz, ImVec4 c) {
#if defined(IMPLOT_VERSION_NUM) && IMPLOT_VERSION_NUM >= 10000
    ImPlot::PlotScatter(l, x, y, n,
                        ImPlotSpec(ImPlotProp_Marker, ImPlotMarker_Circle, ImPlotProp_MarkerSize, sz,
                                   ImPlotProp_MarkerFillColor, c, ImPlotProp_MarkerLineColor, c,
                                   ImPlotProp_FillAlpha, c.w));
#else
    ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, sz, c, IMPLOT_AUTO, c);
    ImPlot::PlotScatter(l, x, y, n);
#endif
}

void shaded_c(const char *l, const float *x, const float *y, int n, double yref, ImVec4 c, float alpha) {
#if defined(IMPLOT_VERSION_NUM) && IMPLOT_VERSION_NUM >= 10000
    ImPlot::PlotShaded(l, x, y, n, yref, ImPlotSpec(ImPlotProp_FillColor, c, ImPlotProp_FillAlpha, alpha));
#else
    ImPlot::SetNextFillStyle(c, alpha);
    ImPlot::PlotShaded(l, x, y, n, yref);
#endif
}

void line_idx(const char *l, const float *y, int n, ImVec4 c) {
    static std::vector<float> xs;
    if ((int)xs.size() < n) {
        const size_t o = xs.size();
        xs.resize(n);
        for (size_t i = o; i < xs.size(); i++) xs[i] = (float)i;
    }
    line_c(l, xs.data(), y, n, c);
}

void inf_lines(const char *l, const double *x, int n, ImVec4 c, float w) {
#if defined(IMPLOT_VERSION_NUM) && IMPLOT_VERSION_NUM >= 10000
    ImPlot::PlotInfLines(l, x, n, ImPlotSpec(ImPlotProp_LineColor, c, ImPlotProp_LineWeight, w));
#else
    ImPlot::SetNextLineStyle(c, w);
    ImPlot::PlotInfLines(l, x, n);
#endif
}

void inf_lines_h(const char *l, const double *y, int n, ImVec4 c, float w) {
#if defined(IMPLOT_VERSION_NUM) && IMPLOT_VERSION_NUM >= 10000
    ImPlot::PlotInfLines(l, y, n,
                         ImPlotSpec(ImPlotProp_LineColor, c, ImPlotProp_LineWeight, w,
                                    ImPlotProp_Flags, ImPlotInfLinesFlags_Horizontal));
#else
    ImPlot::SetNextLineStyle(c, w);
    ImPlot::PlotInfLines(l, y, n, ImPlotInfLinesFlags_Horizontal);
#endif
}

ImPlotColormap navi_colormap() {
    static ImPlotColormap cmap = -1;
    if (cmap == -1) {
        static const ImVec4 stops[5] = {
            ImVec4(0.024f, 0.031f, 0.055f, 1.f),
            ImVec4(0.145f, 0.235f, 0.345f, 1.f),
            ImVec4(0.560f, 0.475f, 0.375f, 1.f),
            ImVec4(0.915f, 0.890f, 0.835f, 1.f),
            ImVec4(0.840f, 0.335f, 0.295f, 1.f),
        };
        cmap = ImPlot::AddColormap("Phosphor", stops, 5, false);
    }
    return cmap;
}

void wf_push(Waterfall &w, const std::vector<cplx> &x, int mode, const Result &r) {
    const int N = (int)x.size();
    if (N < 2 * TTI) return;
    int start = N - 2 * TTI;
    if (r.signal && r.edges.size() >= 2) {
        for (size_t i = 0; i < r.edges.size(); i += 2) {
            if (r.edges[i] + 2 * TTI <= N) start = (int)r.edges[i];
        }
    }
    const cplx *p = x.data() + start;

    std::vector<double> acc(WF_COLS, 0.0);
    std::vector<cplx> f(WF_COLS);
    const int len = (start == N - 2 * TTI && !r.signal) ? 2 * TTI : BURST_LEN;
    int segs = 0;
    for (int o = 0; o + WF_COLS <= len; o += WF_COLS, segs++) {
        for (int k = 0; k < WF_COLS; k++) {
            f[k] = p[o + k] * (0.5f - 0.5f * std::cos(2.f * (float)M_PI * k / WF_COLS));
        }
        fftx(f);
        for (int k = 0; k < WF_COLS; k++) acc[(k + WF_COLS / 2) % WF_COLS] += std::norm(f[k]);
    }
    if (segs > 0) {
        for (int c = 0; c < WF_COLS; c++) w.spec_db[c] = 10.f * std::log10((float)(acc[c] / segs) + 1.f);
    } else {
        std::fill(w.spec_db.begin(), w.spec_db.end(), 0.f);
    }

    std::memmove(&w.db[WF_COLS], &w.db[0], sizeof(float) * WF_COLS * (WF_ROWS - 1));
    float *row = &w.db[0];
    if (mode == 0) {
        const int per = 2 * TTI / WF_COLS;
        for (int c = 0; c < WF_COLS; c++) {
            double s = 0.0;
            for (int k = 0; k < per; k++) s += std::norm(p[c * per + k]);
            row[c] = 10.f * std::log10((float)(s / per) + 1.f);
        }
    } else {
        std::copy(w.spec_db.begin(), w.spec_db.end(), row);
    }
    w.same_mode_rows = mode == w.last_mode ? std::min(WF_ROWS, w.same_mode_rows + 1) : 1;
    w.last_mode = mode;
    ++w.revision;
}

void scale_style(float scale) {
    ImGuiStyle &s = ImGui::GetStyle();
    s.FramePadding = ImVec2(std::round(8.f * scale), std::round(5.f * scale));
    s.ItemSpacing = ImVec2(std::round(8.f * scale), std::round(7.f * scale));
    s.GrabMinSize = std::round(14.f * scale);
    s.ScrollbarSize = std::round(12.f * scale);
    ImPlotStyle &ps = ImPlot::GetStyle();
    ps.PlotPadding = ImVec2(std::round(8.f * scale), std::round(8.f * scale));
}

void apply_style(float scale) {
    ImGuiStyle &s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 0;
    s.FrameRounding = 0;
    s.GrabRounding = 0;
    s.ChildRounding = 0;
    s.PopupRounding = 0;
    s.ScrollbarRounding = 0;
    s.WindowBorderSize = 0;
    s.ChildBorderSize = 0;
    s.FrameBorderSize = 1;
    s.PopupBorderSize = 1;

    ImVec4 *c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(kBgPanel.x, kBgPanel.y, kBgPanel.z, 0.98f);
    c[ImGuiCol_Border] = kBorder;
    c[ImGuiCol_FrameBg] = kBgWell;
    c[ImGuiCol_FrameBgHovered] = mix(kBgWell, kAccent, 0.10f);
    c[ImGuiCol_FrameBgActive] = mix(kBgWell, kAccent, 0.18f);
    c[ImGuiCol_Header] = mix(kBgPanel, kAccent, 0.10f);
    c[ImGuiCol_HeaderHovered] = mix(kBgPanel, kAccent, 0.18f);
    c[ImGuiCol_HeaderActive] = mix(kBgPanel, kAccent, 0.25f);
    c[ImGuiCol_Button] = kBgWell;
    c[ImGuiCol_ButtonHovered] = mix(kBgWell, kAccent, 0.14f);
    c[ImGuiCol_ButtonActive] = mix(kBgWell, kAccent, 0.24f);
    c[ImGuiCol_ScrollbarBg] = kBgWell;
    c[ImGuiCol_ScrollbarGrab] = kBorder;
    c[ImGuiCol_ScrollbarGrabHovered] = mix(kBorder, kAccent, 0.45f);
    c[ImGuiCol_ScrollbarGrabActive] = kAccent;
    c[ImGuiCol_TitleBg] = kBgPanel;
    c[ImGuiCol_TitleBgActive] = mix(kBgPanel, kAccent, 0.14f);
    c[ImGuiCol_ResizeGrip] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.20f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.50f);
    c[ImGuiCol_ResizeGripActive] = kAccent;
    c[ImGuiCol_NavHighlight] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.65f);
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = kText;
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kDim;
    c[ImGuiCol_Separator] = kBorder;
    c[ImGuiCol_PlotLines] = kAccent;

    ImPlotStyle &ps = ImPlot::GetStyle();
    ImPlot::StyleColorsDark(&ps);
    ps.Colors[ImPlotCol_PlotBg] = ImVec4(kBgWell.x, kBgWell.y, kBgWell.z, 0.72f);
    ps.Colors[ImPlotCol_FrameBg] = ImVec4(0, 0, 0, 0);
    ps.Colors[ImPlotCol_PlotBorder] = kBorder;
    ps.Colors[ImPlotCol_LegendBg] = kBgPanel;
    ps.Colors[ImPlotCol_LegendBorder] = kBorder;
    ps.Colors[ImPlotCol_LegendText] = kText;
    ps.Colors[ImPlotCol_InlayText] = kText;
    ps.Colors[ImPlotCol_AxisGrid] = ImVec4(kBorder.x, kBorder.y, kBorder.z, 0.45f);
    ps.Colors[ImPlotCol_AxisTick] = ImVec4(kBorder.x, kBorder.y, kBorder.z, 0.85f);
    ps.Colors[ImPlotCol_AxisBg] = ImVec4(0, 0, 0, 0);
    ps.Colors[ImPlotCol_AxisBgHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.12f);
    ps.Colors[ImPlotCol_AxisBgActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.22f);
    ps.Colors[ImPlotCol_Selection] = kAccent;
    ps.Colors[ImPlotCol_Crosshairs] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f);
    ps.Colors[ImPlotCol_AxisText] = kDim;
    ps.Colors[ImPlotCol_TitleText] = kText;
    ps.PlotBorderSize = 1;
    scale_style(scale);
    (void)navi_colormap();
}

void sync_lite_style() {
    ImGuiStyle &st = ImGui::GetStyle();
    st.AntiAliasedLines = !g_lite;
    st.AntiAliasedLinesUseTex = !g_lite;
    st.AntiAliasedFill = !g_lite;
}

std::string find_font() {
    if (const char *e = getenv("PLUTO_FONT")) if (access(e, R_OK) == 0) return e;
    static const char *cand[] = {
        "/usr/share/fonts/google-noto-vf/NotoSansMono[wght].ttf",
        "/usr/share/fonts/adwaita-mono-fonts/AdwaitaMono-Regular.ttf",
        "/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf",
        "/usr/local/share/fonts/google-noto/NotoSansMono-Regular.ttf",
        "/usr/share/fonts/google-noto/NotoSansMono-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",
        "/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/TTF/DejaVuSansMono.ttf"};
    for (const char *c : cand) if (access(c, R_OK) == 0) return c;
    return "";
}
