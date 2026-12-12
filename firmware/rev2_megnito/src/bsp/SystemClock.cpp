/**
 * @file SystemClock.cpp
 * @brief STM32G431CB clock tree configuration for Megnito Rev 2.0.
 *
 * Configures:
 *   - Core / AHB / APB1 / APB2: 170 MHz (Boost Mode 1, Range 1)
 *   - USB FS (CLK48): 48 MHz from internal HSI48 + CRS synchronized to USB SOF
 *
 * By default uses internal HSI16 (16.000 MHz) as PLL source so that the board
 * boots and enumerates USB CDC reliably regardless of which frequency variant
 * of Y1 (ASV-xxxMHz) is populated on PF0. Define MAGSENSE_USE_HSE_BYPASS=1
 * and HSE_VALUE=<Hz> in platformio.ini to switch PLL to Y1 external oscillator.
 *
 * @author MagSense Project
 * @license MIT
 */

#include <Arduino.h>

#if defined(STM32G4xx)

extern "C" void SystemClock_Config(void) {
    RCC_OscInitTypeDef RCC_OscInitStruct = {};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {};
    RCC_PeriphCLKInitTypeDef PeriphClkInit = {};

    // Enable Power Control clock and configure Voltage Scaling Range 1 Boost (for 170 MHz)
    HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

#if defined(MAGSENSE_USE_HSE_BYPASS) && (MAGSENSE_USE_HSE_BYPASS == 1)
    // External CMOS oscillator Y1 (ASV-xxxMHz) on PF0 (OSC_IN) -> HSE Bypass
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI48;
    RCC_OscInitStruct.HSEState       = RCC_HSE_BYPASS;
    RCC_OscInitStruct.HSI48State     = RCC_HSI48_ON;
    RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    // Target VCO input = 4 MHz, VCO = 340 MHz, SYSCLK = 170 MHz
    // Adjust PLLM if HSE_VALUE != 8 MHz / 16 MHz / 24 MHz
#if (HSE_VALUE == 8000000U)
    RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV2;
#elif (HSE_VALUE == 12000000U)
    RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV3;
#elif (HSE_VALUE == 16000000U)
    RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV4;
#elif (HSE_VALUE == 24000000U)
    RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV6;
#else
    #error "Unsupported HSE_VALUE for automatic PLLM calculation; set MAGSENSE_USE_HSE_BYPASS=0 or update PLLM."
#endif
    RCC_OscInitStruct.PLL.PLLN = 85;
    RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
    RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
    RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
#else
    // Internal HSI16 (16 MHz) -> 16 / 4 * 85 / 2 = 170 MHz SYSCLK
    // Internal HSI48 (48 MHz) + CRS -> exact 48 MHz USB clock
    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_HSI48;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.HSI48State          = RCC_HSI48_ON;
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    RCC_OscInitStruct.PLL.PLLM            = RCC_PLLM_DIV4;
    RCC_OscInitStruct.PLL.PLLN            = 85;
    RCC_OscInitStruct.PLL.PLLP            = RCC_PLLP_DIV2;
    RCC_OscInitStruct.PLL.PLLQ            = RCC_PLLQ_DIV2;
    RCC_OscInitStruct.PLL.PLLR            = RCC_PLLR_DIV2;
#endif

    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        Error_Handler();
    }

    // Configure SYSCLK, HCLK, PCLK1, PCLK2 = 170 MHz (Flash latency = 4 wait states)
    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK) {
        Error_Handler();
    }

    // Peripheral clocks: USB from HSI48, ADC12 from SYSCLK, I2C1/3 from PCLK1, FDCAN from PCLK1
    PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USB | RCC_PERIPHCLK_ADC12
                                       | RCC_PERIPHCLK_I2C1 | RCC_PERIPHCLK_I2C3;
    PeriphClkInit.UsbClockSelection    = RCC_USBCLKSOURCE_HSI48;
    PeriphClkInit.Adc12ClockSelection  = RCC_ADC12CLKSOURCE_SYSCLK;
    PeriphClkInit.I2c1ClockSelection   = RCC_I2C1CLKSOURCE_PCLK1;
    PeriphClkInit.I2c3ClockSelection   = RCC_I2C3CLKSOURCE_PCLK1;
#if defined(HAL_FDCAN_MODULE_ENABLED)
    PeriphClkInit.PeriphClockSelection |= RCC_PERIPHCLK_FDCAN;
    PeriphClkInit.FdcanClockSelection   = RCC_FDCANCLKSOURCE_PCLK1;
#endif

    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK) {
        Error_Handler();
    }

    // Enable Clock Recovery System (CRS) to lock HSI48 to USB SOF frames
    __HAL_RCC_CRS_CLK_ENABLE();
    RCC_CRSInitTypeDef CRSInit = {};
    CRSInit.Prescaler             = RCC_CRS_SYNC_DIV1;
    CRSInit.Source                = RCC_CRS_SYNC_SOURCE_USB;
    CRSInit.Polarity              = RCC_CRS_SYNC_POLARITY_RISING;
    CRSInit.ReloadValue           = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000U, 1000U);
    CRSInit.ErrorLimitValue       = RCC_CRS_ERRORLIMIT_DEFAULT;
    CRSInit.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
    HAL_RCCEx_CRSConfig(&CRSInit);
}

#endif // STM32G4xx
