// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp's port/view3d.cpp.
#include "view3d.h"

#include "../recomp-common/i18n.h"
#include "../recomp-common/text.h"
#include "shaders.inc"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace port {

namespace {
    constexpr float kFov = 0.61f;                       // (35 degrees, up and down)
    constexpr float kGap = 0.12f;                       // (between two layers, of the picture's longer side: the web page's)
    constexpr float kYawMost = 1.4f, kPitchMost = 1.1f; // (never quite edge on)
    constexpr int kDead = 8000;
    constexpr uint64_t kFlashMs = 450, kSaidMs = 4000;
    constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUShader *MakeShader(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const unsigned char *spirv, size_t spirvSize,
                              const char *msl, Uint32 samplers) {
        SDL_GPUShaderCreateInfo info = {};
        if (SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_MSL) {
            info.format = SDL_GPU_SHADERFORMAT_MSL;
            info.code = reinterpret_cast<const Uint8 *>(msl);
            info.code_size = strlen(msl);
            info.entrypoint = "main0";
        } else {
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            info.code = spirv;
            info.code_size = spirvSize;
            info.entrypoint = "main";
        }
        info.stage = stage;
        info.num_samplers = samplers;
        info.num_uniform_buffers = 1;
        return SDL_CreateGPUShader(device, &info);
    }
} // namespace

View3D::~View3D() {
    Release();
}

void View3D::Open(Scene &&scene) {
    m_open = true;
    m_playAsked = false;
    m_panel = true;
    m_said.clear();
    m_saidAt = 0;
    m_error.clear();
    m_dragging = 0;
    m_photo = false;
    m_stepped = 0;
    m_chosenAt = 0;
    if (!m_playing) { // (playing: from where it is seen now)
        m_hidden.clear();
        m_wantParts = true;
        m_now = Camera();
        m_to = Camera();
        m_to.yaw = 0.42f;    // (eased to: Step)
        m_to.pitch = -0.16f; // (from a little above)
        m_to.zoom = 1.12f;
    }
    SetScene(std::move(scene));
    m_chosen = std::max(0, static_cast<int>(Layers().size()) - 1);
}

void View3D::SetScene(Scene &&scene) {
    m_scene = std::move(scene);
    m_parts = m_wantParts && !m_scene.parts.empty();
    m_hadParts = m_hadParts || !m_scene.parts.empty();
    m_sheetsOld = true;
    m_chosen = std::clamp(m_chosen, 0, std::max(0, static_cast<int>(Layers().size()) - 1));
}

void View3D::SetWords(const uint32_t *pixels, int width, int height) {
    m_wordsWidth = pixels ? width : 0;
    m_wordsHeight = pixels ? height : 0;
    m_words.assign(pixels, pixels + static_cast<size_t>(m_wordsWidth) * m_wordsHeight);
    m_wordsOld = !m_words.empty();
}

void View3D::Close() {
    m_open = false;
    if (!m_playing) {
        Release();
        m_scene = Scene();
    }
}

void View3D::Play() {
    if (!m_open && !m_playing) { // (from the menu's row, no camera chosen: turned a little)
        m_hidden.clear();
        m_wantParts = true;
        m_now = m_to = Camera();
        m_to.yaw = 0.28f;
        m_to.pitch = -0.12f;
        m_to.zoom = 1.08f;
    }
    if (!m_playing) {
        m_hadParts = false;
        m_stepped = 0;
    }
    m_error.clear();
    m_open = false;
    m_playing = true;
}

void View3D::Stop() {
    m_playing = false;
    if (!m_open) {
        Close();
    }
}

void View3D::Place(float yaw, float pitch, float spread, bool parts) {
    m_to = Camera();
    m_to.yaw = yaw;
    m_to.pitch = pitch;
    m_to.spread = spread;
    m_now = m_to;
    m_wantParts = parts;
    m_parts = parts && HasParts();
    m_sheetsOld = true;
}

std::vector<View3D::Listed> View3D::Layers() const {
    std::vector<Listed> all;
    int place = 0;
    for (const auto *list : {m_parts ? &m_scene.parts : &m_scene.layers, &m_scene.overlays}) {
        for (const SceneLayer &layer : *list) {
            if (!layer.empty) {
                all.push_back({&layer, place});
            }
            place++;
        }
    }
    return all;
}

