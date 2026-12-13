#include "app.h"
#include "ui.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl2.h"
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cstdint>
#include <thread>
#include <string>

static const ImGuiWindowFlags kNoScroll =
    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground;

using GenFramebuffersFn = void (*)(int, unsigned int *);
using BindFramebufferFn = void (*)(unsigned int, unsigned int);
using FramebufferTexture2DFn = void (*)(unsigned int, unsigned int, unsigned int, unsigned int, int);
using CheckFramebufferStatusFn = unsigned int (*)(unsigned int);
using DeleteFramebuffersFn = void (*)(int, const unsigned int *);
using GenVertexArraysFn = void (*)(int, unsigned int *);
using BindVertexArrayFn = void (*)(unsigned int);
using DeleteVertexArraysFn = void (*)(int, const unsigned int *);
using CreateShaderFn = unsigned int (*)(unsigned int);
using ShaderSourceFn = void (*)(unsigned int, int, const char *const *, const int *);
using CompileShaderFn = void (*)(unsigned int);
using GetShaderivFn = void (*)(unsigned int, unsigned int, int *);
using GetShaderInfoLogFn = void (*)(unsigned int, int, int *, char *);
using DeleteShaderFn = void (*)(unsigned int);
using CreateProgramFn = unsigned int (*)();
using AttachShaderFn = void (*)(unsigned int, unsigned int);
using LinkProgramFn = void (*)(unsigned int);
using GetProgramivFn = void (*)(unsigned int, unsigned int, int *);
using GetProgramInfoLogFn = void (*)(unsigned int, int, int *, char *);
using DeleteProgramFn = void (*)(unsigned int);
using UseProgramFn = void (*)(unsigned int);
using GetUniformLocationFn = int (*)(unsigned int, const char *);
using Uniform1iFn = void (*)(int, int);
using Uniform1fFn = void (*)(int, float);
using Uniform2fFn = void (*)(int, float, float);
using ActiveTextureFn = void (*)(unsigned int);
using DrawArraysFn = void (*)(unsigned int, int, int);

struct GLApi {
    GenFramebuffersFn gen_framebuffers = nullptr;
    BindFramebufferFn bind_framebuffer = nullptr;
    FramebufferTexture2DFn framebuffer_texture_2d = nullptr;
    CheckFramebufferStatusFn check_framebuffer_status = nullptr;
    DeleteFramebuffersFn delete_framebuffers = nullptr;
    GenVertexArraysFn gen_vertex_arrays = nullptr;
    BindVertexArrayFn bind_vertex_array = nullptr;
    DeleteVertexArraysFn delete_vertex_arrays = nullptr;
    CreateShaderFn create_shader = nullptr;
    ShaderSourceFn shader_source = nullptr;
    CompileShaderFn compile_shader = nullptr;
    GetShaderivFn get_shader_iv = nullptr;
    GetShaderInfoLogFn get_shader_log = nullptr;
    DeleteShaderFn delete_shader = nullptr;
    CreateProgramFn create_program = nullptr;
    AttachShaderFn attach_shader = nullptr;
    LinkProgramFn link_program = nullptr;
    GetProgramivFn get_program_iv = nullptr;
    GetProgramInfoLogFn get_program_log = nullptr;
    DeleteProgramFn delete_program = nullptr;
    UseProgramFn use_program = nullptr;
    GetUniformLocationFn get_uniform = nullptr;
    Uniform1iFn uniform_1i = nullptr;
    Uniform1fFn uniform_1f = nullptr;
    Uniform2fFn uniform_2f = nullptr;
    ActiveTextureFn active_texture = nullptr;
    DrawArraysFn draw_arrays = nullptr;

