// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/loader/vfs.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace ps5emu::core::loader {

namespace fs = std::filesystem;

namespace {

// True when no path component is ".." (traversal protection).
bool segments_safe(std::string_view guest_path) {
    Size pos = 0;
    while (pos < guest_path.size()) {
        const Size next = guest_path.find('/', pos);
        const std::string_view segment = guest_path.substr(
            pos, next == std::string_view::npos ? std::string_view::npos : next - pos);
        if (segment == "..") {
            return false;
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + 1;
    }
    return true;
}

} // namespace

bool VfsRegistry::mount(std::string guest_prefix, std::string host_dir) {
    if (guest_prefix.size() < 2 || guest_prefix.front() != '/' || guest_prefix.back() != '/') {
        return false;
    }
    for (const Mount &existing : mounts_) {
        if (existing.guest_prefix == guest_prefix) {
            return false;
        }
    }
    mounts_.push_back(Mount{std::move(guest_prefix), std::move(host_dir)});
    return true;
}

bool VfsRegistry::resolves(std::string_view guest_path) const {
    std::string ignored;
    return resolve(guest_path, ignored);
}

bool VfsRegistry::resolve(std::string_view guest_path, std::string &out_host_path) const {
    if (guest_path.empty() || guest_path.front() != '/') {
        return false;
    }
    if (!segments_safe(guest_path)) {
        return false;
    }

    // Longest-prefix match wins (mirrors mount-point semantics).
    const Mount *best = nullptr;
    for (const Mount &candidate : mounts_) {
        if (guest_path.substr(0, candidate.guest_prefix.size()) == candidate.guest_prefix &&
            (best == nullptr || candidate.guest_prefix.size() > best->guest_prefix.size())) {
            best = &candidate;
        }
    }
    if (best == nullptr) {
        return false;
    }

    const std::string_view suffix = guest_path.substr(best->guest_prefix.size());
    if (suffix.empty()) {
        return false; // the mount root itself is not a file
    }
    out_host_path = (fs::path(best->host_dir) / std::string(suffix)).string();
    return true;
}

bool VfsRegistry::read_file(std::string_view guest_path, std::vector<u8> &out) const {
    std::string host_path;
    if (!resolve(guest_path, host_path)) {
        return false;
    }
    std::ifstream file(host_path, std::ios::binary);
    if (!file) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

} // namespace ps5emu::core::loader