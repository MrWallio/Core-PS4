#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace core_poc {

struct TitleMetadata {
    char id[10]{};
    char name[64]{};
    char app_version[12]{};
    char content_version[12]{};
};

inline bool valid_ps4_title_id(const char* id) {
    // Repackaged games do not always keep Sony's CUSA prefix.
    if (std::strlen(id) != 9) return false;
    for (int i = 0; i < 9; ++i) {
        if (!(id[i] >= '0' && id[i] <= '9') && !(id[i] >= 'A' && id[i] <= 'Z')) return false;
    }
    return true;
}

inline uint32_t sfo_field(const uint8_t* bytes, int size) {
    uint32_t value = 0;
    for (int i = 0; i < size; ++i) value |= static_cast<uint32_t>(bytes[i]) << (8 * i);
    return value;
}

inline bool read_title_metadata(const uint8_t* bytes, size_t size, const char* expected_id,
                                TitleMetadata& metadata) {
    if (size < 20 || std::memcmp(bytes, "\0PSF", 4) != 0 || !valid_ps4_title_id(expected_id)) return false;
    const size_t keys = sfo_field(bytes + 8, 4);
    const size_t values = sfo_field(bytes + 12, 4);
    const size_t count = sfo_field(bytes + 16, 4);
    if (keys < 20 || keys > values || values > size || count > (keys - 20) / 16) return false;

    TitleMetadata parsed{};
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* entry = bytes + 20 + i * 16;
        const size_t key_offset = sfo_field(entry, 2);
        if (key_offset >= values - keys) return false;
        const auto* key = reinterpret_cast<const char*>(bytes + keys + key_offset);
        if (!std::memchr(key, 0, values - keys - key_offset)) return false;

        char* destination = nullptr;
        size_t capacity = 0;
        if (std::strcmp(key, "TITLE_ID") == 0) {
            destination = parsed.id;
            capacity = sizeof(parsed.id);
        } else if (std::strcmp(key, "TITLE") == 0) {
            destination = parsed.name;
            capacity = sizeof(parsed.name);
        } else if (std::strcmp(key, "APP_VER") == 0) {
            destination = parsed.app_version;
            capacity = sizeof(parsed.app_version);
        } else if (std::strcmp(key, "VERSION") == 0) {
            destination = parsed.content_version;
            capacity = sizeof(parsed.content_version);
        }
        if (!destination || sfo_field(entry + 2, 2) != 0x0204) continue;

        const size_t length = sfo_field(entry + 4, 4);
        const size_t offset = sfo_field(entry + 12, 4);
        if (offset > size - values || length > size - values - offset) return false;
        const auto* value = reinterpret_cast<const char*>(bytes + values + offset);
        const auto* end = static_cast<const char*>(std::memchr(value, 0, length));
        if (!end) return false;
        if (destination == parsed.id && end - value != 9) return false;
        const size_t available = static_cast<size_t>(end - value);
        const size_t copied = available < capacity - 1 ? available : capacity - 1;
        for (size_t j = 0; j < copied; ++j) {
            const auto character = static_cast<unsigned char>(value[j]);
            destination[j] = character >= 32 && character < 127 ? value[j] : '?';
        }
        destination[copied] = '\0';
    }
    if (std::strcmp(parsed.id, expected_id) != 0) return false;
    metadata = parsed;
    return true;
}

}  // namespace core_poc