// A layer's name in the list, from its name in a saved scene (scene.cpp)
std::string View3D::Title(const std::string &name) {
    static const struct {
        const char *name, *title;
    } kTitles[] = {{"part-stage-behind", "Stage behind"}, {"part-other", "Shadows and the rest"}, {"part-player1", "Player 1"},
                   {"part-player2", "Player 2"},          {"part-stage-front", "Stage in front"}, {"part-panel", "Panel"},
                   {"backdrop", "Backdrop"},              {"stage-behind", "Stage behind"},       {"stage-front", "Stage in front"},
                   {"fix", "Fix layer"},                  {"overlay-boxes", "Hit boxes"},         {"overlay-hud", "Readout"}};
    for (const auto &one : kTitles) {
        if (name == one.name) {
            return recomp::Tr(one.title);
        }
    }
    for (const auto &one : {std::pair{"plane-", "Scenery"}, std::pair{"objects-", "Objects"}}) {
        if (name.rfind(one.first, 0) == 0) {
            return std::string(recomp::Tr(one.second)) + " " + name.substr(strlen(one.first));
        }
    }
    return name;
}

void View3D::Front() {
    m_to = Camera();
}

void View3D::Choose(int by) {
    const int count = static_cast<int>(Layers().size());
    if (count) {
        m_chosen = (m_chosen + by + count) % count;
        m_chosenAt = SDL_GetTicks();
    }
}

void View3D::Toggle() {
    const auto layers = Layers();
    if (m_chosen < static_cast<int>(layers.size())) {
        const std::string &name = layers[static_cast<size_t>(m_chosen)].layer->name;
        if (!m_hidden.erase(name)) {
            m_hidden.insert(name);
        }
        m_chosenAt = 0;
    }
}

void View3D::Swap() {
    if (HasParts()) {
        m_parts = m_wantParts = !m_parts;
        m_sheetsOld = true;
        m_chosen = std::max(0, static_cast<int>(Layers().size()) - 1);
        m_chosenAt = 0;
    }
}

void View3D::Limit() {
    m_to.yaw = std::clamp(m_to.yaw, -kYawMost, kYawMost);
    m_to.pitch = std::clamp(m_to.pitch, -kPitchMost, kPitchMost);
    m_to.zoom = std::clamp(m_to.zoom, 0.25f, 3.0f);
    m_to.x = std::clamp(m_to.x, -1.5f, 1.5f);
    m_to.y = std::clamp(m_to.y, -1.5f, 1.5f);
    m_to.spread = std::clamp(m_to.spread, 0.0f, 3.0f);
}

bool View3D::Event(const SDL_Event &event, SDL_Window *window) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        switch (event.key.scancode) {
        case SDL_SCANCODE_F11: return false;
        case SDL_SCANCODE_RETURN:
            if (event.key.mod & SDL_KMOD_ALT) {
                return false;
            }
            [[fallthrough]];
        case SDL_SCANCODE_SPACE:
            if (!event.key.repeat) {
                Toggle();
            }
            break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: case SDL_SCANCODE_AC_BACK: Close(); break;
        case SDL_SCANCODE_PAGEUP: Choose(1); break; // (up the list: towards the front)
        case SDL_SCANCODE_PAGEDOWN: Choose(-1); break;
        case SDL_SCANCODE_MINUS: m_to.spread -= 0.1f; break;
        case SDL_SCANCODE_EQUALS: m_to.spread += 0.1f; break;
        case SDL_SCANCODE_TAB: Swap(); break;
        case SDL_SCANCODE_R: case SDL_SCANCODE_HOME: Front(); break;
        case SDL_SCANCODE_P: m_playAsked = m_playAsked || !event.key.repeat; break;
        case SDL_SCANCODE_H: m_panel = !m_panel; break;
        case SDL_SCANCODE_F12: m_photo = m_photo || !event.key.repeat; break;
        default: break;
        }
        Limit();
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (event.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: Toggle(); break;
        case SDL_GAMEPAD_BUTTON_EAST: Close(); break;
        case SDL_GAMEPAD_BUTTON_WEST: Swap(); break;
        case SDL_GAMEPAD_BUTTON_NORTH: Front(); break;
        case SDL_GAMEPAD_BUTTON_START: m_playAsked = true; break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: Choose(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: Choose(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: m_to.spread -= 0.2f; break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: m_to.spread += 0.2f; break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: m_panel = !m_panel; break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: m_photo = true; break;
        default: break;
        }
        Limit();
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: m_dragging = event.button.button == SDL_BUTTON_LEFT ? 1 : 2; return true;
    case SDL_EVENT_MOUSE_BUTTON_UP: m_dragging = 0; return true;
    case SDL_EVENT_MOUSE_MOTION:
        if (m_dragging) {
            int width = 0, height = 0;
            SDL_GetWindowSize(window, &width, &height);
            const float by = 1.0f / static_cast<float>(std::max(height, 1));
            if (m_dragging == 1) {
                m_to.yaw -= event.motion.xrel * by * 2.5f; // (the front follows the mouse)
                m_to.pitch -= event.motion.yrel * by * 2.5f;
            } else {
                m_to.x += event.motion.xrel * by * m_to.zoom;
                m_to.y += event.motion.yrel * by * m_to.zoom;
            }
            Limit();
        }
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        m_to.zoom *= std::pow(0.9f, event.wheel.y);
        Limit();
        return true;
    case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT: case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION: return true;
    default: return false;
    }
}

