/**
 * @file main.cpp
 * @brief MagSense Rev 2.0 (STM32G431CB) Open-Source Secure USB CDC Bootloader.
 *
 * Security & Open-Source Guarantees:
 *   1. Readout Protection stays at RDP Level 0 (0xAA) by default.
 *   2. Bootloader lives in Pages 0..15 (0x08000000..0x08007FFF) protected via WRP1AR.
 *   3. Full-flash SHA-256 verification before commit AND on every cold boot.
 *   4. RFC 8032 Ed25519 signature verification against kOfficialEd25519PubKey,
 *      with explicit physically confirmed user Development Mode (via S1 / PB10).
 *   5. Non-bricking updates: AppCommitTrailerV1 on Page 63 erased first & written last.
 *   6. USB CDC update protocol lives strictly in this separate bootloader.
 */

#include <Arduino.h>
#include <string.h>

#include "boot/BootloaderShared.h"
#include "bsp/BoardConfig.h"
#include "crypto_verify.h"
#include "boot_pubkey.h"

#if defined(STM32G4xx)
#include "stm32g4xx_hal.h"
#endif

namespace {

using namespace MagSense::Boot;

// Direct register GPIO helpers avoid pulling STM32duino PinMap tables into the 32 KB bootloader
inline void gpioInitGpioOut(GPIO_TypeDef* port, uint16_t pinMask, bool initialHigh) {
    GPIO_InitTypeDef g = {};
    g.Pin   = pinMask;
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &g);
    HAL_GPIO_WritePin(port, pinMask, initialHigh ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

inline void gpioInitGpioIn(GPIO_TypeDef* port, uint16_t pinMask) {
    GPIO_InitTypeDef g = {};
    g.Pin   = pinMask;
    g.Mode  = GPIO_MODE_INPUT;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &g);
}

inline bool isS1ButtonPressed() {
    return (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_10) == GPIO_PIN_RESET);
}

inline void pulseUsbDpLow(uint32_t ms) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    gpioInitGpioOut(GPIOA, GPIO_PIN_12, false);
    delay(ms);
    gpioInitGpioIn(GPIOA, GPIO_PIN_12);
}

bool parseU32Dec(const char* s, const char** endOut, uint32_t* valOut) {
    if (!s || *s < '0' || *s > '9') return false;
    uint32_t v = 0u;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + static_cast<uint32_t>(*s - '0');
        ++s;
    }
    *endOut = s;
    *valOut = v;
    return true;
}

bool parseU32Hex(const char* s, const char** endOut, uint32_t* valOut) {
    if (!s) return false;
    uint32_t v = 0u;
    int digits = 0;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) {
        uint32_t d = 0u;
        if (*s <= '9') d = static_cast<uint32_t>(*s - '0');
        else if (*s <= 'F') d = static_cast<uint32_t>(*s - 'A' + 10);
        else d = static_cast<uint32_t>(*s - 'a' + 10);
        v = (v << 4u) | d;
        ++s;
        ++digits;
    }
    if (digits == 0) return false;
    *endOut = s;
    *valOut = v;
    return true;
}

bool parseWriteArgs(const char* s, uint32_t* offOut, uint32_t* lenOut, uint32_t* crcOut) {
    const char* p = s;
    if (!parseU32Dec(p, &p, offOut) || *p != ' ') return false;
    ++p;
    if (!parseU32Dec(p, &p, lenOut) || *p != ' ') return false;
    ++p;
    if (!parseU32Hex(p, &p, crcOut)) return false;
    return (*p == '\0');
}

enum class AppStatus : uint8_t {
    ValidOfficialSigned = 0u,
    ValidDevUnsigned    = 1u,
    NoHeaderOrTrailer   = 2u,
    BadMetadata         = 3u,
    BadSha256           = 4u,
    SignatureRequired   = 5u,
    BadVectors          = 6u,
};

// ---------------------------------------------------------------------------
// Hardware Option Byte Helpers (RDP0 + Megnito Flash Boot + Bootloader WRP)
// ---------------------------------------------------------------------------

