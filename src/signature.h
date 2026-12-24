#pragma once
// Checks that an update really comes from the Core-PS4 maintainers: SHA-256 and RSA-2048 (PKCS #1 v1.5) verification.

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

#include "update_key.h"

namespace core {

class Sha256 {
public:
    void add(const char* data, size_t size) {
        total += size;
        while (size--) {
            block[used++] = static_cast<uint8_t>(*data++);
            if (used == 64) mix();
        }
    }
    std::string finish() {
        const uint64_t bits = total * 8;
        add("\x80", 1);
        while (used != 56) add("\0", 1);
        for (int shift = 56; shift >= 0; shift -= 8) {
            const char byte = static_cast<char>(bits >> shift);
            add(&byte, 1);
        }
        std::string digest;
        for (uint32_t word : h) for (int shift = 24; shift >= 0; shift -= 8) digest += static_cast<char>(word >> shift);
        return digest;
    }

private:
    static uint32_t rotate(uint32_t value, int count) { return value >> count | value << (32 - count); }
    void mix() {
        static constexpr uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64], s[8];
        for (int i = 0; i < 16; ++i) w[i] = block[4 * i] << 24 | block[4 * i + 1] << 16 | block[4 * i + 2] << 8 | block[4 * i + 3];
        for (int i = 16; i < 64; ++i)
            w[i] = w[i - 16] + w[i - 7] + (rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ w[i - 15] >> 3) +
                   (rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ w[i - 2] >> 10);
        std::memcpy(s, h, sizeof(s));
        for (int i = 0; i < 64; ++i) {
            const uint32_t one = s[7] + (rotate(s[4], 6) ^ rotate(s[4], 11) ^ rotate(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
            const uint32_t two = (rotate(s[0], 2) ^ rotate(s[0], 13) ^ rotate(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
            std::memmove(s + 1, s, 7 * sizeof(s[0]));
            s[4] += one;
            s[0] = one + two;
        }
        for (int i = 0; i < 8; ++i) h[i] += s[i];
        used = 0;
    }
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t block[64] = {};
    size_t used = 0;
    uint64_t total = 0;
};

inline std::string to_hex(const std::string& bytes) {
    std::string hex;
    for (unsigned char c : bytes) { hex += "0123456789abcdef"[c >> 4]; hex += "0123456789abcdef"[c & 15]; }
    return hex;
}

namespace rsa {
using Number = std::array<uint32_t, 64>;  // 2048 bits, lowest part first

inline bool parse(const std::string& hex, Number& out) {
    if (hex.size() != 512) return false;
    out = {};
    for (size_t i = 0; i < 512; ++i) {
        const char c = hex[511 - i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0) return false;
        out[i / 8] |= static_cast<uint32_t>(digit) << (4 * (i % 8));
    }
    return true;
}
inline bool less(const Number& a, const Number& b) {
    for (size_t i = 64; i-- > 0;) if (a[i] != b[i]) return a[i] < b[i];
    return false;
}
// a = (a + b) mod n, for a and b below n
inline void add(Number& a, const Number& b, const Number& n) {
    uint64_t carry = 0;
    for (size_t i = 0; i < 64; ++i) { carry += uint64_t(a[i]) + b[i]; a[i] = static_cast<uint32_t>(carry); carry >>= 32; }
    if (!carry && less(a, n)) return;
    uint64_t borrow = 0;
    for (size_t i = 0; i < 64; ++i) { const uint64_t part = uint64_t(a[i]) - n[i] - borrow; a[i] = static_cast<uint32_t>(part); borrow = part >> 63; }
}
inline Number multiply(const Number& a, const Number& b, const Number& n) {
    Number result{};
    for (size_t bit = 2048; bit-- > 0;) {
        add(result, Number(result), n);
        if (b[bit / 32] >> (bit % 32) & 1) add(result, a, n);
    }
    return result;
}
}  // namespace rsa

// True if `signature` (hex) was made for `text` with the private half of `key`.
inline bool signed_by_us(const std::string& text, const std::string& signature, const std::string& key = UPDATE_KEY) {
    rsa::Number n, s, expected;
    if (!rsa::parse(key, n) || !rsa::parse(signature, s) || !rsa::less(s, n)) return false;
    rsa::Number power = s;
    for (int i = 0; i < 16; ++i) power = rsa::multiply(power, power, n);
    power = rsa::multiply(power, s, n);  // s to the power of 65537
    Sha256 hash;
    hash.add(text.data(), text.size());
    const std::string end = "003031300d060960864801650304020105000420" + to_hex(hash.finish());
    return rsa::parse("0001" + std::string(508 - end.size(), 'f') + end, expected) && power == expected;
}

}  // namespace core
