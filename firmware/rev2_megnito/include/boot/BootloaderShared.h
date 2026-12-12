/**
 * @file BootloaderShared.h
 * @brief Shared flash partition layout, image header, atomic commit trailer,
 *        and RTC/TAMP backup-register mailbox for MagSense STM32G431CB.
 *
 * Flash Map (STM32G431CB = 128 KB, 64 x 2 KB pages, single-bank):
 *   Pages 0..15  (0x08000000 .. 0x08007FFF, 32 KB)  : Bootloader (WRP protected via WRP1AR)
 *   Page  16     (0x08008000 .. 0x080087FF,  2 KB)  : BootConfigV1 (explicit dev-mode toggle)
 *   Page  17     (0x08008800 .. 0x080089FF, 512 B)  : AppHeaderV1 (target, bounds, SHA-256, Ed25519)
 *   Pages 17..62 (0x08008A00 .. 0x0801F7FF, 91.5 KB): Application binary (SCB->VTOR = 0x08008A00)
 *   Page  63     (0x0801F800 .. 0x0801FFFF,  2 KB)  : AppCommitTrailerV1 (written LAST after readback verify)
 *
 * Note: RDP remains Level 0 (0xAA) by default for open-source inspection and debugging.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>
#include <stddef.h>

namespace MagSense {
namespace Boot {

inline constexpr uint32_t kFlashBaseAddr      = 0x08000000UL;
inline constexpr uint32_t kFlashPageSize      = 0x00000800UL; ///< 2048 bytes (STM32G4 Category 2 single-bank)
inline constexpr uint32_t kFlashTotalPages    = 64u;
inline constexpr uint32_t kFlashTotalBytes    = kFlashPageSize * kFlashTotalPages;

inline constexpr uint32_t kBootloaderPages    = 16u;
inline constexpr uint32_t kBootloaderSize     = kBootloaderPages * kFlashPageSize; ///< 0x8000 (32 KB)
inline constexpr uint8_t  kBootWrpStartPage   = 0u;
inline constexpr uint8_t  kBootWrpEndPage     = 15u; ///< Pages 0..15 write-protected in WRP1AR

inline constexpr uint32_t kBootConfigPage     = 16u;
inline constexpr uint32_t kBootConfigAddr     = kFlashBaseAddr + (kBootConfigPage * kFlashPageSize); ///< 0x08008000

inline constexpr uint32_t kAppFirstPage       = 17u;
inline constexpr uint32_t kAppHeaderAddr      = kFlashBaseAddr + (kAppFirstPage * kFlashPageSize); ///< 0x08008800
inline constexpr uint32_t kAppHeaderSize      = 512u; ///< Exact 0x200 so VTOR is 512-byte aligned
inline constexpr uint32_t kAppVectorAddr      = kAppHeaderAddr + kAppHeaderSize; ///< 0x08008A00

inline constexpr uint32_t kCommitTrailerPage  = 63u;
inline constexpr uint32_t kAppCommitAddr      = kFlashBaseAddr + (kCommitTrailerPage * kFlashPageSize); ///< 0x0801F800
inline constexpr uint32_t kAppMaxSize         = kAppCommitAddr - kAppVectorAddr; ///< 93,696 bytes (91.5 KB)
inline constexpr uint32_t kAppMinSize         = 256u;

inline constexpr uint16_t kExpectedMcuDevId   = 0x0468u; ///< STM32G431/G441 (DBGMCU_IDCODE DEV_ID)
inline constexpr uint16_t kExpectedBoardId    = 0x0200u; ///< Megnito Rev 2.0

inline constexpr uint32_t kAppHeaderMagic     = 0x4D474657UL; ///< "MGFW"
inline constexpr uint16_t kAppHeaderVersion   = 1u;
inline constexpr uint32_t kCommitTrailerMagic = 0x4D475343UL; ///< "MGSC"
inline constexpr uint32_t kBootConfigMagic    = 0x4D474243UL; ///< "MGBC"
inline constexpr uint32_t kBootConfigVersion  = 1u;
inline constexpr uint32_t kBootRequestMagic   = 0x4D474254UL; ///< "MGBT" in TAMP->BKP0R

namespace ImageFlag {
    inline constexpr uint16_t kOfficialSigned = (1u << 0u);
    inline constexpr uint16_t kCustomDevBuild = (1u << 1u);
}

#pragma pack(push, 1)
struct AppHeaderV1 {
    uint32_t magic;            ///< [0..3]   kAppHeaderMagic
    uint16_t headerVersion;    ///< [4..5]   kAppHeaderVersion (1)
    uint16_t mcuDeviceId;      ///< [6..7]   0x0468 (STM32G431)
    uint16_t boardId;          ///< [8..9]   0x0200 (Megnito Rev 2.0)
    uint16_t flags;            ///< [10..11] ImageFlag bits
    uint16_t fwMajor;          ///< [12..13]
    uint16_t fwMinor;          ///< [14..15]
    uint16_t fwPatch;          ///< [16..17]
    uint16_t reserved0;        ///< [18..19] 0
    uint32_t loadAddress;      ///< [20..23] Must equal kAppVectorAddr (0x08008A00)
    uint32_t imageSize;        ///< [24..27] Byte length of raw firmware binary
    uint32_t buildTimestamp;   ///< [28..31] Unix epoch seconds
    uint8_t  sha256[32];       ///< [32..63] SHA-256 digest of raw firmware bytes [0..imageSize)
    uint8_t  signature[64];    ///< [64..127] Ed25519 signature over bytes [0..63]
    uint8_t  reserved[380];    ///< [128..507] Zero-padded reserved bytes
    uint32_t headerCrc32;      ///< [508..511] Standard Ethernet CRC-32 over bytes [0..507]
};

struct AppCommitTrailerV1 {
    uint32_t magic;            ///< kCommitTrailerMagic
    uint32_t imageSize;        ///< Matches AppHeaderV1.imageSize
    uint32_t commitFlags;      ///< bit 0 = official signature verified, bit 1 = dev-mode accepted
    uint32_t reserved;         ///< 0
    uint8_t  sha256[32];       ///< Matches AppHeaderV1.sha256
    uint32_t trailerCrc32;     ///< Standard CRC-32 over first 48 bytes
    uint8_t  padding[12];      ///< Align to 64 bytes (8 Flash doublewords)
};

struct BootConfigV1 {
    uint32_t magic;            ///< kBootConfigMagic
    uint32_t version;          ///< kBootConfigVersion
    uint32_t devModeEnabled;   ///< 0 = strict signed releases only, 1 = user-enabled Dev Mode
    uint32_t reserved[4];      ///< 0
    uint32_t configCrc32;      ///< Standard CRC-32 over bytes [0..27]
};
#pragma pack(pop)

static_assert(sizeof(AppHeaderV1) == 512u, "AppHeaderV1 must be 512 bytes");
static_assert(sizeof(AppCommitTrailerV1) == 64u, "AppCommitTrailerV1 must be 64 bytes");
static_assert(sizeof(BootConfigV1) == 32u, "BootConfigV1 must be 32 bytes");
static_assert((kAppVectorAddr & 0x1FFUL) == 0UL, "VTOR must be 512-byte aligned");

} // namespace Boot
} // namespace MagSense
