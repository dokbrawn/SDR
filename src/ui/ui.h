#pragma once
#include "backend.h"
#include "timing.h"
#include "imgui.h"
#include "implot.h"
#include <deque>
#include <string>
#include <vector>

inline const ImVec4 kBgCanvas(0.031f, 0.035f, 0.051f, 1.f);
inline const ImVec4 kBgPanel(0.059f, 0.067f, 0.090f, 0.84f);
inline const ImVec4 kBgWell(0.020f, 0.024f, 0.035f, 1.f);
inline const ImVec4 kBorder(0.188f, 0.275f, 0.396f, 1.f);
inline const ImVec4 kText(0.902f, 0.890f, 0.855f, 1.f);
inline const ImVec4 kDim(0.490f, 0.525f, 0.580f, 1.f);
inline const ImVec4 kWhite(0.965f, 0.953f, 0.925f, 1.f);
inline const ImVec4 kAccent(0.886f, 0.365f, 0.275f, 1.f);
inline const ImVec4 kGood(0.380f, 0.745f, 0.565f, 1.f);
inline const ImVec4 kWarn(0.820f, 0.560f, 0.240f, 1.f);
inline const ImVec4 kBad(0.790f, 0.305f, 0.455f, 1.f);
inline const ImVec4 kI(0.440f, 0.695f, 0.825f, 0.95f);
inline const ImVec4 kQ(0.840f, 0.755f, 0.630f, 0.92f);

extern float g_dt;
extern double g_time;
extern bool g_lite;
extern std::deque<std::string> g_events;

void ev(const char *fmt, ...);

inline ImU32 C32(ImVec4 c, float a = 1.f) {
    c.w *= a;
    return ImGui::GetColorU32(c);
}
inline ImVec4 mix(const ImVec4 &a, const ImVec4 &b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float ease_out(float t) {
    t = clamp01(t);
    return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
}
inline float anim(ImGuiID id, float target, float speed = 14.f) {
    float *v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    *v += (target - *v) * (1.f - std::exp(-speed * g_dt));
    return *v;
}
inline void approach(float &v, float target, float speed) {
    v += (target - v) * (1.f - std::exp(-speed * g_dt));
}
inline ImVec2 operator+(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }
inline ImVec2 operator-(ImVec2 a, ImVec2 b) { return ImVec2(a.x - b.x, a.y - b.y); }

void navi_panel(ImDrawList *dl, ImVec2 a, ImVec2 b, bool active = false, ImVec4 tint = kAccent);
void corner_brackets(ImDrawList *dl, ImVec2 a, ImVec2 b, float len, ImU32 col, float thick = 1.5f);
void backdrop(ImVec2 sz);
bool pill(const char *label, bool on, ImVec2 sz, ImVec4 tint = kAccent);
bool segmented(const char *id, const char *const *items, int n, int &sel, float item_w, float h);
bool toggle(const char *id, bool *v);
bool navi_slider_i(const char *id, int *v, int lo, int hi, const char *fmt, float w = -1.f);
bool navi_slider_f(const char *id, float *v, float lo, float hi, const char *fmt, float w = -1.f, bool log = false,
                   bool *committed = nullptr);
bool navi_slider_d(const char *id, double *v, double lo, double hi, const char *fmt, float w = -1.f, bool log = false,
                   bool *committed = nullptr);
void led(ImDrawList *dl, ImVec2 c, float r, ImVec4 col, bool pulse);
void icon_play(ImDrawList *dl, ImVec2 c, float r, ImU32 col);
void icon_pause(ImDrawList *dl, ImVec2 c, float r, ImU32 col);
void icon_gear(ImDrawList *dl, ImVec2 c, float r, ImU32 col, float rot);
void icon_close(ImDrawList *dl, ImVec2 c, float r, ImU32 col);
void icon_min(ImDrawList *dl, ImVec2 c, float r, ImU32 col);
void icon_max(ImDrawList *dl, ImVec2 c, float r, ImU32 col);

template <class F>
bool square_button(const char *id, float d, F draw_icon) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##r", ImVec2(d, d));
    const float h = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f);
    const float press = ImGui::IsItemActive() ? 0.90f : 1.f;
    const ImVec2 b = p + ImVec2(d, d);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, b, C32(mix(kBgWell, kText, h * 0.08f), 0.98f));
    dl->AddRect(p, b, C32(mix(kBorder, kText, h * 0.55f)));
    if (h > 0.05f) dl->AddRectFilled(ImVec2(p.x, b.y - 2.f), ImVec2(p.x + d * h, b.y), C32(kAccent, 0.85f));
    const ImVec2 c(p.x + d * 0.5f, p.y + d * 0.5f);
    draw_icon(dl, c, d * 0.28f * press, C32(mix(kDim, kText, h)), h);
    ImGui::PopID();
    return clicked;
}

