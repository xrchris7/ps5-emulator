# Contributing to ps5-emulator

Thanks for your interest! This project runs on honest, tested, clean-room
engineering. Read this before opening your first pull request.

## Ground rules

1. **Clean-room only.** Contributions must contain **no** proprietary code,
   firmware, BIOS images, decryption keys, or copyrighted assets (textures,
   audio, symbols dumps from commercial binaries). Public documentation,
   specifications, and independently-produced research are the allowed
   sources. PRs violating this will be closed, and repeat violations result in
   a ban. See "Legal rules" below.
2. **Tests or it didn't happen.** New logic ships with unit tests. The suite
   must be green (`ctest --test-dir build --output-on-failure`).
3. **Style is automated.** `clang-format` (config in `.clang-format`) is
   enforced by CI. Run it on touched files before committing.
4. **Be honest in docs.** If you add a feature, update the status tables and
   `docs/`. Overstating capabilities is the fastest way to lose trust here.

## Getting started

```bash
git clone https://github.com/YOUR_USERNAME/ps5-emulator.git
cd ps5-emulator
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

See [docs/BUILDING.md](docs/BUILDING.md) for platform-specific dependencies
and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the code layout.

## Where to look first

- **Good first issues**: labeling is planned around `good first issue` —
  test coverage for existing subsystems, docs polish, Null-backend tooling,
  and small CI improvements are always welcome.
- **Milestones**: `docs/ROADMAP.md` defines M1–M5 with acceptance criteria;
  pick work that advances a checklist item.
- **Subsystems with the most open design surface**: CPU decoder tables (M2),
  GPU command stream ingestion (M3), HLE service definitions (M4).

## Development workflow

1. Fork + branch from `main` (`feat/...`, `fix/...`, `docs/...`).
2. Make the change. Keep PRs focused — one subsystem or one concern each.
3. Build warning-free: the project compiles with `-Wall -Wextra -Wpedantic`;
   new warnings will fail review.
4. Add/extend tests under `tests/` (harness: `tests/test_framework.h`).
5. Run `clang-format -i` on changed files and `ctest`.
6. Commit with [Conventional Commits](https://www.conventionalcommits.org/):
   `feat(gpu): ...`, `fix(core): ...`, `docs: ...`, `test(memory): ...`,
   `ci: ...`.
7. Open a PR using the template; link related issues.

## Testing philosophy

- Unit tests live in `tests/test_*.cpp`, one file per subsystem.
- `Vulkan.HeadlessRenderAndVerify` is the integration smoke test: it builds a
  real pipeline and verifies pixels via readback (runs on lavapipe in CI).
- The demo binary (`ps5emu --selftest`, `ps5emu --verify`) doubles as an
  end-to-end check; CI runs both.
- When fixing a bug, add a regression test that fails before the fix.

## Code guidelines

- C++20, no new dependencies without discussion (the project is deliberately
  dependency-light; SDL2 arrives with M1 by proposal).
- Public headers document contracts; keep `docs/ARCHITECTURE.md` in sync when
  interfaces change.
- Errors in hot paths: return status codes, log once, never throw across
  module boundaries (exceptions only in setup/debug helpers).
- Namespaces mirror directories: `ps5emu::core::*`, `ps5emu::gpu::*`.

## Legal rules (read carefully)

- The emulator itself is original code, GPL-3.0-or-later (see `LICENSE`).
- **Never commit**: console firmware/BIOS dumps, proprietary drivers,
  decompilations of proprietary binaries, key/cert material, or ripped
  game assets.
- Reverse-engineering information used for implementation must come from
  public documentation or clean-room processes; when in doubt, open an issue
  and ask before writing code.
- By submitting a contribution you agree that it is your original work (or
  properly licensed) and that you license it under GPL-3.0-or-later.

## Code of conduct

This project follows the [Contributor Covenant](CODE_OF_CONDUCT.md). Be
constructive, assume good faith, and remember that maintainers are volunteers.

## Recognition

Contributors are listed in release notes (`CHANGELOG.md`). Meaningful
architecture contributions get themselves into `docs/ARCHITECTURE.md`
authorship notes. Thank you for building in the open.