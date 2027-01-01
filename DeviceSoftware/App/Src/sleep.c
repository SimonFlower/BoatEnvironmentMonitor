/** code to put the STM32 processor into low power sleep mode */

#include <stdbool.h>
#include <stdint.h>

#include "stm32l4xx_hal.h"

#include "user_io.h"
#include "utils.h"
#include "app_iwdg.h"
#include "sleep.h"

#define SECONDS_PER_DAY  86400UL

extern RTC_HandleTypeDef hrtc;
extern void SystemClock_Config(void);

static volatile bool rtc_wakeup_fired = false;

/* Private forward declarations */
static void WaitForWakeUp(void);
static bool StartWakeUpTimer(uint32_t period_sec);
static bool SleepStop2_ForSeconds(uint32_t seconds);

void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc_cb) {
    if (hrtc_cb->Instance == RTC) {
        rtc_wakeup_fired = true;
    }
}

/* Stop 2 until the next wake-up timer event */
static void WaitForWakeUp(void) {
    while (!rtc_wakeup_fired) {
        HAL_SuspendTick();
        HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
        HAL_ResumeTick();           /* the clock setup needs the tick */
        SystemClock_Config();
        PingIWDG();
    }
    rtc_wakeup_fired = false;
}

/* (Re)start the auto-reloading 1 Hz wake-up timer */
static bool StartWakeUpTimer(uint32_t period_sec) {
    (void)HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
    __HAL_RTC_WAKEUPTIMER_CLEAR_FLAG(&hrtc, RTC_FLAG_WUTF);
    rtc_wakeup_fired = false;

    HAL_StatusTypeDef status = HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, period_sec - 1U,
                                   RTC_WAKEUPCLOCK_CK_SPRE_16BITS);
    if (status != HAL_OK) {
        DebugPrint (2, true, true, "HAL_RTCEx_SetWakeUpTimer_IT error %d", status);
        return false;
     }
    return true;
}

/*
 * Sleep in short chunks so that the watchdog, which keeps running in Stop 2,
 * can be refreshed. The timer is only restarted for the final part chunk, to
 * avoid accumulating up to 1s of error on every chunk.
 */
static bool SleepStop2_ForSeconds(uint32_t seconds) {
    uint32_t chunks = seconds / IWDG_SLEEP_CHUNK_SEC;
    uint32_t rest = seconds % IWDG_SLEEP_CHUNK_SEC;
    bool ok = true;

    PingIWDG();
    if (chunks > 0U) {
        ok = StartWakeUpTimer(IWDG_SLEEP_CHUNK_SEC);
        while (ok && chunks-- > 0U) {
            WaitForWakeUp();
        }
    }
    if (ok && rest > 0U) {
        ok = StartWakeUpTimer(rest);
        if (ok) {
            WaitForWakeUp();
        }
    }
    (void)HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);

    /* The calendar shadow registers are stale after Stop mode */
    __HAL_RTC_WRITEPROTECTION_DISABLE(&hrtc);
    (void)HAL_RTC_WaitForSynchro(&hrtc);
    __HAL_RTC_WRITEPROTECTION_ENABLE(&hrtc);

    return ok;
}

/**
 * @brief  Stop 2 until a time of day, which must be less than 12 hours ahead.
 *         A time that has just passed returns immediately.
 * 
 * This function requires the STM32 real-time clock to be working
 * 
 * @param  hours    0..23 (24-hour format)
 * @param  minutes  0..59
 * @param  seconds  0..59
 * @return true on success
 */
bool SleepStop2_UntilTimeOfDay(uint8_t hours, uint8_t minutes, uint8_t seconds) {
    RTC_TimeTypeDef now_time = {0};
    RTC_DateTypeDef now_date = {0};

    if (hours > 23U || minutes > 59U || seconds > 59U) {
        DebugPrint (2, true, true, "SleepStop2_UntilTimeOfDay parameter error"); 
        return false;
    }

    /* Time must be read first; reading the date unlocks the shadow registers */
    if (HAL_RTC_GetTime(&hrtc, &now_time, RTC_FORMAT_BIN) != HAL_OK ||
        HAL_RTC_GetDate(&hrtc, &now_date, RTC_FORMAT_BIN) != HAL_OK) {
        DebugPrint (2, true, true, "SleepStop2_UntilTimeOfDay RTC read error");
        return false;
    }

    uint32_t now_sec    = TimeToSeconds(now_time.Hours, now_time.Minutes, now_time.Seconds);
    uint32_t target_sec = TimeToSeconds(hours, minutes, seconds);
    uint32_t delta = (target_sec + SECONDS_PER_DAY - now_sec) % SECONDS_PER_DAY;

    if (delta == 0U || delta > SECONDS_PER_DAY / 2U) {
        return true;
    }

    /* +1s so an early first tick can't wake us before the target */
    return SleepStop2_ForSeconds(delta + 1U);
}

/**
 * @brief  Stop 2 for a number of minutes
 * @param  minutes  Duration to sleep in minutes (0 returns immediately).
 * @return true on success
 */
bool SleepStop2_ForMinutes(uint32_t minutes) {
    if (minutes == 0U) {
        DebugPrint (2, true, true, "SleepStop2_ForMinutes parameter error");
        return false;
    }

    return SleepStop2_ForSeconds(minutes * 60U);
}

void PrepareForStop2(void) {
    /* Disable debug features in Stop mode so ST-LINK doesn't inflate current */
    // TODO: is this needed
    // HAL_DBGMCU_DisableDBGStopMode();

    /* Suspend peripherals (examples — TODO: gate what you actually use) */
    //__HAL_RCC_USART2_CLK_DISABLE();
    //__HAL_RCC_DMA1_CLK_DISABLE();
    //__HAL_RCC_ADC_CLK_DISABLE();

    /* Put unused pins into Analog, No Pull (do NOT touch SWD or LSE/OSC32 pins
     * unless you are sure you won't need to re-attach a debugger) */
    //GPIO_InitTypeDef GPIO_InitStruct = {0};
    //GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    //GPIO_InitStruct.Pull = GPIO_NOPULL;

    /* Example: configure unused pins on GPIOA */
    // TODO: sort out which pins to turn off
    /* GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1 | ...; */
    /* HAL_GPIO_Init(GPIOA, &GPIO_InitStruct); */
}
