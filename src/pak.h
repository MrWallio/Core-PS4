#pragma once
// Writes an Unreal Engine 4 pak (version 5, uncompressed), the format Fortnite 4.1 uses.

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace core {

struct PakFile {
    std::string path;  // For example FortniteGame/Config/DefaultEngine.ini
    std::string data;
};

inline std::string sha1(const std::string& input) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string message = input;
    message += '\x80';
    while (message.size() % 64 != 56) message += '\0';
    const uint64_t bits = static_cast<uint64_t>(input.size()) * 8;
    for (int shift = 56; shift >= 0; shift -= 8) message += static_cast<char>(bits >> shift);

    const auto rotate = [](uint32_t value, int count) { return value << count | value >> (32 - count); };
    for (size_t block = 0; block < message.size(); block += 64) {
        uint32_t w[80];
        for (int i = 0; i < 80; ++i) {
            if (i < 16) {
                w[i] = 0;
                for (int j = 0; j < 4; ++j) w[i] = w[i] << 8 | static_cast<uint8_t>(message[block + i * 4 + j]);
            } else {
                w[i] = rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            }
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d
                             : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const uint32_t next = rotate(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotate(b, 30); b = a; a = next;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string digest;
    for (uint32_t word : h) for (int shift = 24; shift >= 0; shift -= 8) digest += static_cast<char>(word >> shift);
    return digest;
}

inline void put(std::string& out, uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out += static_cast<char>(value >> (8 * i));
}

inline std::string pak_entry(const std::string& data, uint64_t offset) {
    std::string out;
    put(out, offset, 8);
    put(out, data.size(), 8);  // Stored size
    put(out, data.size(), 8);  // Real size
    put(out, 0, 4);            // Not compressed
    out += sha1(data);
    put(out, 0, 1);            // Not encrypted
    put(out, 0, 4);            // No compression blocks
    return out;
}

inline std::string build_pak(const std::vector<PakFile>& files) {
    if (files.empty()) return {};
    const auto text = [](std::string& out, const std::string& value) {
        put(out, value.size() + 1, 4);
        out += value;
        out += '\0';
    };
    std::string pak, index;
    text(index, "../../../");
    put(index, files.size(), 4);
    for (const auto& file : files) {
        text(index, file.path);
        index += pak_entry(file.data, pak.size());
        pak += pak_entry(file.data, 0);
        pak += file.data;
    }
    const uint64_t index_offset = pak.size();
    pak += index;
    put(pak, 0, 1);  // Index is not encrypted
    put(pak, 0x5A6F12E1, 4);
    put(pak, 5, 4);
    put(pak, index_offset, 8);
    put(pak, index.size(), 8);
    pak += sha1(index);
    return pak;
}

}  // namespace core