void ensureFlashBootAndRdp0() {
#if defined(STM32G4xx)
    const uint32_t optr = FLASH->OPTR;
    const bool swBoot0PinMode = (optr & FLASH_OPTR_nSWBOOT0) != 0U;
    const bool boot0Cleared   = (optr & FLASH_OPTR_nBOOT0) == 0U;
    const bool boot1Cleared   = (optr & FLASH_OPTR_nBOOT1) == 0U;
    if (!swBoot0PinMode && !boot0Cleared && !boot1Cleared) {
        return;
    }
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (HAL_FLASH_Unlock() == HAL_OK) {
        if (HAL_FLASH_OB_Unlock() == HAL_OK) {
            FLASH_OBProgramInitTypeDef ob = {};
            ob.OptionType = OPTIONBYTE_USER;
            ob.USERType   = OB_USER_nSWBOOT0 | OB_USER_nBOOT0 | OB_USER_nBOOT1;
            ob.USERConfig = OB_BOOT0_FROM_OB | OB_nBOOT0_SET | OB_BOOT1_SYSTEM;
            if (HAL_FLASHEx_OBProgram(&ob) == HAL_OK) {
                HAL_FLASH_OB_Launch();
            }
            HAL_FLASH_OB_Lock();
        }
        HAL_FLASH_Lock();
    }
#endif
}

bool isBootWrpLocked() {
#if defined(STM32G4xx)
    const uint32_t wrp = FLASH->WRP1AR;
    // STM32G431 (Cat.2, 64 pages) uses 6-bit page indices [5:0] and [21:16]; bits 6/22 read 1
    const uint8_t startP = static_cast<uint8_t>(wrp & 0x3Fu);
    const uint8_t endP   = static_cast<uint8_t>((wrp >> 16u) & 0x3Fu);
    return (startP <= kBootWrpStartPage) && (endP >= kBootWrpEndPage);
#else
    return false;
#endif
}

uint8_t readRdpLevel() {
#if defined(STM32G4xx)
    const uint32_t rdp = (FLASH->OPTR & FLASH_OPTR_RDP_Msk);
    if (rdp == OB_RDP_LEVEL_0) return 0u;
    if (rdp == OB_RDP_LEVEL_2) return 2u;
    return 1u;
#else
    return 0u;
#endif
}

bool lockBootloaderWrpAndLaunch() {
#if defined(STM32G4xx)
    if (isBootWrpLocked()) return true;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (HAL_FLASH_Unlock() != HAL_OK) return false;
    if (HAL_FLASH_OB_Unlock() != HAL_OK) {
        HAL_FLASH_Lock();
        return false;
    }
    FLASH_OBProgramInitTypeDef ob = {};
    ob.OptionType     = OPTIONBYTE_WRP;
    ob.WRPArea        = OB_WRPAREA_BANK1_AREAA;
    ob.WRPStartOffset = kBootWrpStartPage;
    ob.WRPEndOffset   = kBootWrpEndPage;
    const bool ok = (HAL_FLASHEx_OBProgram(&ob) == HAL_OK);
    if (ok) {
        HAL_FLASH_OB_Launch(); // Does not return on success
    }
    HAL_FLASH_OB_Lock();
    HAL_FLASH_Lock();
    return ok;
#else
    return false;
#endif
}

uint16_t readMcuDeviceId() {
#if defined(STM32G4xx)
    return static_cast<uint16_t>(DBGMCU->IDCODE & 0x0FFFu);
#else
    return kExpectedMcuDevId;
#endif
}

// ---------------------------------------------------------------------------
// Flash Erase / Doubleword Write with Strict Boundary Guardrails
// ---------------------------------------------------------------------------

bool eraseFlashPageSafe(uint32_t pageIdx) {
    // HARD BOUNDARY: Bootloader never erases pages 0..15 or beyond 63
    if (pageIdx < kBootConfigPage || pageIdx >= kFlashTotalPages) {
        return false;
    }
#if defined(STM32G4xx)
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (HAL_FLASH_Unlock() != HAL_OK) return false;
    FLASH_EraseInitTypeDef erase = {};
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.Banks     = FLASH_BANK_1;
    erase.Page      = pageIdx;
    erase.NbPages   = 1u;
    uint32_t pageErr = 0u;
    const HAL_StatusTypeDef st = HAL_FLASHEx_Erase(&erase, &pageErr);
    HAL_FLASH_Lock();
    return (st == HAL_OK) && (pageErr == 0xFFFFFFFFUL);
#else
    return false;
#endif
}