void View3D::Step(bool controls) {
    const uint64_t now = SDL_GetTicksNS();
    const float seconds = m_stepped ? std::min(0.1f, static_cast<float>(now - m_stepped) * 1e-9f) : 0.0f;
    m_stepped = now;
    float turnX = 0, turnY = 0, moveX = 0, moveY = 0, zoom = 0;
    int count = 0;
    if (const bool *keys = SDL_GetKeyboardState(&count); controls && keys && count > SDL_SCANCODE_UP) {
        auto held = [&](SDL_Scancode more, SDL_Scancode less) { return static_cast<float>(keys[more]) - static_cast<float>(keys[less]); };
        turnX += held(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT);
        turnY += held(SDL_SCANCODE_DOWN, SDL_SCANCODE_UP);
        moveX += held(SDL_SCANCODE_D, SDL_SCANCODE_A);
        moveY += held(SDL_SCANCODE_S, SDL_SCANCODE_W);
        zoom += held(SDL_SCANCODE_Q, SDL_SCANCODE_E);
    }
    int pads = 0;
    if (SDL_JoystickID *ids = controls ? SDL_GetGamepads(&pads) : nullptr) {
        for (int n = 0; n < pads; n++) {
            SDL_Gamepad *pad = SDL_GetGamepadFromID(ids[n]); // (those the port has opened)
            if (!pad) {
                continue;
            }
            auto axis = [&](SDL_GamepadAxis which) {
                const int at = SDL_GetGamepadAxis(pad, which);
                return std::abs(at) < kDead ? 0.0f : static_cast<float>(at - (at > 0 ? kDead : -kDead)) / (32767 - kDead);
            };
            turnX += axis(SDL_GAMEPAD_AXIS_LEFTX);
            turnY += axis(SDL_GAMEPAD_AXIS_LEFTY);
            moveX += axis(SDL_GAMEPAD_AXIS_RIGHTX);
            moveY += axis(SDL_GAMEPAD_AXIS_RIGHTY);
            zoom += axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) - axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        }
        SDL_free(ids);
    }
    m_to.yaw += turnX * seconds * 1.8f;
    m_to.pitch += turnY * seconds * 1.8f;
    m_to.x += moveX * seconds * m_to.zoom;
    m_to.y += moveY * seconds * m_to.zoom;
    m_to.zoom *= std::exp(zoom * seconds * 1.4f);
    Limit();
    // (playing, a menu or a screen between rounds of a game that gives its parts: from the front, to be read)
    const Camera to = m_playing && !m_open && m_hadParts && m_scene.parts.empty() ? Camera() : m_to;
    const float ease = 1.0f - std::exp(-seconds * 12.0f);
    for (float Camera::*part : {&Camera::yaw, &Camera::pitch, &Camera::zoom, &Camera::x, &Camera::y, &Camera::spread}) {
        m_now.*part += (to.*part - m_now.*part) * ease;
    }
    if (!m_playing || m_open) {
        m_depths.clear();
        return;
    }
    // (a layer new here is at its place at once; one that never comes nearer than what is before it, nor goes behind what
    // is after it, whatever is on its way: the front view is the game's picture all the while)
    const float boards = static_cast<float>((m_parts ? m_scene.parts : m_scene.layers).size());
    m_boards = m_depths.empty() ? boards : m_boards + (boards - m_boards) * ease;
    std::map<std::string, float> depths;
    float before = 1e9f;
    for (const Listed &one : Layers()) {
        const float place = static_cast<float>(one.place), aim = (boards - 1 - place) * (place < boards ? 1.0f : 0.5f);
        const auto was = m_depths.find(one.layer->name);
        const float depth = std::min(before, was == m_depths.end() ? aim : was->second + (aim - was->second) * ease);
        depths[one.layer->name] = before = depth;
    }
    m_depths = std::move(depths);
}

