// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// param.sfo (System File Object) parser — the game/app metadata container.
//
// Every retail PS4/PS5 package ships a `param.sfo` (in `sce_sys/`) holding
// the metadata the console reads before boot: TITLE, TITLE_ID, APP_VER,
// SYSTEM_VER, PARENTAL_LEVEL... Reading it is the first step of any boot
// chain (shadPS4 extracts Title ID / SDK / firmware requirements from it —
// docs/RESEARCH.md section 4).
//
// FORMAT (implemented from public community documentation — the psdevwiki
// PARAM.SFO pages for PSP/PS3/PS4; the layout is shared across platforms):
//   header (0x14 bytes):
//     0x00 magic "\0PSF" (bytes 00 50 53 46)
//     0x04 version    (01 01 00 00 = v1.01)
//     0x08 key_table_start  (absolute, LE u32)
//     0x0C data_table_start (absolute, LE u32)
//     0x10 tables_entries   (LE u32)
//   index table @ 0x14 — 16-byte entries:
//     +0x00 key_offset u16 (relative to key_table_start)
//     +0x02 param_fmt  u16 (see SfoType)
//     +0x04 data_len   u32 (used length; strings include the NUL)
//     +0x08 data_max_len u32 (reserved size; TITLE_ID is always 16)
//     +0x0C data_offset u32 (relative to data_table_start)
//   key table: NUL-terminated UTF-8 keys, padded to a multiple of 4.
//   data table: raw values — strings use `len` bytes (trailing NUL),
//     integers 4 bytes LE. No padding between data entries.
//
// Supported value types (subset, same docs): UTF-8 string (0x0204), 32-bit
// unsigned integer (0x0404), special UTF-8 (0x0004 — system-generated
// content mode; treated as a string). Unknown types are preserved in the
// entry but not decoded (documented limitation).
//
// Parsing is fully bounds-checked: malformed or hostile images are rejected
// with an error string and never read out of bounds.
#pragma once

#include "ps5emu/core/types.h"

#include <string>
#include <string_view>
#include <vector>

namespace ps5emu::core::loader {

enum class SfoType : u16 {
    Utf8Special = 0x0004, // bytes 04 00 — system-generated content mode
    Utf8String = 0x0204,  // bytes 04 02 — NUL-terminated UTF-8 string
    U32 = 0x0404,         // bytes 04 04 — 32-bit unsigned integer
};

struct SfoEntry {
    std::string key;
    SfoType type = SfoType::Utf8String;
    bool known_type = false; // false when param_fmt is outside the subset
    u32 data_len = 0;        // used length (strings include the NUL)
    u32 data_max_len = 0;    // reserved size
    u32 data_offset = 0;     // relative to Sfo data-table start
    u16 key_offset = 0;      // relative to Sfo key-table start
};

class Sfo {
public:
    // Parses a complete param.sfo image. `error` receives a human-readable
    // reason on failure.
    [[nodiscard]] static bool parse(const u8 *data, Size size, Sfo &out, std::string &error);

    [[nodiscard]] const SfoEntry *find(std::string_view key) const;

    // String value (truncated at the first NUL); false for unknown keys and
    // non-string entries.
    [[nodiscard]] bool get_string(std::string_view key, std::string &out) const;

    [[nodiscard]] bool get_u32(std::string_view key, u32 &out) const;

    [[nodiscard]] u32 version() const { return version_; }
    [[nodiscard]] Size entry_count() const { return entries_.size(); }

private:
    std::vector<u8> raw_; // owning copy of the parsed image
    Size key_table_start_ = 0;
    Size data_table_start_ = 0;
    u32 version_ = 0;
    std::vector<SfoEntry> entries_;
};

} // namespace ps5emu::core::loader