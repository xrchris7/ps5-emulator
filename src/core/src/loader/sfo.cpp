// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5emu/core/loader/sfo.h"

#include <cstring>

namespace ps5emu::core::loader {

namespace {

constexpr Size kHeaderSize = 0x14;
constexpr Size kIndexEntrySize = 0x10;
constexpr u8 kMagic[4] = {0x00, 0x50, 0x53, 0x46}; // "\0PSF"

u32 read_u32_le(const u8 *p) {
    return u32(p[0]) | (u32(p[1]) << 8) | (u32(p[2]) << 16) | (u32(p[3]) << 24);
}

u16 read_u16_le(const u8 *p) {
    return static_cast<u16>(u32(p[0]) | (u32(p[1]) << 8));
}

bool type_from_fmt(u16 fmt, SfoType &out) {
    switch (fmt) {
    case 0x0004:
        out = SfoType::Utf8Special;
        return true;
    case 0x0204:
        out = SfoType::Utf8String;
        return true;
    case 0x0404:
        out = SfoType::U32;
        return true;
    default:
        return false;
    }
}

} // namespace

bool Sfo::parse(const u8 *data, Size size, Sfo &out, std::string &error) {
    out = Sfo{};
    if (data == nullptr) {
        error = "null image";
        return false;
    }
    if (size < kHeaderSize) {
        error = "image smaller than the 0x14-byte header";
        return false;
    }
    if (std::memcmp(data, kMagic, sizeof(kMagic)) != 0) {
        error = "bad magic (expected 00 50 53 46, \"\\0PSF\")";
        return false;
    }

    const u32 version = read_u32_le(data + 4);
    const u32 key_start = read_u32_le(data + 8);
    const u32 data_start = read_u32_le(data + 12);
    const u32 entries = read_u32_le(data + 16);

    if (key_start >= size || data_start >= size) {
        error = "table start offsets out of bounds";
        return false;
    }
    const Size index_end = kHeaderSize + Size(entries) * kIndexEntrySize;
    if (index_end > key_start || index_end > data_start) {
        error = "index table overlaps a value table";
        return false;
    }

    out.raw_.assign(data, data + size);

    out.version_ = version;
    out.key_table_start_ = key_start;
    out.data_table_start_ = data_start;

    for (u32 i = 0; i < entries; ++i) {
        const u8 *idx = data + kHeaderSize + Size(i) * kIndexEntrySize;
        // Read every index field before touching raw_ (which may reallocate;
        // any `data` pointer into the caller's buffer would dangle then).
        const u16 key_offset = read_u16_le(idx + 0);
        const u16 fmt = read_u16_le(idx + 2);
        const u32 data_len = read_u32_le(idx + 4);
        const u32 data_max_len = read_u32_le(idx + 8);
        const u32 data_offset = read_u32_le(idx + 12);

        SfoEntry entry;
        entry.key_offset = key_offset;
        entry.data_len = data_len;
        entry.data_max_len = data_max_len;
        entry.data_offset = data_offset;

        // Key: must be NUL-terminated inside the image.
        const Size key_abs = Size(key_start) + entry.key_offset;
        if (key_abs >= size) {
            error = "entry key offset out of bounds";
            return false;
        }
        Size key_len = 0;
        const Size key_bound = size - key_abs;
        while (key_len < key_bound && out.raw_[key_abs + key_len] != 0) {
            ++key_len;
        }
        if (key_len == size - key_abs) {
            error = "unterminated key";
            return false;
        }
        entry.key.assign(reinterpret_cast<const char *>(out.raw_.data() + key_abs), key_len);

        // Data range: must sit fully inside the image.
        const u64 data_abs = u64(data_start) + entry.data_offset;
        if (data_abs >= size || data_abs + entry.data_len > size) {
            error = "entry data range out of bounds";
            return false;
        }

        entry.known_type = type_from_fmt(fmt, entry.type);
        out.entries_.push_back(entry);
    }
    return true;
}

const SfoEntry *Sfo::find(std::string_view key) const {
    for (const SfoEntry &entry : entries_) {
        if (key == entry.key) {
            return &entry;
        }
    }
    return nullptr;
}

bool Sfo::get_string(std::string_view key, std::string &out) const {
    const SfoEntry *entry = find(key);
    if (entry == nullptr || !entry->known_type) {
        return false;
    }
    if (entry->type != SfoType::Utf8String && entry->type != SfoType::Utf8Special) {
        return false;
    }
    const Size absolute = Size(data_table_start_) + entry->data_offset;
    if (absolute + entry->data_len > raw_.size()) {
        return false; // parse() already bounds-checked; defensive
    }
    Size length = 0;
    const Size data_bound = raw_.size() - absolute;
    while (length < entry->data_len && length < data_bound && raw_[absolute + length] != 0) {
        ++length; // truncate at the first NUL
    }
    out.assign(reinterpret_cast<const char *>(raw_.data() + absolute), length);
    return true;
}

bool Sfo::get_u32(std::string_view key, u32 &out) const {
    const SfoEntry *entry = find(key);
    if (entry == nullptr || !entry->known_type || entry->type != SfoType::U32 ||
        entry->data_len < 4) {
        return false;
    }
    const Size absolute = Size(data_table_start_) + entry->data_offset;
    out = read_u32_le(raw_.data() + absolute);
    return true;
}

} // namespace ps5emu::core::loader