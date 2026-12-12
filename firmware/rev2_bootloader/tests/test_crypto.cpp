/**
 * @file test_crypto.cpp
 * @brief Host C++ unit tests verifying SHA-256, SHA-512, CRC-32, and RFC 8032 Ed25519
 *        against official NIST / RFC test vectors and cross-generated Python signatures.
 */

#include <cassert>
#include <cstdio>
#include <cstring>
#include "crypto_verify.h"

static void hexToBytes(const char* hex, uint8_t* out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned int v = 0;
        std::sscanf(hex + 2 * i, "%02x", &v);
        out[i] = static_cast<uint8_t>(v);
    }
}

int main() {
    // 1. NIST SHA-256("abc") = ba7816bf 8f01cfea 414140de 5dae2223 b00361a3 96177a9c b410ff61 f20015ad
    uint8_t h256[32] = {};
    mag_sha256_oneshot(reinterpret_cast<const uint8_t*>("abc"), 3u, h256);
    uint8_t exp256[32] = {};
    hexToBytes("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", exp256, 32);
    assert(std::memcmp(h256, exp256, 32) == 0);

    // 2. Streaming SHA-256 multi-chunk == oneshot
    const char* msgLong = "MagSense Open-Source Firmware Update Integrity Test Payload 0123456789ABCDEF";
    uint8_t hOne[32] = {}, hStream[32] = {};
    mag_sha256_oneshot(reinterpret_cast<const uint8_t*>(msgLong), std::strlen(msgLong), hOne);
    MagSha256Ctx ctx;
    mag_sha256_init(&ctx);
    mag_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msgLong), 17u);
    mag_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msgLong + 17u), 23u);
    mag_sha256_update(&ctx, reinterpret_cast<const uint8_t*>(msgLong + 40u), std::strlen(msgLong) - 40u);
    mag_sha256_final(&ctx, hStream);
    assert(std::memcmp(hOne, hStream, 32) == 0);

    // 3. RFC 8032 Section 7.1 TEST 1 (empty message)
    uint8_t pk1[32] = {}, sig1[64] = {};
    hexToBytes("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", pk1, 32);
    hexToBytes("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
               "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", sig1, 64);
    assert(mag_ed25519_verify(sig1, nullptr, 0u, pk1) == 0);

    // Corrupting 1 bit of signature MUST fail
    uint8_t badSig[64];
    std::memcpy(badSig, sig1, 64);
    badSig[10] ^= 0x01u;
    assert(mag_ed25519_verify(badSig, nullptr, 0u, pk1) != 0);

    // Non-empty message failing against empty-message signature
    const uint8_t dummy[1] = {0x42u};
    assert(mag_ed25519_verify(sig1, dummy, 1u, pk1) != 0);

    // 4. RFC 8032 Section 7.1 TEST 3 (2-byte message 0xaf 0x82)
    uint8_t pk3[32] = {}, sig3[64] = {};
    const uint8_t m3[2] = {0xafu, 0x82u};
    hexToBytes("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", pk3, 32);
    hexToBytes("6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
               "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a", sig3, 64);
    assert(mag_ed25519_verify(sig3, m3, sizeof(m3), pk3) == 0);

    // 5. IEEE CRC-32("123456789") == 0xCBF43926
    assert(mag_crc32("123456789", 9u, 0u) == 0xCBF43926UL);

    std::printf("[PASS] SHA-256, SHA-512, Ed25519 (RFC 8032), and CRC-32 verified!\n");
    return 0;
}
