#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

#include <GLFW/glfw3.h>

#include "matrix.h"
#include "model.h"
#include "shader.h"
#include "tgaimage.h"

namespace {

constexpr int kDefaultWidth = 800;
constexpr int kDefaultHeight = 800;
constexpr float kMinNorm = 1e-4f;

enum class ShaderKind { Phong, Gray };

struct RenderParams {
    int width = kDefaultWidth;
    int height = kDefaultHeight;
    vec3 eye{-1.f, 0.f, 2.f};
    vec3 center{0.f, 0.f, 0.f};
    vec3 up{0.f, 1.f, 0.f};
    bool auto_focal = true;
    float focal = 2.236068f;
    vec3 light{0.f, 1.f, 1.f};
    ShaderKind shader = ShaderKind::Phong;
    PhongParams phong{};

    float effective_focal() const {
        if (auto_focal) return std::max(0.1f, norm(eye - center));
        return std::max(0.1f, focal);
    }
};

bool can_build_lookat(const vec3 eye, const vec3 center, const vec3 up) {
    const vec3 diff = eye - center;
    const float diff_len = norm(diff);
    if (diff_len < kMinNorm || !std::isfinite(diff_len)) return false;
    const vec3 n = diff / diff_len;
    const float l_len = norm(cross(up, n));
    return l_len >= kMinNorm && std::isfinite(l_len);
}

void triangle(const vec4 clip[3], const matrix4 &vp, TGAImage &framebuffer, std::vector<float> &depth, const IShader &shader) {
    for (int i = 0; i < 3; ++i) {
        if (std::abs(clip[i].w) < 1e-6f || !std::isfinite(clip[i].w)) return;
    }

    vec4 ndc[3]    = { clip[0]/clip[0].w, clip[1]/clip[1].w, clip[2]/clip[2].w };
    vec2 screen[3] = { (vp*ndc[0]).xy(), (vp*ndc[1]).xy(), (vp*ndc[2]).xy() };

    matrix3 ABC = {{ {screen[0].x, screen[0].y, 1.f}, {screen[1].x, screen[1].y, 1.f}, {screen[2].x, screen[2].y, 1.f} }};
    if (!(ABC.det() >= 1.f)) return;

    auto [bbminx, bbmaxx] = std::minmax({screen[0].x, screen[1].x, screen[2].x});
    auto [bbminy, bbmaxy] = std::minmax({screen[0].y, screen[1].y, screen[2].y});
    auto M = ABC.invert_transpose();

    const int w = framebuffer.width();
    const int h = framebuffer.height();
    for (int x = std::max<int>(bbminx, 0); x <= std::min<int>(bbmaxx, w - 1); x++) {
        for (int y = std::max<int>(bbminy, 0); y <= std::min<int>(bbmaxy, h - 1); y++) {
            vec3 bc = M * vec3{float(x), float(y), 1.f};
            if (bc.x < 0 || bc.y < 0 || bc.z < 0) continue;
            float z = bc * vec3{ ndc[0].z, ndc[1].z, ndc[2].z };
            if (z <= depth[x + y * w]) continue;
            auto [discard, color] = shader.fragment(bc);
            if (discard) continue;
            depth[x + y * w] = z;
            framebuffer.set(x, y, color);
        }
    }
}

matrix4 viewport(const int x, const int y, const int w, const int h) {
    return {{ vec4{w/2.f,0,0,x+w/2.f}, vec4{0,h/2.f,0,y+h/2.f}, vec4{0,0,1,0}, vec4{0,0,0,1} }};
}

matrix4 perspective(const float f) {
    return {{ vec4{1,0,0,0}, vec4{0,1,0,0}, vec4{0,0,1,0}, vec4{0,0,-1.f/f,1} }};
}

matrix4 lookat(const vec3 eye, const vec3 center, const vec3 up) {
    vec3 n = normalized(eye - center);
    vec3 l = normalized(cross(up, n));
    vec3 m = normalized(cross(n, l));
    return matrix4{{{l.x,l.y,l.z,0}, {m.x,m.y,m.z,0}, {n.x,n.y,n.z,0}, {0,0,0,1}}} *
           matrix4{{{1,0,0,-center.x}, {0,1,0,-center.y}, {0,0,1,-center.z}, {0,0,0,1}}};
}

void render_scene(const Model &model, const RenderParams &params, TGAImage &framebuffer, std::vector<float> &depth) {
    framebuffer.clear();
    std::fill(depth.begin(), depth.end(), -1.f);

    if (!can_build_lookat(params.eye, params.center, params.up)) return;

    const matrix4 model_view = lookat(params.eye, params.center, params.up);
    const matrix4 proj = perspective(params.effective_focal());
    const matrix4 vp = viewport(params.width/16, params.height/16, params.width*7/8, params.height*7/8);

    auto draw = [&](IShader &shader) {
        for (int i = 0; i < model.nfaces(); i++) {
            const vec4 clip[3] = {shader.vertex(i, 0), shader.vertex(i, 1), shader.vertex(i, 2)};
            triangle(clip, vp, framebuffer, depth, shader);
        }
    };

    if (params.shader == ShaderKind::Phong) {
        PhongShader shader(model, model_view, proj, params.light, params.phong);
        draw(shader);
    } else {
        GrayShader shader(model, proj * model_view);
        draw(shader);
    }
}

struct ParamDesc {
    const char *name;
    float step;
    float min_val;
    float max_val;
    bool has_bounds;
    float (*get)(const RenderParams &);
    void (*set)(RenderParams &, float);
};

constexpr std::array<ParamDesc, 17> kParams = {{
    {"eye.x",     0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.eye.x; },             [](RenderParams &p, float v){ p.eye.x = v; }},
    {"eye.y",     0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.eye.y; },             [](RenderParams &p, float v){ p.eye.y = v; }},
    {"eye.z",     0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.eye.z; },             [](RenderParams &p, float v){ p.eye.z = v; }},
    {"center.x",  0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.center.x; },          [](RenderParams &p, float v){ p.center.x = v; }},
    {"center.y",  0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.center.y; },          [](RenderParams &p, float v){ p.center.y = v; }},
    {"center.z",  0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.center.z; },          [](RenderParams &p, float v){ p.center.z = v; }},
    {"up.x",      0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.up.x; },              [](RenderParams &p, float v){ p.up.x = v; }},
    {"up.y",      0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.up.y; },              [](RenderParams &p, float v){ p.up.y = v; }},
    {"up.z",      0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.up.z; },              [](RenderParams &p, float v){ p.up.z = v; }},
    {"focal",     0.1f,  0.1f, 50.f,  true,  [](const RenderParams &p){ return p.effective_focal(); }, [](RenderParams &p, float v){ p.auto_focal = false; p.focal = v; }},
    {"light.x",   0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.light.x; },           [](RenderParams &p, float v){ p.light.x = v; }},
    {"light.y",   0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.light.y; },           [](RenderParams &p, float v){ p.light.y = v; }},
    {"light.z",   0.1f,  0.f,  0.f,   false, [](const RenderParams &p){ return p.light.z; },           [](RenderParams &p, float v){ p.light.z = v; }},
    {"ambient",   0.05f, 0.f,  1.f,   true,  [](const RenderParams &p){ return p.phong.ambient; },     [](RenderParams &p, float v){ p.phong.ambient = v; }},
    {"diffuse",   0.05f, 0.f,  2.f,   true,  [](const RenderParams &p){ return p.phong.diffuse; },     [](RenderParams &p, float v){ p.phong.diffuse = v; }},
    {"specular",  0.05f, 0.f,  2.f,   true,  [](const RenderParams &p){ return p.phong.specular; },    [](RenderParams &p, float v){ p.phong.specular = v; }},
    {"shininess", 2.f,   1.f,  200.f, true,  [](const RenderParams &p){ return p.phong.shininess; },   [](RenderParams &p, float v){ p.phong.shininess = v; }},
}};