    template <class T> static T proc(const char *name) { return reinterpret_cast<T>(SDL_GL_GetProcAddress(name)); }
    bool load() {
        gen_framebuffers = proc<GenFramebuffersFn>("glGenFramebuffers");
        bind_framebuffer = proc<BindFramebufferFn>("glBindFramebuffer");
        framebuffer_texture_2d = proc<FramebufferTexture2DFn>("glFramebufferTexture2D");
        check_framebuffer_status = proc<CheckFramebufferStatusFn>("glCheckFramebufferStatus");
        delete_framebuffers = proc<DeleteFramebuffersFn>("glDeleteFramebuffers");
        gen_vertex_arrays = proc<GenVertexArraysFn>("glGenVertexArrays");
        bind_vertex_array = proc<BindVertexArrayFn>("glBindVertexArray");
        delete_vertex_arrays = proc<DeleteVertexArraysFn>("glDeleteVertexArrays");
        create_shader = proc<CreateShaderFn>("glCreateShader");
        shader_source = proc<ShaderSourceFn>("glShaderSource");
        compile_shader = proc<CompileShaderFn>("glCompileShader");
        get_shader_iv = proc<GetShaderivFn>("glGetShaderiv");
        get_shader_log = proc<GetShaderInfoLogFn>("glGetShaderInfoLog");
        delete_shader = proc<DeleteShaderFn>("glDeleteShader");
        create_program = proc<CreateProgramFn>("glCreateProgram");
        attach_shader = proc<AttachShaderFn>("glAttachShader");
        link_program = proc<LinkProgramFn>("glLinkProgram");
        get_program_iv = proc<GetProgramivFn>("glGetProgramiv");
        get_program_log = proc<GetProgramInfoLogFn>("glGetProgramInfoLog");
        delete_program = proc<DeleteProgramFn>("glDeleteProgram");
        use_program = proc<UseProgramFn>("glUseProgram");
        get_uniform = proc<GetUniformLocationFn>("glGetUniformLocation");
        uniform_1i = proc<Uniform1iFn>("glUniform1i");
        uniform_1f = proc<Uniform1fFn>("glUniform1f");
        uniform_2f = proc<Uniform2fFn>("glUniform2f");
        active_texture = proc<ActiveTextureFn>("glActiveTexture");
        draw_arrays = proc<DrawArraysFn>("glDrawArrays");
        return gen_framebuffers && bind_framebuffer && framebuffer_texture_2d && check_framebuffer_status && delete_framebuffers &&
               gen_vertex_arrays && bind_vertex_array && delete_vertex_arrays && create_shader && shader_source && compile_shader &&
               get_shader_iv && get_shader_log && delete_shader && create_program && attach_shader && link_program && get_program_iv &&
               get_program_log && delete_program && use_program && get_uniform && uniform_1i && uniform_1f && uniform_2f && active_texture && draw_arrays;
    }
};

static constexpr unsigned int GL_FRAMEBUFFER_ = 0x8D40, GL_COLOR_ATTACHMENT0_ = 0x8CE0, GL_RGBA8_ = 0x8058;
static constexpr unsigned int GL_COMPILE_STATUS_ = 0x8B81, GL_LINK_STATUS_ = 0x8B82, GL_INFO_LOG_LENGTH_ = 0x8B84;
static constexpr unsigned int GL_FRAMEBUFFER_COMPLETE_ = 0x8CD5, GL_VERTEX_SHADER_ = 0x8B31, GL_FRAGMENT_SHADER_ = 0x8B30;

struct UiPostProcess {
    GLApi gl;
    GLuint fbo = 0, texture = 0, vao = 0, program = 0;
    GLint tex_loc = -1, size_loc = -1, time_loc = -1, crt_loc = -1;
    int width = 0, height = 0;
    bool ready = false;

    GLuint compile(GLenum type, const char *source) {
        const GLuint shader = gl.create_shader(type);
        gl.shader_source(shader, 1, &source, nullptr);
        gl.compile_shader(shader);
        GLint ok = 0;
        gl.get_shader_iv(shader, GL_COMPILE_STATUS_, &ok);
        if (!ok) { gl.delete_shader(shader); return 0; }
        return shader;
    }

