/**
 * @file FdcanBus.cpp
 * @brief FDCAN1 peripheral & TLT9251VLE transceiver implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/can/FdcanBus.h"

namespace MagSense {
namespace Drivers {

FdcanBus::FdcanBus(uint32_t rxPin, uint32_t txPin, uint32_t stbPin)
    : m_rxPin(rxPin)
    , m_txPin(txPin)
    , m_stbPin(stbPin)
{}

void FdcanBus::setStandby(bool standby) {
    m_standby = standby;
    // TLT9251VLE datasheet §4.3: STB HIGH = Stand-by mode, LOW = Normal mode
    digitalWrite(m_stbPin, standby ? HIGH : LOW);
}

bool FdcanBus::begin(bool normalMode) {
    pinMode(m_stbPin, OUTPUT);
    setStandby(!normalMode);

#if defined(STM32G4xx) && defined(HAL_FDCAN_MODULE_ENABLED)
    __HAL_RCC_FDCAN_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {};
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_9;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF9_FDCAN1;
    HAL_GPIO_Init(GPIOB, &gpio);

    // Assuming PCLK1 = 170 MHz -> Prescaler = 17 -> 10 MHz time quantum clock
    // Nominal 500 kbps = 10 MHz / (1 + 15 + 4) = 500,000 bps (80% sample point)
    m_hfdcan.Instance                  = FDCAN1;
    m_hfdcan.Init.ClockDivider         = FDCAN_CLOCK_DIV1;
    m_hfdcan.Init.FrameFormat          = FDCAN_FRAME_CLASSIC;
    m_hfdcan.Init.Mode                 = FDCAN_MODE_NORMAL;
    m_hfdcan.Init.AutoRetransmission   = DISABLE; // Never block when bus is unconnected
    m_hfdcan.Init.TransmitPause        = DISABLE;
    m_hfdcan.Init.ProtocolException    = DISABLE;
    m_hfdcan.Init.NominalPrescaler     = 17;
    m_hfdcan.Init.NominalSyncJumpWidth = 1;
    m_hfdcan.Init.NominalTimeSeg1      = 15;
    m_hfdcan.Init.NominalTimeSeg2      = 4;
    m_hfdcan.Init.DataPrescaler        = 17;
    m_hfdcan.Init.DataSyncJumpWidth    = 1;
    m_hfdcan.Init.DataTimeSeg1         = 15;
    m_hfdcan.Init.DataTimeSeg2         = 4;
    m_hfdcan.Init.StdFiltersNbr        = 1;
    m_hfdcan.Init.ExtFiltersNbr        = 0;
    m_hfdcan.Init.TxFifoQueueMode      = FDCAN_TX_FIFO_OPERATION;

    if (HAL_FDCAN_Init(&m_hfdcan) != HAL_OK) {
        m_ready = false;
        return false;
    }

    // Accept only motor command Standard ID 0x301 into RX FIFO0; reject other frames early in hardware
    FDCAN_FilterTypeDef filter = {};
    filter.IdType       = FDCAN_STANDARD_ID;
    filter.FilterIndex  = 0u;
    filter.FilterType   = FDCAN_FILTER_DUAL;
    filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
    filter.FilterID1    = CanMotorSafety::kCommandCanId;
    filter.FilterID2    = CanMotorSafety::kCommandCanId;
    (void)HAL_FDCAN_ConfigFilter(&m_hfdcan, &filter);
    (void)HAL_FDCAN_ConfigGlobalFilter(
        &m_hfdcan,
        FDCAN_REJECT, FDCAN_REJECT,
        FDCAN_FILTER_REMOTE, FDCAN_FILTER_REMOTE);

    if (HAL_FDCAN_Start(&m_hfdcan) != HAL_OK) {
        m_ready = false;
        return false;
    }

    m_ready = true;
    return true;
#else
    m_ready = false;
    return false;
#endif
}

bool FdcanBus::sendCenterMagFrame(float xUt, float yUt, float zUt, uint8_t activeMask) {
    if (!m_ready || m_standby) {
        return false;
    }

#if defined(STM32G4xx) && defined(HAL_FDCAN_MODULE_ENABLED)
    if (HAL_FDCAN_GetTxFifoFreeLevel(&m_hfdcan) == 0u) {
        return false;
    }

    const int16_t xi = static_cast<int16_t>(constrain(xUt * 10.0f, -32767.0f, 32767.0f));
    const int16_t yi = static_cast<int16_t>(constrain(yUt * 10.0f, -32767.0f, 32767.0f));
    const int16_t zi = static_cast<int16_t>(constrain(zUt * 10.0f, -32767.0f, 32767.0f));

    uint8_t payload[8] = {
        static_cast<uint8_t>(xi & 0xFF), static_cast<uint8_t>((xi >> 8) & 0xFF),
        static_cast<uint8_t>(yi & 0xFF), static_cast<uint8_t>((yi >> 8) & 0xFF),
        static_cast<uint8_t>(zi & 0xFF), static_cast<uint8_t>((zi >> 8) & 0xFF),
        activeMask,
        0x00u
    };

    FDCAN_TxHeaderTypeDef hdr = {};
    hdr.Identifier          = 0x201u;
    hdr.IdType              = FDCAN_STANDARD_ID;
    hdr.TxFrameType         = FDCAN_DATA_FRAME;
    hdr.DataLength          = FDCAN_DLC_BYTES_8;
    hdr.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
    hdr.BitRateSwitch       = FDCAN_BRS_OFF;
    hdr.FDFormat            = FDCAN_CLASSIC_CAN;
    hdr.TxEventFifoControl  = FDCAN_NO_TX_EVENTS;
    hdr.MessageMarker       = 0u;

    return (HAL_FDCAN_AddMessageToTxFifoQ(&m_hfdcan, &hdr, payload) == HAL_OK);
#else
    (void)xUt; (void)yUt; (void)zUt; (void)activeMask;
    return false;
#endif
}

void FdcanBus::pollRxAndSafety(uint32_t nowMs, bool hardwareFaultActive) {
#if defined(STM32G4xx) && defined(HAL_FDCAN_MODULE_ENABLED)
    if (m_ready) {
        FDCAN_RxHeaderTypeDef rxHdr = {};
        uint8_t rxData[8] = {};
        while (HAL_FDCAN_GetRxFifoFillLevel(&m_hfdcan, FDCAN_RX_FIFO0) > 0u) {
            if (HAL_FDCAN_GetRxMessage(&m_hfdcan, FDCAN_RX_FIFO0, &rxHdr, rxData) != HAL_OK) {
                break;
            }
            const bool isExt = (rxHdr.IdType != FDCAN_STANDARD_ID);
            const bool isRtr = (rxHdr.RxFrameType != FDCAN_DATA_FRAME);
            // Convert STM32G4 DataLength enum/field (DLC 0..8 -> 0..8 bytes; >8 treated as >8)
            uint8_t dlcBytes = static_cast<uint8_t>(rxHdr.DataLength & 0x0Fu);
            if (rxHdr.DataLength > FDCAN_DLC_BYTES_8) {
                dlcBytes = 16u;
            }
            m_motorSafety.processIncomingFrame(
                rxHdr.Identifier, isExt, isRtr, dlcBytes, rxData, nowMs, hardwareFaultActive);
        }
    }
#endif
    m_motorSafety.tickWatchdog(nowMs, hardwareFaultActive);
}

bool FdcanBus::sendMotorSafetyStatusFrame() {
    if (!m_ready || m_standby) {
        return false;
    }
#if defined(STM32G4xx) && defined(HAL_FDCAN_MODULE_ENABLED)
    if (HAL_FDCAN_GetTxFifoFreeLevel(&m_hfdcan) == 0u) {
        return false;
    }
    const auto& st = m_motorSafety.state();
    uint8_t statusFlags = 0u;
    if (st.eStopLatched)    statusFlags |= 0x01u;
    if (st.watchdogTripped) statusFlags |= 0x02u;

    const uint16_t tgtU16 = static_cast<uint16_t>(st.clampedTarget);
    uint8_t payload[8] = {
        static_cast<uint8_t>(st.activeMode),
        statusFlags,
        static_cast<uint8_t>(tgtU16 & 0xFFu),
        static_cast<uint8_t>((tgtU16 >> 8u) & 0xFFu),
        static_cast<uint8_t>(st.clampedMaxCurrentMa & 0xFFu),
        static_cast<uint8_t>((st.clampedMaxCurrentMa >> 8u) & 0xFFu),
        static_cast<uint8_t>(st.lastRejectReason),
        static_cast<uint8_t>(st.rejectedPackets & 0xFFu),
    };

    FDCAN_TxHeaderTypeDef hdr = {};
    hdr.Identifier          = CanMotorSafety::kStatusCanId;
    hdr.IdType              = FDCAN_STANDARD_ID;
    hdr.TxFrameType         = FDCAN_DATA_FRAME;
    hdr.DataLength          = FDCAN_DLC_BYTES_8;
    hdr.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
    hdr.BitRateSwitch       = FDCAN_BRS_OFF;
    hdr.FDFormat            = FDCAN_CLASSIC_CAN;
    hdr.TxEventFifoControl  = FDCAN_NO_TX_EVENTS;
    hdr.MessageMarker       = 0u;

    return (HAL_FDCAN_AddMessageToTxFifoQ(&m_hfdcan, &hdr, payload) == HAL_OK);
#else
    return false;
#endif
}

} // namespace Drivers
} // namespace MagSense
