#version 450
// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Emits the canonical demo color; the readback verifier compares against
// kTriangleColor in gpu_device.h.
layout(location = 0) out vec4 out_color;

void main() {
    out_color = vec4(0.95, 0.25, 0.35, 1.0);
}