    bool init() {
        if (!gl.load()) return false;
        static const char *vs = R"(#version 330 core
out vec2 uv;
void main() {
    vec2 p = gl_VertexID == 0 ? vec2(-1.0, -1.0) : (gl_VertexID == 1 ? vec2(3.0, -1.0) : vec2(-1.0, 3.0));
    uv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
})";
        static const char *fs = R"(#version 330 core
in vec2 uv;
out vec4 out_color;
uniform sampler2D screen_tex;
uniform vec2 resolution;
uniform float clock_sec;
uniform float crt;
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
void main() {
    float slot = floor(clock_sec / 5.0);
    float glitch = crt * step(mod(clock_sec, 5.0), 0.12) * step(0.35, hash(vec2(slot, 7.0)));
    vec2 q = uv;
    float band_y = hash(vec2(slot, floor(q.y * resolution.y / 6.0)));
    q.x += glitch * step(0.86, band_y) * (hash(vec2(slot, q.y)) - 0.5) * 18.0 / resolution.x;
    float aberration = (0.35 + glitch * 2.5) / resolution.x;
    vec3 col;
    col.r = texture(screen_tex, q + vec2(aberration, 0.0)).r;
    col.g = texture(screen_tex, q).g;
    col.b = texture(screen_tex, q - vec2(aberration, 0.0)).b;
    vec2 e = smoothstep(vec2(0.0), vec2(0.12, 0.14), uv) * smoothstep(vec2(0.0), vec2(0.12, 0.14), 1.0 - uv);
    float vignette = mix(0.55, 1.0, e.x * e.y);
    float grain = (hash(gl_FragCoord.xy + fract(clock_sec * 7.31) * 913.0) - 0.5) * 0.045;
    float lines = 1.0 - crt * 0.09 * step(2.0, mod(gl_FragCoord.y, 3.0));
    float roll = fract(1.0 - clock_sec * 0.07);
    float band = crt * 0.03 * smoothstep(0.12, 0.0, abs(uv.y - roll));
    float flicker = 1.0 - crt * 0.03 * hash(vec2(floor(clock_sec * 24.0), 3.0));
    out_color = vec4((col * lines * flicker + band) * vignette + grain, 1.0);
})";
        const GLuint v = compile(GL_VERTEX_SHADER_, vs), f = compile(GL_FRAGMENT_SHADER_, fs);
        if (!v || !f) { if (v) gl.delete_shader(v); if (f) gl.delete_shader(f); return false; }
        program = gl.create_program();
        gl.attach_shader(program, v); gl.attach_shader(program, f); gl.link_program(program);
        gl.delete_shader(v); gl.delete_shader(f);
        GLint linked = 0;
        gl.get_program_iv(program, GL_LINK_STATUS_, &linked);
        if (!linked) { gl.delete_program(program); program = 0; return false; }
        tex_loc = gl.get_uniform(program, "screen_tex");
        size_loc = gl.get_uniform(program, "resolution");
        time_loc = gl.get_uniform(program, "clock_sec");
        crt_loc = gl.get_uniform(program, "crt");
        gl.gen_vertex_arrays(1, &vao);
        ready = vao != 0;
        return ready;
    }

    bool resize(int w, int h) {
        if (!ready || w <= 0 || h <= 0) return false;
        if (w == width && h == height && fbo) return true;
        if (fbo) gl.delete_framebuffers(1, &fbo);
        if (texture) glDeleteTextures(1, &texture);
        fbo = texture = 0;
        width = w; height = h;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8_, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        gl.gen_framebuffers(1, &fbo);
        gl.bind_framebuffer(GL_FRAMEBUFFER_, fbo);
        gl.framebuffer_texture_2d(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_TEXTURE_2D, texture, 0);
        const bool ok = gl.check_framebuffer_status(GL_FRAMEBUFFER_) == GL_FRAMEBUFFER_COMPLETE_;
        gl.bind_framebuffer(GL_FRAMEBUFFER_, 0);
        if (!ok) {
            gl.delete_framebuffers(1, &fbo); glDeleteTextures(1, &texture); fbo = texture = 0;
        }
        return ok;
    }

    bool begin(int w, int h) {
        if (!resize(w, h)) return false;
        gl.bind_framebuffer(GL_FRAMEBUFFER_, fbo);
        glViewport(0, 0, w, h);
        return true;
    }

    void composite(int w, int h, double time, bool crt) {
        gl.bind_framebuffer(GL_FRAMEBUFFER_, 0);
        glViewport(0, 0, w, h);
        glDisable(GL_BLEND);
        gl.use_program(program);
        gl.active_texture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        gl.uniform_1i(tex_loc, 0);
        gl.uniform_2f(size_loc, (float)w, (float)h);
        gl.uniform_1f(time_loc, (float)time);
        gl.uniform_1f(crt_loc, crt ? 1.f : 0.f);
        gl.bind_vertex_array(vao);
        gl.draw_arrays(GL_TRIANGLES, 0, 3);
        gl.bind_vertex_array(0);
        gl.use_program(0);
        glEnable(GL_BLEND);
    }

    void bind_default() { if (gl.bind_framebuffer) gl.bind_framebuffer(GL_FRAMEBUFFER_, 0); }
    void destroy() {
        bind_default();
        if (fbo && gl.delete_framebuffers) gl.delete_framebuffers(1, &fbo);
        if (texture) glDeleteTextures(1, &texture);
        if (vao && gl.delete_vertex_arrays) gl.delete_vertex_arrays(1, &vao);
        if (program && gl.delete_program) gl.delete_program(program);
        fbo = texture = vao = program = 0;
        ready = false;
    }
};