struct AppState {
    RenderParams params{};
    int selected = 0;
    bool dirty = true;
    bool ui_dirty = true;
    std::string status;
    TGAImage *framebuffer = nullptr;
};

void print_ui(const AppState &state, const std::string &model_path) {
    if (isatty(STDOUT_FILENO)) {
        std::printf("\x1b[2J\x1b[H");
    }
    std::printf("tinyrenderer (%dx%d) | model: %s | shader: %s\n",
                state.params.width,
                state.params.height,
                model_path.c_str(),
                state.params.shader == ShaderKind::Phong ? "Phong" : "Gray");
    std::printf("Keys: Up/Down(k/j) select | Left/Right(h/l) adjust (Shift=5x) | Tab shader | s save | r reset | q/Esc quit\n\n");
    for (int i = 0; i < static_cast<int>(kParams.size()); ++i) {
        const auto &desc = kParams[i];
        const char marker = (i == state.selected) ? '>' : ' ';
        const char *tag = (std::string_view(desc.name) == "focal" && state.params.auto_focal) ? " (auto)" : "";
        std::printf(" %c %-10s %7.2f%s\n", marker, desc.name, desc.get(state.params), tag);
    }
    if (!state.status.empty()) {
        std::printf("\n%s\n", state.status.c_str());
    }
    std::fflush(stdout);
}

