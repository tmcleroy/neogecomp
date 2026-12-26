#version 450
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp.
// One flat cut-out of the 3D view (port/view3d.h): its corners, already where the camera sees them (clip space, the
// distance in w, so that the picture on it is right in perspective), as a strip: top left, top right, bottom left, bottom right
layout(location = 0) out vec2 uv;
layout(set = 1, binding = 0) uniform Quad {
    vec4 corner[4];
};
void main() {
    uv = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    gl_Position = corner[gl_VertexIndex];
}