bool programFlashBufferSafe(uint32_t dstAddr, const uint8_t* src, size_t len) {
    // Allow writes ONLY to Page 16 (BootConfig) or Pages 17..63 (Header + App + CommitTrailer)
    if (dstAddr < kBootConfigAddr || (dstAddr + len) > (kFlashBaseAddr + kFlashTotalBytes)) {
        return false;
    }
    if ((dstAddr & 0x07UL) != 0UL) {
        return false;
    }
#if defined(STM32G4xx)
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (HAL_FLASH_Unlock() != HAL_OK) return false;

    bool ok = true;
    size_t offset = 0u;
    while (offset < len) {
        uint8_t chunk[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu};
        const size_t n = ((len - offset) >= 8u) ? 8u : (len - offset);
        memcpy(chunk, src + offset, n);
        uint64_t dw = 0u;
        memcpy(&dw, chunk, sizeof(dw));
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, dstAddr + offset, dw) != HAL_OK) {
            ok = false;
            break;
        }
        offset += 8u;
    }
    HAL_FLASH_Lock();
    return ok;
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------
// Persistent BootConfig (Dev Mode)
// ---------------------------------------------------------------------------

bool readDevModeEnabled() {
    const auto* cfg = reinterpret_cast<const BootConfigV1*>(kBootConfigAddr);
    if (cfg->magic != kBootConfigMagic || cfg->version != kBootConfigVersion) {
        return false;
    }
    const uint32_t crc = mag_crc32(cfg, offsetof(BootConfigV1, configCrc32), 0u);
    if (crc != cfg->configCrc32) {
        return false;
    }
    return (cfg->devModeEnabled != 0u);
}

bool writeDevModeEnabled(bool enable) {
    BootConfigV1 cfg = {};
    cfg.magic          = kBootConfigMagic;
    cfg.version        = kBootConfigVersion;
    cfg.devModeEnabled = enable ? 1u : 0u;
    cfg.configCrc32    = mag_crc32(&cfg, offsetof(BootConfigV1, configCrc32), 0u);

    if (!eraseFlashPageSafe(kBootConfigPage)) {
        return false;
    }
    return programFlashBufferSafe(kBootConfigAddr, reinterpret_cast<const uint8_t*>(&cfg), sizeof(cfg));
}

// ---------------------------------------------------------------------------
// Header, Metadata, Boundary, Vector Table, SHA-256 & Ed25519 Validation
// ---------------------------------------------------------------------------

bool validateHeaderMetadata(const AppHeaderV1& hdr, uint16_t actualMcuId) {
    if (hdr.magic != kAppHeaderMagic || hdr.headerVersion != kAppHeaderVersion) {
        return false;
    }
    const uint32_t calcCrc = mag_crc32(&hdr, offsetof(AppHeaderV1, headerCrc32), 0u);
    if (calcCrc != hdr.headerCrc32) {
        return false;
    }
    if (hdr.mcuDeviceId != actualMcuId || hdr.boardId != kExpectedBoardId) {
        return false;
    }
    if (hdr.loadAddress != kAppVectorAddr) {
        return false;
    }
    if (hdr.imageSize < kAppMinSize || hdr.imageSize > kAppMaxSize) {
        return false;
    }
    return true;
}

bool validateAppVectorsInFlash(uint32_t imageSize) {
    const uint32_t sp    = *reinterpret_cast<const volatile uint32_t*>(kAppVectorAddr);
    const uint32_t reset = *reinterpret_cast<const volatile uint32_t*>(kAppVectorAddr + 4u);
    if (sp < 0x20000400UL || sp > 0x20008000UL || (sp & 0x03UL) != 0UL) {
        return false;
    }
    const uint32_t resetThumb = reset & ~1UL;
    if ((reset & 1UL) == 0UL || resetThumb < kAppVectorAddr ||
        resetThumb >= (kAppVectorAddr + imageSize)) {
        return false;
    }
    return true;
}