void adjust_selected(AppState &state, int dir, bool coarse) {
    const auto &desc = kParams[state.selected];
    const RenderParams prev = state.params;
    const float delta = desc.step * float(dir) * (coarse ? 5.f : 1.f);
    float next = desc.get(state.params) + delta;
    if (desc.has_bounds) next = std::clamp(next, desc.min_val, desc.max_val);
    desc.set(state.params, next);

    if (!can_build_lookat(state.params.eye, state.params.center, state.params.up)) {
        state.params = prev;
        state.status = "ignored degenerate camera (eye == center or up parallel to view)";
    } else {
        state.status.clear();
        state.dirty = true;
    }
    state.ui_dirty = true;
}

void key_callback(GLFWwindow *window, int key, int, int action, int mods) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    auto *state = static_cast<AppState *>(glfwGetWindowUserPointer(window));
    if (!state) return;

    const bool coarse = (mods & GLFW_MOD_SHIFT) != 0;
    switch (key) {
        case GLFW_KEY_ESCAPE:
        case GLFW_KEY_Q:
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            break;
        case GLFW_KEY_UP:
        case GLFW_KEY_K:
            state->selected = (state->selected - 1 + static_cast<int>(kParams.size())) % static_cast<int>(kParams.size());
            state->ui_dirty = true;
            break;
        case GLFW_KEY_DOWN:
        case GLFW_KEY_J:
            state->selected = (state->selected + 1) % static_cast<int>(kParams.size());
            state->ui_dirty = true;
            break;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_H:
            adjust_selected(*state, -1, coarse);
            break;
        case GLFW_KEY_RIGHT:
        case GLFW_KEY_L:
            adjust_selected(*state, 1, coarse);
            break;
        case GLFW_KEY_TAB:
            if (action == GLFW_PRESS) {
                state->params.shader = (state->params.shader == ShaderKind::Phong) ? ShaderKind::Gray : ShaderKind::Phong;
                state->status.clear();
                state->dirty = true;
                state->ui_dirty = true;
            }
            break;
        case GLFW_KEY_R:
            if (action == GLFW_PRESS) {
                state->params = RenderParams{};
                state->status = "reset to defaults";
                state->dirty = true;
                state->ui_dirty = true;
            }
            break;
        case GLFW_KEY_S:
            if (action == GLFW_PRESS && state->framebuffer) {
                const bool ok = state->framebuffer->write_tga_file("framebuffer.tga");
                state->status = ok ? "saved framebuffer.tga" : "failed to save framebuffer.tga";
                state->ui_dirty = true;
            }
            break;
        default:
            break;
    }
}

void draw_framebuffer(GLFWwindow *window, const TGAImage &framebuffer) {
    int fb_w = 0, fb_h = 0;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    if (fb_w <= 0 || fb_h <= 0) return;

    glViewport(0, 0, fb_w, fb_h);
    glClear(GL_COLOR_BUFFER_BIT);
    glRasterPos2i(-1, -1);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelZoom(float(fb_w) / float(framebuffer.width()), float(fb_h) / float(framebuffer.height()));
    glDrawPixels(framebuffer.width(), framebuffer.height(), GL_BGR, GL_UNSIGNED_BYTE, framebuffer.raw());
    glfwSwapBuffers(window);
}

} // namespace

int main(int argc, char **argv) {
    const std::string model_path = (argc > 1) ? argv[1] : "obj/diablo_pose.obj";
    Model model(model_path);
    if (model.nfaces() == 0) {
        std::cerr << "no faces loaded from " << model_path << "\n";
        return 1;
    }

    if (!glfwInit()) {
        std::cerr << "failed to initialize GLFW\n";
        return 1;
    }

    AppState state{};
    TGAImage framebuffer(state.params.width, state.params.height, TGAImage::RGB);
    std::vector<float> depth(state.params.width * state.params.height, -1.f);
    state.framebuffer = &framebuffer;

    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    GLFWwindow *window = glfwCreateWindow(state.params.width, state.params.height, "tinyrenderer", nullptr, nullptr);
    if (!window) {
        std::cerr << "failed to create GLFW window\n";
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSetWindowUserPointer(window, &state);
    glfwSetKeyCallback(window, key_callback);
    glfwSwapInterval(1);

    while (!glfwWindowShouldClose(window)) {
        if (state.dirty) {
            render_scene(model, state.params, framebuffer, depth);
            state.dirty = false;
        }
        if (state.ui_dirty) {
            print_ui(state, model_path);
            state.ui_dirty = false;
        }
        draw_framebuffer(window, framebuffer);
        glfwWaitEvents();
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
