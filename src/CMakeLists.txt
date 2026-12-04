# Module layout:
#   core — types, logging, memory subsystem, CPU/HLE/audio/input interfaces
#   gpu  — backend-agnostic GPU device abstraction + Vulkan/Null backends
#   app  — the `ps5emu` executable (headless demo + self-test driver)
add_subdirectory(core)
add_subdirectory(gpu)
add_subdirectory(app)