void scatter(const char *l, const float *x, const float *y, int n, float sz, ImVec4 c);
template <class T>
inline void line_c(const char *l, const T *x, const T *y, int n, ImVec4 c, float w = 1.8f) {
#if defined(IMPLOT_VERSION_NUM) && IMPLOT_VERSION_NUM >= 10000
    ImPlot::PlotLine(l, x, y, n, ImPlotSpec(ImPlotProp_LineColor, c, ImPlotProp_LineWeight, w));
#else
    ImPlot::SetNextLineStyle(c, w);
    ImPlot::PlotLine(l, x, y, n);
#endif
}
void shaded_c(const char *l, const float *x, const float *y, int n, double yref, ImVec4 c, float alpha);
void line_idx(const char *l, const float *y, int n, ImVec4 c);
void inf_lines(const char *l, const double *x, int n, ImVec4 c, float w);
void inf_lines_h(const char *l, const double *y, int n, ImVec4 c, float w);
ImPlotColormap navi_colormap();

constexpr int WF_ROWS = 160, WF_COLS = 256;
struct Waterfall {
    int last_mode = -1, same_mode_rows = 0;
    uint64_t revision = 0;
    std::vector<float> db = std::vector<float>(WF_ROWS * WF_COLS, -20.f);
    std::vector<float> spec_db = std::vector<float>(WF_COLS, 0.f);
};
void wf_push(Waterfall &w, const std::vector<cplx> &x, int mode, const Result &r);

constexpr size_t TAPE_MAX = 10000000;
constexpr int ARCH_STEP = 256;
constexpr size_t ARCH_MAX = 15000000;
struct ArchBin { int16_t mi, Mi, mq, Mq; uint16_t pm; };
inline const char *const kSceneName[] = {
    "00 обзор", "01 сигнал", "02 символы", "03 синхр", "04 маркер", "05 водопад"
};
constexpr int kNumScenes = 6;

struct Trail { std::vector<float> x, y; };
struct Ui {
    Params prm;
    Result res;
    std::vector<cplx> x;
    Waterfall wf;
    float rx_gain = 40.f, tx_gain = 30.f;
    bool tx_on = false, rec = false, paused = false, drawer = false;
    double glyph_settle[32] = {};
    bool glyph_ready[32] = {};
    int scene = 0, last_scene = 0;
    float scene_t = 1.f, drawer_t = 0.f, gear_rot = 0.f;
    float span_ms = 50.f; int span_idx = 1;
    bool follow = true, show_i = true, show_q = true, show_abs = false, show_edges = true;
    float ym_s = 300.f, eye_ym = 300.f;
    std::vector<int16_t> tape = std::vector<int16_t>(2 * TAPE_MAX, 0);
    uint64_t tape_seen = 0, wf_seen = 0;
    std::vector<cplx> wf_x;
    double next_proc = 0.0, next_row = 0.0, next_fps = 0.0;
    std::vector<ArchBin> arch;
    uint64_t arch_base = 0;
    int16_t arch_mi = 32767, arch_Mi = -32768, arch_mq = 32767, arch_Mq = -32768;
    uint32_t arch_pm = 0;
    int arch_cnt = 0;
    std::deque<double> marks_ms;
    uint64_t snap_start = 0, last_edge = 0;
    std::vector<double> vx, vi, vq, vm;
    int64_t c_j0 = -1, c_j1 = -1, c_end = -1, c_step = -1; int c_px = 0;
    std::deque<Trail> trail;
    int naive_off = 0; std::vector<float> nx, ny;
    int res_serial = 0;
    int wf_mode = 1;
    float upd_hz = 5.f, ui_scale = 1.f, ui_scale_edit = 1.f;
    bool lite_user = false;
    bool scanlines = true;
    double proc_ms = 0; float fps_hist[120] = {0}; int fps_pos = 0;
    std::string renderer;
    int last_state = -1;
    bool was_locked = false; float lock_t = 1.f;
    bool had_signal = false; double lost_t = -10.0;
    double scene_t0 = -10.0;
    int win_cmd = 0;
    float drag_h = 0.f;
};

void layer_plate(const Ui &u, ImVec2 sz);
void apply_style(float scale = 1.f);
void scale_style(float scale);
void sync_lite_style();
std::string find_font();
void tape_pull(Shared &S, Ui &u);
void update_naive(Ui &u);
void scene_overview(Ui &u, ImVec2 avail);
void scene_time(Ui &u, ImVec2 avail);
void scene_symbols(Ui &u, ImVec2 avail);
void scene_sync(Ui &u, ImVec2 avail);
void scene_marker(Ui &u, ImVec2 avail);
void scene_waterfall(Ui &u, ImVec2 avail);
void top_bar(Ui &u, Shared &S, bool sim, float W, float y0, float bh, float mg);
void bottom_bar(Ui &u, Shared &S, float W, float y0, float bh, float mg);
void drawer_ui(Ui &u, Shared &S, const std::string &rxu, const std::string &txu, const std::string &note, uint64_t total, const std::vector<std::string> &blog, float W, float H);
