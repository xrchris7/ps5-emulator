#!/usr/bin/env bash
# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compiles the GLSL shaders in src/gpu/shaders to SPIR-V and regenerates the
# embedded header consumed by the Vulkan backend.
#
# Requires: glslangValidator (glslang-tools package or the Vulkan SDK) and
#           python3.
#
# The generated header IS committed to the repository, so contributors and CI
# never need glslang to build — run this script only after editing shaders.
set -euo pipefail

cd "$(dirname "$0")/.."

SHADERS_DIR="src/gpu/shaders"
OUT_HEADER="src/gpu/include/ps5emu/gpu/shaders_spv.h"

command -v glslangValidator >/dev/null 2>&1 || {
    echo "error: glslangValidator not found." >&2
    echo "       Install it via your package manager (glslang-tools / Vulkan SDK)." >&2
    exit 1
}
command -v python3 >/dev/null 2>&1 || { echo "error: python3 not found" >&2; exit 1; }

glslangValidator -V "${SHADERS_DIR}/triangle.vert" -o "${SHADERS_DIR}/triangle.vert.spv"
glslangValidator -V "${SHADERS_DIR}/triangle.frag" -o "${SHADERS_DIR}/triangle.frag.spv"

python3 tools/spv_to_header.py \
    --input "${SHADERS_DIR}/triangle.vert.spv" --symbol kTriangleVertSpv \
    --input "${SHADERS_DIR}/triangle.frag.spv" --symbol kTriangleFragSpv \
    --output "${OUT_HEADER}"

echo "done: ${OUT_HEADER}"