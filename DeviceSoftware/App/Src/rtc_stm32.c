/** code the manage the STM32 real-time clock - the code assumes that CubeMX has initialised the clock */

#include <time.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdint.h>

#include "stm32l4xx_hal.h"

#include "rtc_stm32.h"

#define RTC_MAGIC_VALID     0x32F2U
#define RTC_MIN_VALID_YEAR  26U      /* 2026 in STM32 2-digit RTC year */

extern RTC_HandleTypeDef hrtc;

/**
 * @brief  Set STM32L4 RTC calendar date and time from a UTC Unix epoch time_t.
 * @param  epoch_utc  Seconds since 1970-01-01 00:00:00 UTC (must be >= 2000-01-01
 *                    for STM32 RTC's 2-digit Year register).
 * @return true on success.
 */
bool RTC_SetFromTimeT(time_t epoch_utc) {
    struct tm tm_utc = {0};
    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};

    if (gmtime_r(&epoch_utc, &tm_utc) == NULL) {
        return false;
    }

    int year_full = tm_utc.tm_year + 1900;
    if (year_full < 2000 || year_full > 2099) {
        return false;
    }

    sTime.Hours          = (uint8_t)tm_utc.tm_hour;
    sTime.Minutes        = (uint8_t)tm_utc.tm_min;
    sTime.Seconds        = (uint8_t)tm_utc.tm_sec;
    sTime.TimeFormat     = RTC_HOURFORMAT12_AM; /* Ignored in 24-hour RTC mode */
    sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    sTime.StoreOperation = RTC_STOREOPERATION_RESET;

    /* tm_wday: 0=Sunday..6=Saturday; STM32 HAL: 1=Monday..7=Sunday */
    sDate.WeekDay = (tm_utc.tm_wday == 0) ? RTC_WEEKDAY_SUNDAY : (uint8_t)tm_utc.tm_wday;
    sDate.Month   = (uint8_t)(tm_utc.tm_mon + 1);          /* tm_mon is 0..11 */
    sDate.Date    = (uint8_t)tm_utc.tm_mday;                /* 1..31 */
    sDate.Year    = (uint8_t)(year_full - 2000);            /* 0..99 */

    HAL_StatusTypeDef status = HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    if (status != HAL_OK) {
        return false;
    }

    status = HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
    if (status != HAL_OK) {
        return false;
    }

    /* Optional: mark backup register so MX_RTC_Init won't overwrite on reset */
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0x32F2U);

    return true;
}

bool RTC_IsTimePlausible(void) {
    RTC_TimeTypeDef t = {0};
    RTC_DateTypeDef d = {0};

    if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR0) != RTC_MAGIC_VALID) {
        return false;
    }
    if ((hrtc.Instance->ISR & RTC_ISR_INITS) == 0U)  {
        return false;
    }
    if (HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN) != HAL_OK) {
        return false;
    }
    if (HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN) != HAL_OK) {
        return false;
    }

    if (d.Year < RTC_MIN_VALID_YEAR || d.Year > 99U) return false;
    if (d.Month < 1U || d.Month > 12U)              return false;
    if (d.Date < 1U || d.Date > 31U)                return false;
    if (t.Hours > 23U || t.Minutes > 59U || t.Seconds > 59U) return false;

    return true;
}

/**
 * @brief  Compute a target wall-clock time of day from the current STM32 RTC
 *         time plus an interval in minutes (wrapping at 24 hours).
 *
 *         If `minutes` is a positive integer divisor of 60 (1, 2, 3, 4, 5, 6,
 *         10, 12, 15, 20, 30, 60), seconds are set to 0 and minutes are rounded
 *         up to the next integer multiple of `minutes` (wrapping hours mod 24).
 *         Otherwise, `minutes` is added directly to the current RTC time.
 *
 * @param  minutes  Interval in minutes (must be > 0).
 * @param  hour     [out] Target hour (0..23).
 * @param  minute   [out] Target minute (0..59).
 * @param  second   [out] Target second (0..59).
 * @return true on success, false on invalid arguments or RTC read failure.
 */
bool RTC_CalcNextTimeOfDay(uint32_t minutes, uint8_t *hour, uint8_t *minute, uint8_t *second) {
    RTC_TimeTypeDef now_time = {0};
    RTC_DateTypeDef now_date = {0};

    if (minutes == 0U || hour == NULL || minute == NULL || second == NULL) {
        return false;
    }

    /* Read time first, then date to unlock shadow registers (STM32 RTC rule) */
    if (HAL_RTC_GetTime(&hrtc, &now_time, RTC_FORMAT_BIN) != HAL_OK) {
        return false;
    }
    if (HAL_RTC_GetDate(&hrtc, &now_date, RTC_FORMAT_BIN) != HAL_OK) {
        return false;
    }

    uint32_t cur_hour   = now_time.Hours;
    uint32_t cur_minute = now_time.Minutes;
    uint32_t cur_second = now_time.Seconds;

    if (cur_hour > 23U || cur_minute > 59U || cur_second > 59U) {
        return false;
    }

    uint32_t out_hour   = cur_hour;
    uint32_t out_minute = cur_minute;
    uint32_t out_second = cur_second;

    if (minutes <= 60U && (60U % minutes) == 0U) {
        /* Divisor of 60: snap to next multiple of `minutes`, seconds = 0 */
        uint32_t next_min = ((cur_minute / minutes) + 1U) * minutes;
        uint32_t carry_hr = next_min / 60U;

        out_hour   = (cur_hour + carry_hr) % 24U;
        out_minute = next_min % 60U;
        out_second = 0U;
    } else {
        /* General case: add `minutes` directly, preserving seconds */
        uint32_t total_min = (cur_hour * 60U) + cur_minute + minutes;
        out_hour   = (total_min / 60U) % 24U;
        out_minute = total_min % 60U;
        out_second = cur_second;
    }

    *hour   = (uint8_t)out_hour;
    *minute = (uint8_t)out_minute;
    *second = (uint8_t)out_second;

    return true;
}
