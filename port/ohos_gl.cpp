// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
#include "ohos_gl.h"

#include <GLES3/gl3.h>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace port {

namespace {

unsigned Compile(GLenum type, const char *source, std::string &error) {
    const GLuint shader = glCreateShader(type);
    if (!shader) {
        error = "glCreateShader failed";
        return 0;
    }
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        error = log;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

OhosGl::~OhosGl() {
    Close();
}

bool OhosGl::Open(SDL_Window *window, std::string &error) {
    m_window = window;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    m_context = SDL_GL_CreateContext(window);
    if (!m_context) {
        error = SDL_GetError();
        return false;
    }
    SDL_GL_SetSwapInterval(0);

    static const char *kVertex = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
uniform vec2 uMin;
uniform vec2 uMax;
out vec2 vUV;
void main() {
    vUV = aUV;
    vec2 p = mix(uMin, uMax, aPos);
    gl_Position = vec4(p, 0.0, 1.0);
})";
    static const char *kFragment = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
out vec4 o;
void main() {
    o = texture(uTex, vUV);
})";
    const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertex, error);
    if (!vertex) {
        return false;
    }
    const GLuint fragment = Compile(GL_FRAGMENT_SHADER, kFragment, error);
    if (!fragment) {
        glDeleteShader(vertex);
        return false;
    }
    m_program = glCreateProgram();
    glAttachShader(m_program, vertex);
    glAttachShader(m_program, fragment);
    glLinkProgram(m_program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(m_program, sizeof log, nullptr, log);
        error = log;
        Close();
        return false;
    }
    m_uniformTexture = glGetUniformLocation(m_program, "uTex");
    m_uniformMin = glGetUniformLocation(m_program, "uMin");
    m_uniformMax = glGetUniformLocation(m_program, "uMax");

    // (a quad in 0..1, its corners' texture coordinates)
    static const float kQuad[] = {
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
    };
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    glGenBuffers(1, &m_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof kQuad, kQuad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void *>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void *>(2 * sizeof(float)));

    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return true;
}

void OhosGl::Show(const uint32_t *pixels, int w, int h, const SDL_FRect &to) {
    if (!m_context || !m_window) {
        return;
    }
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(m_window, &pw, &ph);
    if (pw <= 0 || ph <= 0) {
        return;
    }
    glViewport(0, 0, pw, ph);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!pixels || w <= 0 || h <= 0) {
        SDL_GL_SwapWindow(m_window);
        return;
    }
    glBindTexture(GL_TEXTURE_2D, m_texture);
    if (w != m_textureW || h != m_textureH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        m_textureW = w;
        m_textureH = h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }

    const float x0 = to.x / static_cast<float>(pw) * 2.0f - 1.0f;
    const float x1 = (to.x + to.w) / static_cast<float>(pw) * 2.0f - 1.0f;
    const float y0 = 1.0f - to.y / static_cast<float>(ph) * 2.0f;
    const float y1 = 1.0f - (to.y + to.h) / static_cast<float>(ph) * 2.0f;
    {
        static bool told = false;
        if (!told) {
            told = true;
            fprintf(stderr, "ohos GL: window %dx%d, picture %dx%d at %.0fx%.0f@%.0f,%.0f\n", pw, ph, w, h, to.w, to.h, to.x, to.y);
        }
    }
    glUseProgram(m_program);
    glUniform1i(m_uniformTexture, 0);
    glUniform2f(m_uniformMin, x0, y0);
    glUniform2f(m_uniformMax, x1, y1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (m_layerValid) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, m_layerTexture);
        glUniform1i(m_uniformTexture, 0);
        glUniform2f(m_uniformMin, -1.0f, 1.0f);
        glUniform2f(m_uniformMax, 1.0f, -1.0f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_BLEND);
    }
    SDL_GL_SwapWindow(m_window);
}

void OhosGl::SetWindowLayer(const uint32_t *pixels, int w, int h, int dirtyX, int dirtyY, int dirtyW, int dirtyH) {
    if (!m_context || !pixels || w <= 0 || h <= 0) {
        m_layerValid = false;
        m_layerW = m_layerH = 0;
        return;
    }
    const bool newTexture = !m_layerTexture || w != m_layerW || h != m_layerH;
    if (!m_layerTexture) {
        glGenTextures(1, &m_layerTexture);
        glBindTexture(GL_TEXTURE_2D, m_layerTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, m_layerTexture);
    if (newTexture) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        m_layerW = w;
        m_layerH = h;
    } else if (dirtyW != 0 && dirtyH != 0) {
        // (the texture stays allocated: only the pixels that changed go up)
        const int x = dirtyW < 0 ? 0 : std::clamp(dirtyX, 0, w);
        const int y = dirtyH < 0 ? 0 : std::clamp(dirtyY, 0, h);
        const int rw = dirtyW < 0 ? w - x : std::clamp(dirtyW, 0, w - x);
        const int rh = dirtyH < 0 ? h - y : std::clamp(dirtyH, 0, h - y);
        if (rw > 0 && rh > 0) {
            glPixelStorei(GL_UNPACK_ROW_LENGTH, w);
            glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE,
                            pixels + static_cast<size_t>(y) * w + x);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        }
    }
    m_layerValid = true;
}

void OhosGl::Close() {
    if (m_texture) {
        glDeleteTextures(1, &m_texture);
        m_texture = 0;
    }
    if (m_layerTexture) {
        glDeleteTextures(1, &m_layerTexture);
        m_layerTexture = 0;
    }
    m_layerValid = false;
    m_layerW = m_layerH = 0;
    if (m_vbo) {
        glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }
    if (m_vao) {
        glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
    if (m_program) {
        glDeleteProgram(m_program);
        m_program = 0;
    }
    if (m_context) {
        SDL_GL_DestroyContext(m_context);
        m_context = nullptr;
    }
    m_window = nullptr;
    m_textureW = m_textureH = 0;
    m_uniformTexture = m_uniformMin = m_uniformMax = -1;
}

} // namespace port
