#version 450
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp.
// A cut-out of the 3D view (port/view3d.h): its pixels sharp blocks at any size and slant, only the edges between them
// blended over one of the screen's pixels, and its own border the same. The texture's alpha is premultiplied.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Look {
    vec4 tint; // times the colour (premultiplied: a dimmed cut-out's is less than 1 in red, green and blue alone)
    vec4 size; // the picture, in its own pixels (x, y)
};
void main() {
    vec2 at = uv * size.xy;
    vec2 step_ = max(fwidth(at), vec2(1e-6)); // (the picture's pixels to one of the screen's)
    vec2 edge = floor(at + 0.5);
    vec2 from = edge + clamp((at - edge) / step_, -0.5, 0.5);
    vec2 cover = clamp(min(at, size.xy - at) / step_ + 0.5, 0.0, 1.0);
    colour = texture(picture, from / size.xy) * tint * (cover.x * cover.y);
}
