# Building ps5-emulator

## Requirements

| Tool | Version | Notes |
|---|---|---|
| CMake | ≥ 3.16 | 3.20+ recommended for `CMakePresets.json` |
| C++20 compiler | GCC ≥ 10, Clang ≥ 12, MSVC 2019+ | CI uses GCC 14, Clang 19, MSVC latest |
| Vulkan SDK / headers | optional | enables the Vulkan backend; otherwise the Null backend is used |
| glslang + python3 | optional | only for regenerating embedded shaders after editing `src/gpu/shaders/*.glsl` |

## Quick start (Linux)

```bash
# Debian/Ubuntu — minimal dependencies:
sudo apt install -y cmake g++ libvulkan-dev mesa-vulkan-drivers   # Vulkan optional
# Fedora:  sudo dnf install -y cmake gcc-c++ vulkan-headers vulkan-loader mesa-vulkan-drivers

cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j"$(nproc)"

ctest --test-dir build --output-on-failure     # unit tests
./build/bin/ps5emu --selftest                  # memory subsystem self-test
./build/bin/ps5emu --backend vulkan --frames 3 --verify   # headless render demo
```

No Vulkan SDK? The build degrades gracefully:

```
CMake Warning: PS5EMU_ENABLE_VULKAN=ON but no Vulkan SDK was found. ...
```

Everything still compiles and tests run; `ps5emu` uses the Null backend.
Mesa's **lavapipe** (software Vulkan, `mesa-vulkan-drivers` package) is enough
to exercise the real Vulkan path without a GPU.

## Windows

```powershell
cmake -B build -A x64 -DCMAKE_CONFIGURATION_TYPES=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build\bin\Release\ps5emu.exe --selftest
```

For the Vulkan backend install the [Vulkan SDK](https://vulkan.lunarg.com/sdk)
(provides headers, loader and `Vulkan_DIR` automatically).

## macOS

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo   # Xcode or Homebrew clang
cmake --build build -j"$(sysctl -n hw.ncpu)"
ctest --test-dir build --output-on-failure
./build/bin/ps5emu --selftest
```

Vulkan on macOS runs through [MoltenVK](https://github.com/KhronosGroup/MoltenVK);
`brew install vulkan headers` / the LunarG SDK for macOS will be picked up by
CMake. Without it, the Null backend is used.

## CMake options

| Option | Default | Meaning |
|---|---|---|
| `PS5EMU_ENABLE_VULKAN` | `ON` | Build the Vulkan backend (auto-degrades to Null when no SDK is found) |
| `PS5EMU_BUILD_TESTS` | `ON` | Build the unit test suite (ctest) |
| `CMAKE_BUILD_TYPE` | `Release` | Single-config generators |

Presets are provided for Unix-like systems:

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

## Runtime options (`ps5emu`)

```
(default)                  headless GPU demo (render + pixel verification)
--backend <vulkan|null>    GPU backend (default: vulkan, degrades to null)
--frames <n>               headless frames to render (default: 1)
--verify / --no-verify     pixel readback verification (default: on)
--selftest                 core memory self-test, no GPU needed
--run-demo                 run hand-assembled guest programs on the interpreter
--elf <file>               load an ELF64 x86-64 executable into guest memory
--run                      with --elf: execute the loaded program
--max-instructions <n>     execution cap for --run/--run-demo (default 1000000)
--version, -h/--help
```

## Sanitizer builds

```bash
cmake -B build-san -DCMAKE_BUILD_TYPE=Debug -DPS5EMU_ENABLE_SANITIZERS=ON
cmake --build build-san -j"$(nproc)"
ctest --test-dir build-san --output-on-failure
```

Enables AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang). The full
test suite is verified clean under both.

## Regenerating shaders

Only needed after editing `src/gpu/shaders/*.glsl`:

```bash
./tools/gen_shaders.sh   # requires glslangValidator + python3
```

The generated `src/gpu/include/ps5emu/gpu/shaders_spv.h` **is committed**, so
normal builds never require glslang.

## Troubleshooting

| Symptom | Fix |
|---|---|
| `no Vulkan physical devices found` at runtime | Install a driver: NVIDIA/AMD/Intel vendor driver, or `mesa-vulkan-drivers` for lavapipe. Check with `vulkaninfo --summary`. |
| CMake can't find Vulkan on Windows | Install the Vulkan SDK, or pass `-DVULKAN_SDK="C:/VulkanSDK/x.y.z"`. |
| Build without Vulkan entirely | `-DPS5EMU_ENABLE_VULKAN=OFF` |
| Tests fail in a container without `/dev/dri` | lavapipe should still work; ensure `VK_ICD_FILENAMES` isn't pointing at a stale ICD json. |

## CI parity

The GitHub Actions matrix (`.github/workflows/ci.yml`) builds on
ubuntu-latest (with lavapipe-rendered Vulkan verification), windows-latest
(MSVC) and macos-latest (Clang), and enforces `clang-format` style on every
PR. If your local build diverges from CI, the CI logs are the source of truth.