AppStatus validateInstalledApp() {
    const auto* hdr     = reinterpret_cast<const AppHeaderV1*>(kAppHeaderAddr);
    const auto* trailer = reinterpret_cast<const AppCommitTrailerV1*>(kAppCommitAddr);

    if (hdr->magic != kAppHeaderMagic || trailer->magic != kCommitTrailerMagic) {
        return AppStatus::NoHeaderOrTrailer;
    }

    const uint32_t trCrc = mag_crc32(trailer, offsetof(AppCommitTrailerV1, trailerCrc32), 0u);
    if (trCrc != trailer->trailerCrc32) {
        return AppStatus::NoHeaderOrTrailer;
    }

    if (!validateHeaderMetadata(*hdr, readMcuDeviceId())) {
        return AppStatus::BadMetadata;
    }
    if (trailer->imageSize != hdr->imageSize || memcmp(trailer->sha256, hdr->sha256, 32u) != 0) {
        return AppStatus::NoHeaderOrTrailer;
    }
    if (!validateAppVectorsInFlash(hdr->imageSize)) {
        return AppStatus::BadVectors;
    }

    uint8_t calcSha[32] = {};
    mag_sha256_oneshot(reinterpret_cast<const uint8_t*>(kAppVectorAddr), hdr->imageSize, calcSha);
    if (memcmp(calcSha, hdr->sha256, 32u) != 0) {
        return AppStatus::BadSha256;
    }

    // Signed message is bytes [0..63] of AppHeaderV1 (magic, targets, version, size, sha256)
    const int sigOk = mag_ed25519_verify(
        hdr->signature, reinterpret_cast<const uint8_t*>(hdr), 64u, kOfficialEd25519PubKey);
    if (sigOk == 0) {
        return AppStatus::ValidOfficialSigned;
    }
    if (readDevModeEnabled()) {
        return AppStatus::ValidDevUnsigned;
    }
    return AppStatus::SignatureRequired;
}

bool isAppStatusBootable(AppStatus st) {
    return (st == AppStatus::ValidOfficialSigned) || (st == AppStatus::ValidDevUnsigned);
}

const char* appStatusName(AppStatus st) {
    switch (st) {
        case AppStatus::ValidOfficialSigned: return "VALID_SIGNED";
        case AppStatus::ValidDevUnsigned:    return "VALID_DEVMODE";
        case AppStatus::NoHeaderOrTrailer:   return "UNCOMMITTED";
        case AppStatus::BadMetadata:         return "BAD_METADATA";
        case AppStatus::BadSha256:           return "BAD_SHA256";
        case AppStatus::SignatureRequired:   return "SIG_REQUIRED";
        case AppStatus::BadVectors:          return "BAD_VECTORS";
    }
    return "UNKNOWN";
}

// ---------------------------------------------------------------------------
// Jump to Application (Resets SysTick/NVIC/RCC so App starts cleanly)
// ---------------------------------------------------------------------------

void jumpToApplication() {
    const uint32_t appSp    = *reinterpret_cast<const volatile uint32_t*>(kAppVectorAddr);
    const uint32_t appReset = *reinterpret_cast<const volatile uint32_t*>(kAppVectorAddr + 4u);

    SysTick->CTRL = 0u;
    SysTick->LOAD = 0u;
    SysTick->VAL  = 0u;

    __disable_irq();
    for (uint32_t i = 0u; i < 8u; ++i) {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }

    HAL_RCC_DeInit();
    HAL_DeInit();

    SCB->VTOR = kAppVectorAddr;
    __DSB();
    __ISB();

    __set_CONTROL(0u);
    __set_MSP(appSp);
    __enable_irq();

    using EntryFn = void (*)(void);
    EntryFn entry = reinterpret_cast<EntryFn>(appReset);
    entry();
    while (true) {}
}

// ---------------------------------------------------------------------------
// Lightweight Bootloader LED Feedback (D2 PB3, D3 PB4, WS2812B PB1 via TIM3)
// ---------------------------------------------------------------------------