SDL_GPUTexture *View3D::Target(int width, int height) const {
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = kFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<Uint32>(width);
    info.height = static_cast<Uint32>(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    return SDL_CreateGPUTexture(m_device, &info);
}

// What it draws with, made on `device` (its own when none), once
bool View3D::Ready(SDL_GPUDevice *device) {
    if (!device) {
        if (!m_own) {
            m_own = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
        }
        device = m_own;
    }
    if (!device) {
        m_error = SDL_GetError();
        return false;
    }
    if (device == m_device && m_pipeline && m_sampler) {
        return true;
    }
    m_device = device;
    SDL_GPUShader *vertex = MakeShader(m_device, SDL_GPU_SHADERSTAGE_VERTEX, k_view3d_vert_spirv, sizeof(k_view3d_vert_spirv), k_view3d_vert_msl, 0);
    SDL_GPUShader *fragment = MakeShader(m_device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_view3d_frag_spirv, sizeof(k_view3d_frag_spirv), k_view3d_frag_msl, 1);
    if (vertex && fragment) {
        SDL_GPUColorTargetDescription colour = {};
        colour.format = kFormat;
        colour.blend_state.enable_blend = true; // (premultiplied)
        colour.blend_state.src_color_blendfactor = colour.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        colour.blend_state.dst_color_blendfactor = colour.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        colour.blend_state.color_blend_op = colour.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo info = {};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.target_info.num_color_targets = 1;
        info.target_info.color_target_descriptions = &colour;
        m_pipeline = SDL_CreateGPUGraphicsPipeline(m_device, &info);
    }
    for (SDL_GPUShader *shader : {vertex, fragment}) {
        if (shader) {
            SDL_ReleaseGPUShader(m_device, shader);
        }
    }
    SDL_GPUSamplerCreateInfo sampler = {};
    sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler.address_mode_u = sampler.address_mode_v = sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    m_sampler = SDL_CreateGPUSampler(m_device, &sampler);
    m_sheetsOld = true;
    if (!m_pipeline || !m_sampler) {
        m_error = SDL_GetError();
        return false;
    }
    return true;
}

void View3D::Release() {
    if (m_device) {
        for (Sheet &sheet : m_sheets) {
            Drop(sheet);
        }
        Drop(m_backdrop);
        Drop(m_panelSheet);
        Drop(m_wordsSheet);
        SDL_ReleaseGPUTexture(m_device, m_target);
        SDL_ReleaseGPUSampler(m_device, m_sampler);
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    }
    if (m_own) {
        SDL_DestroyGPUDevice(m_own);
    }
    m_sheets.clear();
    m_backdrop = m_panelSheet = m_wordsSheet = Sheet();
    m_target = nullptr;
    m_targetWidth = m_targetHeight = 0;
    m_sampler = nullptr;
    m_pipeline = nullptr;
    m_device = m_own = nullptr;
    m_sheetsOld = true;
    m_wordsOld = !m_words.empty();
}

void View3D::Drop(Sheet &sheet) {
    SDL_ReleaseGPUTexture(m_device, sheet.texture);
    SDL_ReleaseGPUTransferBuffer(m_device, sheet.transfer);
    sheet = Sheet();
}

bool View3D::Upload(SDL_GPUCopyPass *copy, Sheet &sheet, const uint32_t *pixels, int width, int height, bool opaque) {
    if (!sheet.texture || sheet.width != width || sheet.height != height) {
        Drop(sheet);
        SDL_GPUTextureCreateInfo info = {};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = kFormat;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = static_cast<Uint32>(width);
        info.height = static_cast<Uint32>(height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTransferBufferCreateInfo size = {};
        size.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        size.size = static_cast<Uint32>(width) * static_cast<Uint32>(height) * 4;
        sheet = {SDL_CreateGPUTexture(m_device, &info), width, height, SDL_CreateGPUTransferBuffer(m_device, &size)};
    }
    SDL_GPUTransferBuffer *transfer = sheet.texture ? sheet.transfer : nullptr;
    uint32_t *to = transfer ? static_cast<uint32_t *>(SDL_MapGPUTransferBuffer(m_device, transfer, true)) : nullptr;
    if (!to) {
        m_error = SDL_GetError();
        Drop(sheet);
        return false;
    }
    for (size_t n = 0; n < static_cast<size_t>(width) * height; n++) {
        const uint32_t p = pixels[n], a = opaque ? 255 : p >> 24;
        to[n] = a == 255 ? p | 0xFF000000u
                         : (a << 24) | ((((p >> 16) & 0xFF) * a / 255) << 16) | ((((p >> 8) & 0xFF) * a / 255) << 8) | ((p & 0xFF) * a / 255);
    }
    SDL_UnmapGPUTransferBuffer(m_device, transfer);
    SDL_GPUTextureTransferInfo from = {};
    from.transfer_buffer = transfer;
    from.pixels_per_row = static_cast<Uint32>(width);
    from.rows_per_layer = static_cast<Uint32>(height);
    SDL_GPUTextureRegion region = {};
    region.texture = sheet.texture;
    region.w = static_cast<Uint32>(width);
    region.h = static_cast<Uint32>(height);
    region.d = 1;
    SDL_UploadToGPUTexture(copy, &from, &region, true);
    return true;
}

void View3D::Quad(SDL_GPUCommandBuffer *commands, SDL_GPURenderPass *pass, const Sheet &sheet, const Vec4 *corners, float bright) {
    if (!sheet.texture) {
        return;
    }
    const float look[8] = {bright, bright, bright, 1, static_cast<float>(sheet.width), static_cast<float>(sheet.height), 0, 0};
    SDL_PushGPUVertexUniformData(commands, 0, corners, 4 * sizeof(Vec4));
    SDL_PushGPUFragmentUniformData(commands, 0, look, sizeof(look));
    SDL_GPUTextureSamplerBinding binding = {};
    binding.texture = sheet.texture;
    binding.sampler = m_sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

// The list of layers, front to back, and the controls
void View3D::DrawPanel(int height, std::vector<uint32_t> &pixels, int &w, int &h) const {
    namespace text = recomp::text;
    const float dot = static_cast<float>(std::max(1, height / 480));
    const float line = (text::kLineHeight + 1) * dot, edge = 6 * dot;
    struct Row {
        std::string words;
        text::Color colour;
    };
    const text::Color head{255, 210, 90, 255}, word{235, 235, 235, 255}, dim{150, 150, 160, 255}, off{105, 105, 115, 255};
    std::vector<Row> rows{{recomp::Tr("VIEW IN 3D"), head}};
    if (HasParts()) {
        rows.push_back({recomp::Tr(m_parts ? "What is in the picture" : "The board's layers"), dim});
    }
    const auto layers = Layers();
    for (size_t n = layers.size(); n-- > 0;) {
        const bool hidden = m_hidden.count(layers[n].layer->name) != 0;
        rows.push_back({std::string(static_cast<int>(n) == m_chosen ? "> " : "  ") + Title(layers[n].layer->name) +
                            (hidden ? std::string("  (") + recomp::Tr("hidden") + ")" : ""),
                        hidden ? off : static_cast<int>(n) == m_chosen ? head : word});
    }
    if (m_saidAt && SDL_GetTicks() - m_saidAt < kSaidMs) {
        rows.push_back({m_said, head});
    }
    rows.push_back({"", dim});
    for (const char *one : {"Left stick / arrows / drag: turn", "Right stick / WASD / right drag: move", "Triggers / Q E / wheel: zoom",
                            "Up Down / PgUp PgDn: choose a layer", "A / Space: hide or show it", "Left Right / - =: spread"}) {
        rows.push_back({recomp::Tr(one), dim});
    }
    if (HasParts()) {
        rows.push_back({recomp::Tr("X / Tab: other layers"), dim});
    }
    for (const char *one : {"Start / P: play in 3D", "Y / R: from the front", "RB / F12: photo", "LB / H: hide this list", "B / Esc: back"}) {
        rows.push_back({recomp::Tr(one), dim});
    }
    float wide = 0;
    for (const Row &row : rows) {
        wide = std::max(wide, text::TextWidth(row.words.c_str(), dot));
    }
    w = static_cast<int>(wide + 2 * edge);
    h = static_cast<int>(static_cast<float>(rows.size()) * line + 2 * edge);
    pixels.assign(static_cast<size_t>(w) * h, 0xFF1C1816u);
    const text::Canvas canvas{pixels.data(), w, h};
    for (size_t n = 0; n < rows.size(); n++) {
        canvas.Text(edge, edge + static_cast<float>(n) * line, dot, static_cast<float>(w), rows[n].colour, rows[n].words.c_str());
    }
}

bool View3D::Paint(SDL_GPUCommandBuffer *commands, SDL_GPUTexture *target, int width, int height, const SDL_FRect &where, bool panel) {
    const auto layers = Layers();
    std::vector<uint32_t> list;
    int listWidth = 0, listHeight = 0;
    const bool said = m_saidAt && SDL_GetTicks() - m_saidAt < kSaidMs;
    panel = panel && m_open; // (playing: the game's own picture alone)
    if (panel && m_panel) {
        DrawPanel(height, list, listWidth, listHeight);
    } else if (panel && said) {
        // (the list put away: only what was said)
        const float dot = static_cast<float>(std::max(1, height / 480));
        listWidth = static_cast<int>(recomp::text::TextWidth(m_said.c_str(), dot) + 12 * dot);
        listHeight = static_cast<int>(20 * dot);
        list.assign(static_cast<size_t>(listWidth) * listHeight, 0xFF1C1816u);
        recomp::text::Canvas{list.data(), listWidth, listHeight}.Text(6 * dot, 6 * dot, dot, static_cast<float>(listWidth), {255, 210, 90, 255}, m_said.c_str());
    }
    const bool words = m_playing && !m_open && !m_words.empty();
    if (m_sheetsOld || !list.empty() || (words && m_wordsOld)) {
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
        bool sent = true;
        if (m_sheetsOld) {
            for (size_t n = layers.size(); n < m_sheets.size(); n++) {
                Drop(m_sheets[n]);
            }
            m_sheets.resize(layers.size());
            for (size_t n = 0; n < layers.size() && sent; n++) {
                sent = Upload(copy, m_sheets[n], layers[n].layer->pixels.data(),
                              layers[n].layer->width ? layers[n].layer->width : m_scene.width,
                              layers[n].layer->height ? layers[n].layer->height : m_scene.height, false);
            }
            sent = sent && Upload(copy, m_backdrop, &m_scene.backdrop, 1, 1, true);
            m_sheetsOld = !sent;
        }
        if (sent && !list.empty()) {
            sent = Upload(copy, m_panelSheet, list.data(), listWidth, listHeight, true);
        }
        if (sent && words && m_wordsOld) {
            sent = Upload(copy, m_wordsSheet, m_words.data(), m_wordsWidth, m_wordsHeight, false);
            m_wordsOld = !sent;
        }
        SDL_EndGPUCopyPass(copy);
        if (!sent) {
            return false;
        }
    }

    // The camera: `far` from the front plane, where the picture is the size the window shows it; it turns about the
    // middle of the layers. A corner of the picture (parts of it, 0-1) on the plane `depth` back, as the camera sees it.
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    const float far = h / 2 / std::tan(kFov / 2);
    const float gap = kGap * std::max(where.w, where.h) * m_now.spread;
    const int boards = static_cast<int>((m_parts ? m_scene.parts : m_scene.layers).size());
    const bool eased = m_playing && !m_open && !m_depths.empty();
    auto depthOf = [&](size_t n) { // (the overlays go half a gap apart, in front of the rest)
        const int place = layers[n].place;
        if (const auto at = eased ? m_depths.find(layers[n].layer->name) : m_depths.end(); at != m_depths.end()) {
            return at->second * gap;
        }
        return static_cast<float>(boards - 1 - place) * gap * (place < boards ? 1.0f : 0.5f);
    };
    const float many = eased ? m_boards : static_cast<float>(boards);
    float back = many * gap; // (the backdrop's)
    for (size_t n = 0; n < layers.size(); n++) {
        back = std::max(back, depthOf(n));
    }
    const float middle = std::max(many - 1, 0.0f) * gap / 2;
    const float cosYaw = std::cos(m_now.yaw), sinYaw = std::sin(m_now.yaw), cosPitch = std::cos(m_now.pitch), sinPitch = std::sin(m_now.pitch);
    const float distance = (far + middle) * m_now.zoom;
    auto corners = [&](float depth, Vec4 *out) {
        const float grow = (far + depth) / far;
        for (int n = 0; n < 4; n++) {
            const float across = static_cast<float>(n & 1), down = static_cast<float>(n >> 1);
            const float x = (where.x + across * where.w - w / 2) * grow, y = (where.y + down * where.h - h / 2) * grow, z = depth - middle;
            const float x1 = x * cosYaw + z * sinYaw, z1 = z * cosYaw - x * sinYaw;
            const float y1 = y * cosPitch + z1 * sinPitch, z2 = z1 * cosPitch - y * sinPitch;
            const float away = z2 + distance;
            out[n] = {(x1 + m_now.x * h) * 2 * far / w, -(y1 + m_now.y * h) * 2 * far / h, away * 0.5f, away};
        }
    };
    // (the planes are parallel: the furthest from the camera's own place along their depth first, whichever side it is on)
    const float eye = middle - distance * cosYaw * cosPitch - m_now.x * h * sinYaw - m_now.y * h * sinPitch * cosYaw;
    struct Plane {
        float depth;
        int layer; // (-1: the backdrop)
    };
    std::vector<size_t> flat; // (playing: the panel, or the fix layer's writing, flat on the screen, to be read)
    std::vector<Plane> planes{{back, -1}};
    for (size_t n = 0; n < layers.size(); n++) {
        if (m_hidden.count(layers[n].layer->name)) {
            continue;
        }
        if (m_playing && !m_open && (layers[n].layer->name == "part-panel" || layers[n].layer->name == "fix")) {
            flat.push_back(n);
        } else {
            planes.push_back({depthOf(n), static_cast<int>(n)});
        }
    }
    std::stable_sort(planes.begin(), planes.end(), [eye](const Plane &a, const Plane &b) { return std::abs(a.depth - eye) > std::abs(b.depth - eye); });

    SDL_GPUColorTargetInfo info = {};
    info.texture = target;
    info.clear_color = {0.06f, 0.06f, 0.08f, 1.0f};
    info.load_op = SDL_GPU_LOADOP_CLEAR;
    info.store_op = SDL_GPU_STOREOP_STORE;
    info.cycle = true;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, &info, 1, nullptr);
    if (!pass) {
        m_error = SDL_GetError();
        return false;
    }
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    // (a layer just chosen: the others dimmed for a moment, to see which it is)
    const bool flash = panel && m_chosenAt && SDL_GetTicks() - m_chosenAt < kFlashMs;
    for (const Plane &plane : planes) {
        Vec4 at[4];
        corners(plane.depth, at);
        Quad(commands, pass, plane.layer < 0 ? m_backdrop : m_sheets[static_cast<size_t>(plane.layer)], at,
             flash && plane.layer != m_chosen ? 0.35f : 1.0f);
    }
    Vec4 screen[4];
    for (int c = 0; c < 4; c++) {
        screen[c] = {(where.x + static_cast<float>(c & 1) * where.w) * 2 / w - 1, 1 - (where.y + static_cast<float>(c >> 1) * where.h) * 2 / h, 0.5f, 1};
    }
    for (const size_t n : flat) {
        Quad(commands, pass, m_sheets[n], screen, 1);
    }
    if (words) {
        Quad(commands, pass, m_wordsSheet, screen, 1);
    }
    if (!list.empty()) {
        const float margin = 8.0f * static_cast<float>(std::max(1, height / 480));
        const float left = margin * 2 / w - 1, top = 1 - margin * 2 / h;
        const float right = left + static_cast<float>(listWidth) * 2 / w, bottom = top - static_cast<float>(listHeight) * 2 / h;
        const Vec4 at[4] = {{left, top, 0.5f, 1}, {right, top, 0.5f, 1}, {left, bottom, 0.5f, 1}, {right, bottom, 0.5f, 1}};
        Quad(commands, pass, m_panelSheet, at, 1);
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

SDL_GPUTexture *View3D::Draw(SDL_GPUCommandBuffer *commands, SDL_GPUDevice *device, int width, int height, const SDL_FRect &where) {
    if (!Ready(device)) {
        return nullptr;
    }
    if (!m_target || width != m_targetWidth || height != m_targetHeight) {
        SDL_ReleaseGPUTexture(m_device, m_target);
        m_target = Target(width, height);
        m_targetWidth = width;
        m_targetHeight = height;
    }
    if (!m_target) {
        m_error = SDL_GetError();
        return nullptr;
    }
    return Paint(commands, m_target, width, height, where, true) ? m_target : nullptr;
}

bool View3D::Picture(SDL_GPUDevice *device, int width, int height, const SDL_FRect &where, bool panel, std::vector<uint32_t> &out) {
    if (!Ready(device)) {
        return false;
    }
    SDL_GPUTexture *target = Target(width, height);
    SDL_GPUTransferBufferCreateInfo size = {};
    size.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    size.size = static_cast<Uint32>(width) * static_cast<Uint32>(height) * 4;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(m_device, &size);
    SDL_GPUCommandBuffer *commands = target && transfer ? SDL_AcquireGPUCommandBuffer(m_device) : nullptr;
    bool done = false;
    if (commands) {
        done = Paint(commands, target, width, height, where, panel);
        if (done) {
            SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
            SDL_GPUTextureRegion region = {};
            region.texture = target;
            region.w = static_cast<Uint32>(width);
            region.h = static_cast<Uint32>(height);
            region.d = 1;
            SDL_GPUTextureTransferInfo to = {};
            to.transfer_buffer = transfer;
            to.pixels_per_row = static_cast<Uint32>(width);
            to.rows_per_layer = static_cast<Uint32>(height);
            SDL_DownloadFromGPUTexture(copy, &region, &to);
            SDL_EndGPUCopyPass(copy);
        }
        // (waited for: never more than one of these in the GPU's queue)
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        done = fence && SDL_WaitForGPUFences(m_device, true, &fence, 1) && done;
        SDL_ReleaseGPUFence(m_device, fence);
        const void *from = done ? SDL_MapGPUTransferBuffer(m_device, transfer, false) : nullptr;
        done = from != nullptr;
        if (from) {
            out.resize(static_cast<size_t>(width) * height);
            memcpy(out.data(), from, out.size() * 4);
            SDL_UnmapGPUTransferBuffer(m_device, transfer);
        }
    }
    if (!done && m_error.empty()) {
        m_error = SDL_GetError();
    }
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);
    SDL_ReleaseGPUTexture(m_device, target);
    return done;
}

void View3D::TakePhoto(SDL_GPUDevice *device, int width, int height, const SDL_FRect &where) {
    if (!m_photo || width <= 0 || height <= 0) {
        return;
    }
    m_photo = false;
    // (twice the window's size, up to 4096 either way)
    const float by = std::min(2.0f, 4096.0f / static_cast<float>(std::max(width, height)));
    const int w = static_cast<int>(static_cast<float>(width) * by), h = static_cast<int>(static_cast<float>(height) * by);
    std::vector<uint32_t> pixels;
    if (photo && Picture(device, w, h, {where.x * by, where.y * by, where.w * by, where.h * by}, false, pixels)) {
        m_said = photo(pixels, w, h);
    } else {
        m_said = recomp::Tr("SCREENSHOT NOT SAVED");
    }
    m_saidAt = std::max<uint64_t>(1, SDL_GetTicks());
}

} // namespace port
