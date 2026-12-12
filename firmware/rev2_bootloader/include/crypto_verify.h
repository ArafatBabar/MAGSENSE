/**
 * @file crypto_verify.h
 * @brief Self-contained CRC-32, SHA-256, SHA-512, and RFC 8032 Ed25519 verification
 *        for the MagSense STM32G431CB Secure Bootloader (MIT / Public Domain crypto core).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  data[64];
    size_t   datalen;
} MagSha256Ctx;

uint32_t mag_crc32(const void* data, size_t len, uint32_t initCrc);

void mag_sha256_init(MagSha256Ctx* ctx);
void mag_sha256_update(MagSha256Ctx* ctx, const uint8_t* data, size_t len);
void mag_sha256_final(MagSha256Ctx* ctx, uint8_t outHash[32]);
void mag_sha256_oneshot(const uint8_t* data, size_t len, uint8_t outHash[32]);

void mag_sha512(const uint8_t* data, size_t len, uint8_t outHash[64]);

/**
 * @brief Verify an RFC 8032 Ed25519 signature.
 * @return 0 if valid signature, non-zero (-1) if invalid.
 */
int mag_ed25519_verify(const uint8_t sig[64],
                       const uint8_t* msg,
                       size_t msgLen,
                       const uint8_t pubKey[32]);

#ifdef __cplusplus
}
#endif
