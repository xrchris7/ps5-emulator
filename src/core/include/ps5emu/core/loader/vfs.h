// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Virtual file system: guest path prefixes mapped onto host directories.
//
// Guest software opens absolute guest paths ("/host-games/PS5EM00001/
// eboot.bin", "/app0/...", "/data/...") that only exist inside the
// emulated filesystem. Real console emulators bridge that gap with mount
// points — shadPS4's Core::FileSys::MntPoints maps PS4 internal paths to
// host directories (docs/RESEARCH.md section 4). This subset mounts host
// directories read-only, resolves with longest-prefix matching, and
// refuses any path traversal.
#pragma once

#include "ps5emu/core/types.h"

#include <string>
#include <string_view>
#include <vector>

namespace ps5emu::core::loader {

class VfsRegistry {
public:
    // Mounts `host_dir` at guest prefix `guest_prefix` (must start and end
    // with '/'). Fails on malformed or duplicate prefixes.
    bool mount(std::string guest_prefix, std::string host_dir);

    [[nodiscard]] bool resolves(std::string_view guest_path) const;

    // Resolves a guest path to a host filesystem path. Fails for unmounted
    // prefixes, the mount root itself, and any ".." component (no
    // traversal escapes).
    [[nodiscard]] bool resolve(std::string_view guest_path, std::string &out_host_path) const;

    // Reads a mounted guest file into `out` (binary).
    [[nodiscard]] bool read_file(std::string_view guest_path, std::vector<u8> &out) const;

    [[nodiscard]] Size mount_count() const { return mounts_.size(); }

private:
    struct Mount {
        std::string guest_prefix;
        std::string host_dir;
    };
    std::vector<Mount> mounts_;
};

} // namespace ps5emu::core::loader