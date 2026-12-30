/** code to put the STM32 processor into low power sleep mode */

#include <stdbool.h>
#include <stdint.h>

#include "stm32l4xx_hal.h"

#include "user_io.h"
#include "utils.h"

extern RTC_HandleTypeDef hrtc;
extern void SystemClock_Config(void);

static volatile bool rtc_alarm_fired = false;
static volatile bool rtc_wakeup_fired = false;

void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *hrtc_cb) {
    if (hrtc_cb->Instance == RTC) {
        rtc_alarm_fired = true;
    }
}

void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc_cb) {
    if (hrtc_cb->Instance == RTC) {
        rtc_wakeup_fired = true;
    }
}

/**
 * @brief  Enter STM32L4 Stop 2 mode until a wall-clock time of day (today, or
 *         tomorrow if the target time is earlier than the current RTC time).
 * 
 * This function requires the STM32 real-time clock to be working
 * 
 * @param  hours    0..23 (24-hour format)
 * @param  minutes  0..59
 * @param  seconds  0..59
 * @return true on normal wakeup, or false.
 */
bool SleepStop2_UntilTimeOfDay(uint8_t hours, uint8_t minutes, uint8_t seconds) {
    RTC_TimeTypeDef now_time = {0};
    RTC_DateTypeDef now_date = {0};
    RTC_AlarmTypeDef sAlarm = {0};

    if (hours > 23U || minutes > 59U || seconds > 59U) {
        DebugPrint (2, true, true, "SleepStop2_UntilTimeOfDay parameter error %d", status); 
        return false;
    }

    /* Read current date first to lock shadow registers (STM32 RTC requirement) */
    HAL_StatusTypeDef status = HAL_RTC_GetTime(&hrtc, &now_time, RTC_FORMAT_BIN);
    if (status != HAL_OK) {
        DebugPrint (2, true, true, "HAL_RTC_GetTime error %d", status); 
        return false;
    }
    status = HAL_RTC_GetDate(&hrtc, &now_date, RTC_FORMAT_BIN);
    if (status != HAL_OK) {
        DebugPrint (2, true, true, "HAL_RTC_GetDate error %d", status); 
        return false;
    }

    uint32_t now_sec    = TimeToSeconds(now_time.Hours, now_time.Minutes, now_time.Seconds);
    uint32_t target_sec = TimeToSeconds(hours, minutes, seconds);

    uint8_t alarm_day = now_date.Date;

    /* If target time is strictly before current time, roll over to tomorrow */
    if (target_sec < now_sec) {
        uint8_t max_day = DaysInMonth(now_date.Year, now_date.Month);
        alarm_day = (now_date.Date < max_day) ? (now_date.Date + 1U) : 1U;
    }

    /* Cancel any pending alarm before reprogramming */
    (void)HAL_RTC_DeactivateAlarm(&hrtc, RTC_ALARM_A);
    __HAL_RTC_ALARM_CLEAR_FLAG(&hrtc, RTC_FLAG_ALRAF);

    sAlarm.AlarmTime.Hours          = hours;
    sAlarm.AlarmTime.Minutes        = minutes;
    sAlarm.AlarmTime.Seconds        = seconds;
    sAlarm.AlarmTime.SubSeconds     = 0;
    sAlarm.AlarmTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    sAlarm.AlarmTime.StoreOperation = RTC_STOREOPERATION_RESET;

    sAlarm.AlarmMask            = RTC_ALARMMASK_NONE; /* Match Date + H:M:S */
    sAlarm.AlarmSubSecondMask   = RTC_ALARMSUBSECONDMASK_ALL;
    sAlarm.AlarmDateWeekDaySel  = RTC_ALARMDATEWEEKDAYSEL_DATE;
    sAlarm.AlarmDateWeekDay     = alarm_day;
    sAlarm.Alarm                = RTC_ALARM_A;

    rtc_alarm_fired = false;

    status = HAL_RTC_SetAlarm_IT(&hrtc, &sAlarm, RTC_FORMAT_BIN);
    if (status != HAL_OK) {
        DebugPrint (2, true, true, "HAL_RTC_SetAlarm_IT error %d", status); 
        return false;
    }

    HAL_SuspendTick();

    while (!rtc_alarm_fired) {
        HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
        SystemClock_Config();
    }

    HAL_ResumeTick();
    (void)HAL_RTC_DeactivateAlarm(&hrtc, RTC_ALARM_A);

    return true;
}

/**
 * @brief  Enter STM32L4 Stop 2 mode for a given number of minutes using the
 *         RTC Wake-up Timer (1 Hz ck_spre clock).
 * @param  minutes  Duration to sleep in minutes (0 returns immediately).
 * @return true on normal wakeup, or false.
 */
bool SleepStop2_ForMinutes(uint32_t minutes) {
    if (minutes == 0U) {
        DebugPrint (2, true, true, "SleepStop2_ForMinutes parameter error %d", status); 
        return HAL_OK;
    }

    /* Convert minutes to seconds (use 64-bit math to avoid overflow on large inputs) */
    uint64_t remaining_sec = (uint64_t)minutes * 60ULL;

    /* Suspend SysTick once before entering the sleep loop */
    HAL_SuspendTick();

    while (remaining_sec > 0ULL) {
        /* Hardware WUT counter is 16-bit (max 65535 counts).
         * With RTC_WAKEUPCLOCK_CK_SPRE_16BITS, each count is 1 second,
         * and the interrupt fires after (WakeUpCounter + 1) seconds. */
        uint32_t chunk_sec = (remaining_sec > 65536ULL) ? 65536U : (uint32_t)remaining_sec;
        uint32_t counter_val = chunk_sec - 1U;

        (void)HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
        __HAL_RTC_WAKEUPTIMER_CLEAR_FLAG(&hrtc, RTC_FLAG_WUTF);

        rtc_wakeup_fired = false;

        HAL_StatusTypeDef status = HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, counter_val, RTC_WAKEUPCLOCK_CK_SPRE_16BITS);
        if (status != HAL_OK) {
            DebugPrint (2, true, true, "HAL_RTCEx_SetWakeUpTimer_IT error %d", status); 
            HAL_ResumeTick();
            return false;
        }

        while (!rtc_wakeup_fired) {
            HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
            SystemClock_Config();
        }

        (void)HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
        remaining_sec -= chunk_sec;
    }

    HAL_ResumeTick();
    return true;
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