static bool parse_args(int argc, char **argv, Config &cfg) {
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--sim") cfg.sim = true;
        else if (a == "--swap") cfg.swap = true;
        else if (a == "--rx" && i + 1 < argc) cfg.rx_uri = argv[++i];
        else if (a == "--tx" && i + 1 < argc) cfg.tx_uri = argv[++i];
        else {
            printf("Использование: %s [--sim] [--swap] [--rx usb:X.Y.Z] [--tx usb:X.Y.Z]\n", argv[0]);
            return false;
        }
    }
    return true;
}

static bool is_software_renderer(const std::string &renderer) {
    std::string lower = renderer;
    for (char &ch : lower) ch = (char)std::tolower((unsigned char)ch);
    return lower.find("llvmpipe") != std::string::npos
        || lower.find("softpipe") != std::string::npos
        || lower.find("swrast") != std::string::npos;
}

static void init_imgui(SDL_Window *win, SDL_GLContext gl) {
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    static ImVector<ImWchar> gr;
    ImFontGlyphRangesBuilder gb;
    gb.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    gb.AddRanges(io.Fonts->GetGlyphRangesGreek());
    gb.AddText("—·×°");
    gb.BuildRanges(&gr);

    const std::string font = find_font();
    if (font.empty() || !io.Fonts->AddFontFromFileTTF(font.c_str(), 22.f, nullptr, gr.Data)) {
        io.Fonts->AddFontDefault();
    }
    apply_style();
    ImGui_ImplSDL2_InitForOpenGL(win, gl);
    ImGui_ImplOpenGL3_Init("#version 330");
}

