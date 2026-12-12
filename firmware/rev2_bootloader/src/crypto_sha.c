/**
 * @file crypto_sha.c
 * @brief FIPS 180-4 SHA-256, SHA-512, and IEEE 802.3 CRC-32 implementations.
 */

#include "crypto_verify.h"
#include <string.h>

uint32_t mag_crc32(const void* data, size_t len, uint32_t initCrc) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t crc = ~initCrc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

/* ================================ SHA-256 ================================ */

#define ROR32(x, n) (((x) >> (n)) | ((x) << (32u - (n))))

static const uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static void sha256_transform(MagSha256Ctx* ctx, const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24u) |
               ((uint32_t)block[i * 4 + 1] << 16u) |
               ((uint32_t)block[i * 4 + 2] << 8u) |
               ((uint32_t)block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = ROR32(w[i - 15], 7u) ^ ROR32(w[i - 15], 18u) ^ (w[i - 15] >> 3u);
        const uint32_t s1 = ROR32(w[i - 2], 17u) ^ ROR32(w[i - 2], 19u) ^ (w[i - 2] >> 10u);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (int i = 0; i < 64; ++i) {
        const uint32_t S1   = ROR32(e, 6u) ^ ROR32(e, 11u) ^ ROR32(e, 25u);
        const uint32_t ch   = (e & f) ^ ((~e) & g);
        const uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
        const uint32_t S0   = ROR32(a, 2u) ^ ROR32(a, 13u) ^ ROR32(a, 22u);
        const uint32_t maj  = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = S0 + maj;

        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void mag_sha256_init(MagSha256Ctx* ctx) {
    ctx->datalen = 0u;
    ctx->bitlen  = 0u;
    ctx->state[0] = 0x6a09e667u;
    ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u;
    ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu;
    ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu;
    ctx->state[7] = 0x5be0cd19u;
}

void mag_sha256_update(MagSha256Ctx* ctx, const uint8_t* data, size_t len) {
    for (size_t i = 0u; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64u) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512u;
            ctx->datalen = 0u;
        }
    }
}

void mag_sha256_final(MagSha256Ctx* ctx, uint8_t outHash[32]) {
    size_t i = ctx->datalen;
    if (ctx->datalen < 56u) {
        ctx->data[i++] = 0x80u;
        while (i < 56u) ctx->data[i++] = 0x00u;
    } else {
        ctx->data[i++] = 0x80u;
        while (i < 64u) ctx->data[i++] = 0x00u;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56u);
    }

    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    for (int k = 0; k < 8; ++k) {
        ctx->data[63 - k] = (uint8_t)(ctx->bitlen >> (k * 8));
    }
    sha256_transform(ctx, ctx->data);

    for (int j = 0; j < 8; ++j) {
        outHash[j * 4]     = (uint8_t)(ctx->state[j] >> 24u);
        outHash[j * 4 + 1] = (uint8_t)(ctx->state[j] >> 16u);
        outHash[j * 4 + 2] = (uint8_t)(ctx->state[j] >> 8u);
        outHash[j * 4 + 3] = (uint8_t)(ctx->state[j]);
    }
}

void mag_sha256_oneshot(const uint8_t* data, size_t len, uint8_t outHash[32]) {
    MagSha256Ctx ctx;
    mag_sha256_init(&ctx);
    mag_sha256_update(&ctx, data, len);
    mag_sha256_final(&ctx, outHash);
}

/* ================================ SHA-512 ================================ */

#define ROR64(x, n) (((x) >> (n)) | ((x) << (64u - (n))))

static const uint64_t kSha512K[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
};

static void sha512_transform(uint64_t state[8], const uint8_t block[128]) {
    uint64_t w[80];
    for (int i = 0; i < 16; ++i) {
        uint64_t v = 0u;
        for (int b = 0; b < 8; ++b) {
            v = (v << 8u) | block[i * 8 + b];
        }
        w[i] = v;
    }
    for (int i = 16; i < 80; ++i) {
        const uint64_t s0 = ROR64(w[i - 15], 1u) ^ ROR64(w[i - 15], 8u) ^ (w[i - 15] >> 7u);
        const uint64_t s1 = ROR64(w[i - 2], 19u) ^ ROR64(w[i - 2], 61u) ^ (w[i - 2] >> 6u);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint64_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint64_t e = state[4], f = state[5], g = state[6], h = state[7];

    for (int i = 0; i < 80; ++i) {
        const uint64_t S1   = ROR64(e, 14u) ^ ROR64(e, 18u) ^ ROR64(e, 41u);
        const uint64_t ch   = (e & f) ^ ((~e) & g);
        const uint64_t t1   = h + S1 + ch + kSha512K[i] + w[i];
        const uint64_t S0   = ROR64(a, 28u) ^ ROR64(a, 34u) ^ ROR64(a, 39u);
        const uint64_t maj  = (a & b) ^ (a & c) ^ (b & c);
        const uint64_t t2   = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

void mag_sha512(const uint8_t* data, size_t len, uint8_t outHash[64]) {
    uint64_t state[8] = {
        0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL,
        0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
        0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
    };

    uint8_t block[128];
    size_t idx = 0u;
    for (size_t i = 0u; i < len; ++i) {
        block[idx++] = data[i];
        if (idx == 128u) {
            sha512_transform(state, block);
            idx = 0u;
        }
    }

    block[idx++] = 0x80u;
    if (idx > 112u) {
        while (idx < 128u) block[idx++] = 0x00u;
        sha512_transform(state, block);
        idx = 0u;
    }
    while (idx < 112u) block[idx++] = 0x00u;

    /* 128-bit big-endian bit length (upper 64 bits zero for MCU flash sizes) */
    memset(block + 112u, 0, 8u);
    const uint64_t bitlen = (uint64_t)len * 8ULL;
    for (int k = 0; k < 8; ++k) {
        block[127 - k] = (uint8_t)(bitlen >> (k * 8));
    }
    sha512_transform(state, block);

    for (int j = 0; j < 8; ++j) {
        for (int b = 0; b < 8; ++b) {
            outHash[j * 8 + b] = (uint8_t)(state[j] >> ((7 - b) * 8));
        }
    }
}