void sendBootWs2812(uint8_t r, uint8_t g, uint8_t b) {
#if defined(STM32G4xx)
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {};
    gpio.Pin   = GPIO_PIN_0 | GPIO_PIN_1;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOB, &gpio);

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    const uint32_t cyclesPerUs = SystemCoreClock / 1'000'000UL;
    const uint32_t t0h = (cyclesPerUs * 250UL) / 1000UL;
    const uint32_t t0l = (cyclesPerUs * 1000UL) / 1000UL;
    const uint32_t t1h = (cyclesPerUs * 850UL) / 1000UL;
    const uint32_t t1l = (cyclesPerUs * 400UL) / 1000UL;

    const uint32_t setMask = GPIO_PIN_0 | GPIO_PIN_1;
    const uint32_t clrMask = setMask << 16u;
    GPIOB->BSRR = clrMask;
    const uint32_t rstPre = DWT->CYCCNT;
    while ((DWT->CYCCNT - rstPre) < (cyclesPerUs * 320UL)) {}

    const uint32_t grb = (static_cast<uint32_t>(g) << 16u) |
                         (static_cast<uint32_t>(r) << 8u)  |
                         static_cast<uint32_t>(b);

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for (int i = 23; i >= 0; --i) {
        const bool isOne = ((grb & (1UL << i)) != 0u);
        const uint32_t hiCyc = isOne ? t1h : t0h;
        const uint32_t loCyc = isOne ? t1l : t0l;
        const uint32_t tEdge = DWT->CYCCNT;
        GPIOB->BSRR = setMask;
        while ((DWT->CYCCNT - tEdge) < hiCyc) {}
        const uint32_t tFall = DWT->CYCCNT;
        GPIOB->BSRR = clrMask;
        while ((DWT->CYCCNT - tFall) < loCyc) {}
    }
    if (primask == 0u) {
        __enable_irq();
    }
    const uint32_t rstPost = DWT->CYCCNT;
    while ((DWT->CYCCNT - rstPost) < (cyclesPerUs * 120UL)) {}
#else
    (void)r; (void)g; (void)b;
#endif
}

// ---------------------------------------------------------------------------
// USB CDC Firmware Update State Machine
// ---------------------------------------------------------------------------

enum class RxState : uint8_t {
    CommandLine = 0u,
    HeaderBytes = 1u,
    ChunkBytes  = 2u,
};

struct UpdateSession {
    RxState     rxState{RxState::CommandLine};
    bool        sessionActive{false};
    AppHeaderV1 pendingHeader{};
    uint32_t    bytesWritten{0u};
    uint32_t    rxOffset{0u};
    uint32_t    chunkOffset{0u};
    uint32_t    chunkLen{0u};
    uint32_t    chunkCrc{0u};
    uint32_t    lastByteMs{0u};
    char        lineBuf[128]{};
    size_t      lineLen{0u};
    uint8_t     hdrBuf[sizeof(AppHeaderV1)]{};
    uint8_t     chunkBuf[1024]{};
};

UpdateSession gSession;
bool          gBtnHoldHandled = false;
uint32_t      gBtnPressStartMs = 0u;
bool          gBtnPrev = false;
uint32_t      gLastLedMs = 0u;
bool          gLedPhase = false;

void rebootCleanToCheck() {
    Serial.flush();
    delay(35);
    pulseUsbDpLow(15u);
    NVIC_SystemReset();
}

void printBootInfo() {
    const AppStatus st = validateInstalledApp();
    Serial.print("OK MGBOOT v1.0 MCU=0x");
    Serial.print(readMcuDeviceId(), HEX);
    Serial.print(" BOARD=0x");
    Serial.print(kExpectedBoardId, HEX);
    Serial.print(" WRP=");
    Serial.print(isBootWrpLocked() ? "LOCKED" : "UNLOCKED");
    Serial.print(" RDP=");
    Serial.print(readRdpLevel());
    Serial.print(" DEVMODE=");
    Serial.print(readDevModeEnabled() ? "1" : "0");
    Serial.print(" APP=");
    Serial.print(appStatusName(st));
    Serial.print(" APP_MAX=");
    Serial.println(kAppMaxSize);
}