static void update_dsp_frame(Ui &u, Shared &S) {
    if (!u.paused) tape_pull(S, u);

    const double period = 1.0 / std::max(0.5, (double)u.upd_hz);
    const bool live_tick = !u.paused && (g_time >= u.next_proc);
    if (live_tick || u.res_serial == 0) {
        u.next_proc = (u.next_proc + period > g_time - period) ? (u.next_proc + period) : (g_time + period);
        u.snap_start = snapshot(S, u.x);
        const auto t_start = std::chrono::steady_clock::now();
        process(u.x, u.prm, u.res);
        u.proc_ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t_start).count();
        u.res_serial++;
        if (u.res.signal) {
            for (double ed : u.res.edges) {
                const uint64_t ab = u.snap_start + (uint64_t)ed;
                if (ab > u.last_edge) {
                    u.last_edge = ab;
                    u.marks_ms.push_back((double)ab / (FS / 1000.0));
                }
            }
            Trail tr;
            tr.x = u.res.px;
            tr.y = u.res.py;
            u.trail.push_back(std::move(tr));
            while (u.trail.size() > (g_lite ? 2u : 4u)) u.trail.pop_front();
        }
        update_naive(u);
    }

    constexpr double wf_period = 1.0 / 24.0;
    if (!u.paused && g_time >= u.next_row) {
        u.next_row = (u.next_row + wf_period > g_time - wf_period) ? (u.next_row + wf_period) : (g_time + wf_period);
        const uint64_t min_need = (uint64_t)(4 * TTI);
        if (u.tape_seen >= min_need && u.tape_seen != u.wf_seen) {
            const uint64_t end_pos = (u.wf_mode == 0)
                ? (u.tape_seen / (uint64_t)(2 * TTI)) * (uint64_t)(2 * TTI)
                : u.tape_seen;
            if (end_pos != u.wf_seen && end_pos >= (uint64_t)(2 * TTI)) {
                u.wf_seen = end_pos;
                u.wf_x.resize(2 * TTI);
                const uint64_t start = end_pos - (uint64_t)(2 * TTI);
                for (int i = 0; i < 2 * TTI; ++i) {
                    const size_t w = (size_t)((start + (uint64_t)i) % TAPE_MAX);
                    u.wf_x[i] = cplx(u.tape[2 * w], u.tape[2 * w + 1]);
                }
                Result empty_r;
                wf_push(u.wf, u.wf_x, u.wf_mode, empty_r);
            }
        } else if (u.wf_seen == 0 && u.x.size() >= (size_t)(2 * TTI)) {
            wf_push(u.wf, u.x, u.wf_mode, u.res);
            u.wf_seen = 1;
        }
    }
}

static void handle_hotkeys(Ui &u, const ImGuiIO &io) {
    if (io.WantTextInput) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        u.paused = !u.paused;
        ev("пауза %s", u.paused ? "ON" : "OFF");
    }
    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) u.drawer = !u.drawer;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) u.drawer = false;
    for (int k = 0; k < kNumScenes; k++) {
        if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_0 + k), false)) u.scene = k;
    }
}

