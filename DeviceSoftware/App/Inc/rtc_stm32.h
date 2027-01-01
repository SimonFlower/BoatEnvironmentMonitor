#ifndef RTC_STM32_H
#define RTC_STM32_H

#include <time.h>
#include <stdbool.h>
#include <stdint.h>

bool RTC_SetFromTimeT(time_t epoch_utc);
bool RTC_IsTimePlausible(void);
bool RTC_CalcNextTimeOfDay(uint32_t minutes, uint8_t *hour, uint8_t *minute, uint8_t *second);

#endif /* RTC_STM32_H */