void handleBeginHeaderComplete() {
    memcpy(&gSession.pendingHeader, gSession.hdrBuf, sizeof(AppHeaderV1));
    gSession.sessionActive = false;

    if (!validateHeaderMetadata(gSession.pendingHeader, readMcuDeviceId())) {
        Serial.println("ERR BAD_HEADER_OR_TARGET");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    // Verify official signature BEFORE erasing old working firmware unless Dev Mode is enabled!
    const bool sigValid = (mag_ed25519_verify(
        gSession.pendingHeader.signature,
        reinterpret_cast<const uint8_t*>(&gSession.pendingHeader),
        64u,
        kOfficialEd25519PubKey) == 0);
    if (!sigValid && !readDevModeEnabled()) {
        Serial.println("ERR SIG_REQUIRED");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    // 1. Erase Commit Trailer (Page 63) FIRST so interrupted updates cannot boot half-flashed code
    if (!eraseFlashPageSafe(kCommitTrailerPage)) {
        Serial.println("ERR ERASE_TRAILER");
        return;
    }

    // 2. Erase Page 17..lastAppPage strictly within [kAppFirstPage .. kCommitTrailerPage - 1]
    const uint32_t totalBytesFromHeaderPage = kAppHeaderSize + gSession.pendingHeader.imageSize;
    const uint32_t pagesNeeded = (totalBytesFromHeaderPage + kFlashPageSize - 1u) / kFlashPageSize;
    for (uint32_t p = 0u; p < pagesNeeded; ++p) {
        const uint32_t pageIdx = kAppFirstPage + p;
        if (pageIdx >= kCommitTrailerPage || !eraseFlashPageSafe(pageIdx)) {
            Serial.println("ERR ERASE_APP");
            return;
        }
    }

    gSession.sessionActive = true;
    gSession.bytesWritten  = 0u;
    sendBootWs2812(0u, 36u, 44u);
    Serial.print("OK READY ");
    Serial.println(pagesNeeded);
}

void handleChunkComplete() {
    const uint32_t calcCrc = mag_crc32(gSession.chunkBuf, gSession.chunkLen, 0u);
    if (calcCrc != gSession.chunkCrc) {
        Serial.println("ERR CHUNK_CRC");
        sendBootWs2812(48u, 16u, 0u);
        return;
    }
    if (!gSession.sessionActive || gSession.chunkOffset != gSession.bytesWritten ||
        (gSession.chunkOffset + gSession.chunkLen) > gSession.pendingHeader.imageSize) {
        Serial.println("ERR CHUNK_BOUNDS");
        return;
    }

    const uint32_t dstAddr = kAppVectorAddr + gSession.chunkOffset;
    if (!programFlashBufferSafe(dstAddr, gSession.chunkBuf, gSession.chunkLen)) {
        Serial.println("ERR FLASH_WRITE");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    gSession.bytesWritten += gSession.chunkLen;
    Serial.print("OK ");
    Serial.println(gSession.bytesWritten);
}

void handleCommitCommand() {
    if (!gSession.sessionActive || gSession.bytesWritten != gSession.pendingHeader.imageSize) {
        Serial.println("ERR INCOMPLETE_IMAGE");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    if (!validateAppVectorsInFlash(gSession.pendingHeader.imageSize)) {
        Serial.println("ERR BAD_VECTORS");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    uint8_t flashSha[32] = {};
    mag_sha256_oneshot(reinterpret_cast<const uint8_t*>(kAppVectorAddr),
                       gSession.pendingHeader.imageSize, flashSha);
    if (memcmp(flashSha, gSession.pendingHeader.sha256, 32u) != 0) {
        Serial.println("ERR SHA256_MISMATCH");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    const bool sigValid = (mag_ed25519_verify(
        gSession.pendingHeader.signature,
        reinterpret_cast<const uint8_t*>(&gSession.pendingHeader),
        64u,
        kOfficialEd25519PubKey) == 0);
    if (!sigValid && !readDevModeEnabled()) {
        Serial.println("ERR SIG_REQUIRED");
        sendBootWs2812(48u, 0u, 0u);
        return;
    }

    // Write AppHeaderV1 (0x08008800) then AppCommitTrailerV1 (0x0801F800) LAST!
    if (!programFlashBufferSafe(kAppHeaderAddr,
                                reinterpret_cast<const uint8_t*>(&gSession.pendingHeader),
                                sizeof(AppHeaderV1))) {
        Serial.println("ERR WRITE_HEADER");
        return;
    }

    AppCommitTrailerV1 trailer = {};
    trailer.magic       = kCommitTrailerMagic;
    trailer.imageSize   = gSession.pendingHeader.imageSize;
    trailer.commitFlags = sigValid ? 1u : 2u;
    memcpy(trailer.sha256, gSession.pendingHeader.sha256, 32u);
    trailer.trailerCrc32 = mag_crc32(&trailer, offsetof(AppCommitTrailerV1, trailerCrc32), 0u);

    if (!programFlashBufferSafe(kAppCommitAddr,
                                reinterpret_cast<const uint8_t*>(&trailer),
                                sizeof(AppCommitTrailerV1))) {
        Serial.println("ERR WRITE_TRAILER");
        return;
    }

    gSession.sessionActive = false;
    sendBootWs2812(0u, 48u, 8u);
    Serial.print("OK COMMITTED ");
    for (int i = 0; i < 4; ++i) {
        if (flashSha[i] < 16u) Serial.print('0');
        Serial.print(flashSha[i], HEX);
    }
    Serial.println();
}

void processCommandLine(const char* cmd) {
    if (strcmp(cmd, "INFO") == 0) {
        printBootInfo();
    } else if (strcmp(cmd, "BEGIN") == 0) {
        gSession.rxState    = RxState::HeaderBytes;
        gSession.rxOffset   = 0u;
        gSession.lastByteMs = millis();
        Serial.println("OK SEND_HDR");
    } else if (strncmp(cmd, "WRITE ", 6) == 0) {
        uint32_t off = 0, len = 0, crc = 0;
        if (!parseWriteArgs(cmd + 6, &off, &len, &crc) ||
            len == 0u || len > sizeof(gSession.chunkBuf)) {
            Serial.println("ERR BAD_WRITE_ARGS");
            return;
        }
        if (len != gSession.pendingHeader.imageSize - gSession.bytesWritten && (len % 8u) != 0u) {
            Serial.println("ERR ALIGN_8");
            return;
        }
        gSession.chunkOffset = off;
        gSession.chunkLen    = len;
        gSession.chunkCrc    = crc;
        gSession.rxOffset    = 0u;
        gSession.rxState     = RxState::ChunkBytes;
        gSession.lastByteMs  = millis();
        Serial.println("OK SEND_DATA");
    } else if (strcmp(cmd, "COMMIT") == 0) {
        handleCommitCommand();
    } else if (strcmp(cmd, "DEVMODE 0") == 0) {
        Serial.println(writeDevModeEnabled(false) ? "OK DEVMODE 0" : "ERR FLASH_CFG");
    } else if (strcmp(cmd, "DEVMODE 1") == 0) {
        if (!isS1ButtonPressed()) {
            Serial.println("ERR HOLD_S1_BUTTON");
            return;
        }
        Serial.println(writeDevModeEnabled(true) ? "OK DEVMODE 1" : "ERR FLASH_CFG");
    } else if (strcmp(cmd, "LOCKWRP") == 0) {
        Serial.println("OK LOCKING_WRP");
        Serial.flush();
        delay(25);
        if (!lockBootloaderWrpAndLaunch()) {
            Serial.println("ERR WRP_LOCK");
        }
    } else if (strcmp(cmd, "BOOT") == 0) {
        const AppStatus st = validateInstalledApp();
        if (!isAppStatusBootable(st)) {
            Serial.print("ERR NO_BOOTABLE_APP ");
            Serial.println(appStatusName(st));
            return;
        }
        Serial.println("OK BOOTING");
        rebootCleanToCheck();
    } else if (cmd[0] != '\0') {
        Serial.println("ERR UNKNOWN_CMD");
    }
}

} // namespace

void setup() {
    ensureFlashBootAndRdp0();

    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpioInitGpioIn(GPIOB, GPIO_PIN_10); // External 10k pull-up on PB10
    gpioInitGpioOut(GPIOB, GPIO_PIN_3 | GPIO_PIN_4, false);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3, GPIO_PIN_SET);

    // Check explicit bootloader request mailbox (TAMP->BKP0R)
    __HAL_RCC_PWR_CLK_ENABLE();
    PWR->CR1 |= PWR_CR1_DBP;
    __HAL_RCC_RTCAPB_CLK_ENABLE();
    bool stayInBootloader = (TAMP->BKP0R == kBootRequestMagic);
    TAMP->BKP0R = 0u;

    // Check tactile button S1 (PB10) held LOW at reset (>= 80 ms debounce)
    if (!stayInBootloader && isS1ButtonPressed()) {
        delay(80);
        if (isS1ButtonPressed()) {
            stayInBootloader = true;
        }
    }

    if (!stayInBootloader) {
        const AppStatus st = validateInstalledApp();
        if (isAppStatusBootable(st)) {
            jumpToApplication();
        }
    }

    // Enter USB CDC Bootloader Mode
    pulseUsbDpLow(10u);

    Serial.begin(115200);
    delay(40);
    sendBootWs2812(readDevModeEnabled() ? 42u : 28u, readDevModeEnabled() ? 22u : 0u, readDevModeEnabled() ? 0u : 46u);
}

void loop() {
    const uint32_t nowMs = millis();

    // Physical S1 long hold (5 seconds) inside bootloader toggles Development Mode
    const bool pressed = isS1ButtonPressed();
    if (pressed && !gBtnPrev) {
        gBtnPressStartMs = nowMs;
        gBtnHoldHandled  = false;
    } else if (pressed && gBtnPrev && !gBtnHoldHandled && (nowMs - gBtnPressStartMs) >= 5000u) {
        gBtnHoldHandled = true;
        const bool nextDev = !readDevModeEnabled();
        if (writeDevModeEnabled(nextDev)) {
            Serial.print("[BOOT-BTN] DEVMODE=");
            Serial.println(nextDev ? "1" : "0");
            sendBootWs2812(nextDev ? 42u : 28u, nextDev ? 22u : 0u, nextDev ? 0u : 46u);
        }
    }
    gBtnPrev = pressed;

    // Abort stalled binary transfers cleanly after 3000 ms so host reconnect always recovers
    if (gSession.rxState != RxState::CommandLine && (nowMs - gSession.lastByteMs) > 3000u) {
        gSession.rxState = RxState::CommandLine;
        Serial.println("ERR RX_TIMEOUT");
    }

    while (Serial.available() > 0) {
        const uint8_t b = static_cast<uint8_t>(Serial.read());
        gSession.lastByteMs = nowMs;
        if (gSession.rxState == RxState::CommandLine) {
            if (b == '\n' || b == '\r') {
                gSession.lineBuf[gSession.lineLen] = '\0';
                gSession.lineLen = 0u;
                processCommandLine(gSession.lineBuf);
            } else if (gSession.lineLen + 1u < sizeof(gSession.lineBuf)) {
                gSession.lineBuf[gSession.lineLen++] = static_cast<char>(b);
            }
        } else if (gSession.rxState == RxState::HeaderBytes) {
            gSession.hdrBuf[gSession.rxOffset++] = b;
            if (gSession.rxOffset == sizeof(AppHeaderV1)) {
                gSession.rxState = RxState::CommandLine;
                handleBeginHeaderComplete();
            }
        } else if (gSession.rxState == RxState::ChunkBytes) {
            gSession.chunkBuf[gSession.rxOffset++] = b;
            if (gSession.rxOffset == gSession.chunkLen) {
                gSession.rxState = RxState::CommandLine;
                handleChunkComplete();
            }
        }
    }

    // Visual bootloader heartbeat on D2/D3 (250 ms alternating)
    if ((nowMs - gLastLedMs) >= 250u) {
        gLastLedMs = nowMs;
        gLedPhase = !gLedPhase;
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3, gLedPhase ? GPIO_PIN_SET : GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, gLedPhase ? GPIO_PIN_RESET : GPIO_PIN_SET);
    }
}
