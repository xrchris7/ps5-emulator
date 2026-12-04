#version 450
// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Demo triangle: geometry comes from gl_VertexIndex, so the backend needs no
// vertex buffer — the same "generated geometry" pattern the real GPU backend
// will use for emulated draw calls.
vec2 positions[3] = vec2[3](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2(-1.0,  1.0)
);

void main() {
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
}