static void render_frame(Ui &u, Shared &S, const Config &cfg) {
    ImGuiIO &io = ImGui::GetIO();
    if (g_time >= u.next_fps) {
        u.fps_hist[u.fps_pos] = io.Framerate;
        u.fps_pos = (u.fps_pos + 1) % 120;
        u.next_fps = (u.next_fps + 0.10 > g_time - 0.10) ? (u.next_fps + 0.10) : (g_time + 0.10);
    }

    std::string rxu, txu, err, note;
    std::vector<std::string> blog;
    uint64_t total = 0;
    {
        std::lock_guard<std::mutex> lk(S.m);
        rxu = S.rx_uri;
        txu = S.tx_uri;
        blog = S.log;
        total = S.total;
        err = S.err;
        note = S.note;
    }

    const ImGuiViewport *vp = ImGui::GetMainViewport();
    const float W = vp->WorkSize.x, H = vp->WorkSize.y, fs = ImGui::GetFontSize();
    const float mg = fs * 0.75f, top_h = fs * 2.15f, bot_h = fs * 3.35f;

    backdrop(ImVec2(W, H));
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar(2);

    top_bar(u, S, cfg.sim, W, mg * 0.8f, top_h, mg);

    const float a = ease_out(u.scene_t);
    const float slide = (1.f - a) * fs * 0.45f;
    const ImVec2 c0(mg, mg * 0.8f + top_h + mg * 0.65f);
    const ImVec2 c1(W - mg, H - bot_h - mg * 1.45f);
    if (u.scene != 0) {
        navi_panel(ImGui::GetWindowDrawList(), c0, c1, false, kAccent);
    }

    const float cp = u.scene == 0 ? 0.f : fs * 0.9f;
    const float cw = std::max(80.f, c1.x - c0.x - 2 * cp);
    const float ch = std::max(80.f, c1.y - c0.y - 2 * cp - slide);
    ImGui::SetCursorScreenPos(ImVec2(c0.x + cp, c0.y + cp + slide));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_lite ? 1.f : (0.70f + 0.30f * a));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(fs * 0.36f, fs * 0.32f));
    ImGui::BeginChild("##scene", ImVec2(cw, ch), ImGuiChildFlags_None, kNoScroll);

    if (S.state.load() == 3) {
        const float ba = anim(ImGui::GetID("err"), 1.f, 8.f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, C32(kBad, 0.14f * ba));
        ImGui::BeginChild("##err", ImVec2(0, fs * 4.4f), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
        ImGui::TextColored(kBad, "[FAULT] Нет связи с Pluto");
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(err.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    const ImVec2 av = ImGui::GetContentRegionAvail();
    switch (u.scene) {
        case 0: scene_overview(u, av); break;
        case 1: scene_time(u, av); break;
        case 2: scene_symbols(u, av); break;
        case 3: scene_sync(u, av); break;
        case 4: scene_marker(u, av); break;
        default: scene_waterfall(u, av); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    bottom_bar(u, S, W, H - bot_h - mg * 0.8f, bot_h, mg);
    ImGui::End();

    if (u.drawer_t > 0.003f) drawer_ui(u, S, rxu, txu, note, total, blog, W, H);
    layer_plate(u, ImVec2(W, H));
    ImGui::Render();
}

static SDL_HitTestResult hit_test(SDL_Window *win, const SDL_Point *pt, void *data) {
    const Ui *u = (const Ui *)data;
    int w = 0, h = 0;
    SDL_GetWindowSize(win, &w, &h);
    const int b = 6;
    const bool L = pt->x < b, R = pt->x >= w - b, T = pt->y < b, B = pt->y >= h - b;
    if (T && L) return SDL_HITTEST_RESIZE_TOPLEFT;
    if (T && R) return SDL_HITTEST_RESIZE_TOPRIGHT;
    if (B && L) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
    if (B && R) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
    if (T) return SDL_HITTEST_RESIZE_TOP;
    if (B) return SDL_HITTEST_RESIZE_BOTTOM;
    if (L) return SDL_HITTEST_RESIZE_LEFT;
    if (R) return SDL_HITTEST_RESIZE_RIGHT;
    if (u && pt->y < (int)u->drag_h && !ImGui::IsAnyItemHovered()) return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

int run_app(int argc, char **argv) {
    Config cfg;
    if (!parse_args(argc, argv, cfg)) return 1;

    const int frames = getenv("GUI_TEST_FRAMES") ? atoi(getenv("GUI_TEST_FRAMES")) : 0;
    const bool cycle_scenes = getenv("GUI_TEST_CYCLE") != nullptr;
    init_tx();

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Rect ub{0, 0, 1600, 950};
    if (SDL_GetDisplayBounds(0, &ub) != 0) ub = SDL_Rect{0, 0, 1600, 950};
    const int win_w = getenv("GUI_TEST_W") ? atoi(getenv("GUI_TEST_W")) : (ub.w >= 2400 ? ub.w : 1600);
    const int win_h = getenv("GUI_TEST_H") ? atoi(getenv("GUI_TEST_H")) : (ub.w >= 2400 ? ub.h : 950);
    SDL_Window *win = SDL_CreateWindow("ADALM-Pluto QPSK",
                                       SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, win_w, win_h,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GLContext gl = SDL_GL_CreateContext(win);
    if (!gl) {
        fprintf(stderr, "SDL_GL_CreateContext error: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    init_imgui(win, gl);
    UiPostProcess post;
    post.init();

    Ui u;
    if (const char *gs = getenv("GUI_TEST_SCENE")) {
        u.scene = u.last_scene = std::clamp(atoi(gs), 0, kNumScenes - 1);
    }
    if (getenv("GUI_TEST_DRAWER")) {
        u.drawer = true;
        u.drawer_t = 1.f;
    }
    SDL_SetWindowHitTest(win, hit_test, &u);
    if (ub.w >= 2400) u.ui_scale = u.ui_scale_edit = 1.35f;
    if (const char *sc = getenv("GUI_TEST_SCALE")) {
        u.ui_scale = u.ui_scale_edit = std::clamp((float)atof(sc), 0.75f, 2.50f);
    }
    scale_style(u.ui_scale);
    const char *rn = (const char *)glGetString(GL_RENDERER);
    u.renderer = rn ? rn : "";
    int drawable_w = 0, drawable_h = 0;
    SDL_GL_GetDrawableSize(win, &drawable_w, &drawable_h);
    fprintf(stderr, "OpenGL: %s (%s, %dx%d, VSync %d)\n", u.renderer.c_str(),
            SDL_GetCurrentVideoDriver(), drawable_w, drawable_h, SDL_GL_GetSwapInterval());
    if (is_software_renderer(u.renderer)) g_lite = u.lite_user = true;
    if (getenv("GUI_FORCE_GLASS")) g_lite = u.lite_user = false;
    sync_lite_style();

    Shared S;
    S.gain_req = u.rx_gain;
    S.tx_gain_req = u.tx_gain;
    if (cfg.sim) {
        u.tx_on = true;
        S.tx_req = true;
    }
    std::thread session(session_thread, std::ref(S), cfg);
    ev("запуск: %s, OpenGL: %s", cfg.sim ? "симуляция" : "Pluto", u.renderer.c_str());

    bool run = true;
    const auto frame_sample_start = std::chrono::steady_clock::now();
    Uint32 nframe = 0;
    double prev_sec = 0.0;
    while (run) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT) run = false;
        }
        if (cycle_scenes) {
            u.scene = (int)((nframe / 6) % kNumScenes);
            u.drawer = (nframe >= (Uint32)(kNumScenes * 6));
            u.drawer_t = u.drawer ? 1.f : 0.f;
        }
        if (frames && ++nframe >= (Uint32)frames) run = false;

        const double now_sec = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - frame_sample_start).count();
        g_dt = (float)std::clamp(now_sec - prev_sec, 1e-5, 0.1);
        prev_sec = now_sec;
        g_time = now_sec;

        update_dsp_frame(u, S);

        const int st = S.state.load();
        if (st != u.last_state) {
            ev("состояние pluto_link: %d", st);
            u.last_state = st;
        }
        handle_hotkeys(u, ImGui::GetIO());

        approach(u.drawer_t, u.drawer ? 1.f : 0.f, 12.f);
        if (u.scene != u.last_scene) {
            u.last_scene = u.scene;
            u.scene_t = 0.f;
            u.scene_t0 = g_time;
        }
        u.scene_t = std::min(1.f, u.scene_t + g_dt / 0.22f);
#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 19200
        ImGui::GetStyle().FontScaleMain = u.ui_scale;
#else
        ImGui::GetIO().FontGlobalScale = u.ui_scale;
#endif

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        render_frame(u, S, cfg);
        if (u.win_cmd == 1) SDL_MinimizeWindow(win);
        else if (u.win_cmd == 2) {
            if (SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(win);
            else SDL_MaximizeWindow(win);
        } else if (u.win_cmd == 3) {
            run = false;
        }
        u.win_cmd = 0;

        int dw = 0, dh = 0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        dw = dw > 0 ? dw : (int)ImGui::GetIO().DisplaySize.x;
        dh = dh > 0 ? dh : (int)ImGui::GetIO().DisplaySize.y;
        const bool postprocess = !g_lite && post.begin(dw, dh);
        if (!postprocess) post.bind_default();
        glViewport(0, 0, dw, dh);
        glClearColor(kBgCanvas.x, kBgCanvas.y, kBgCanvas.z, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (postprocess) post.composite(dw, dh, g_time, u.scanlines);
        SDL_GL_SwapWindow(win);
    }

    if (frames && nframe) {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - frame_sample_start).count();
        fprintf(stderr, "%u кадров, средний FPS %.1f\n", nframe, nframe / seconds);
    }
    S.stop = true;
    session.join();
    post.destroy();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
