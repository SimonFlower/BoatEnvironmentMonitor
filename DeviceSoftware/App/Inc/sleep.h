#ifndef SLEEP_H
#define SLEEP_H

#include <stdint.h>
#include <stdbool.h>

bool SleepStop2_UntilTimeOfDay(uint8_t hours, uint8_t minutes, uint8_t seconds);
bool SleepStop2_ForMinutes(uint32_t minutes);
void PrepareForStop2 (void);

#endif /* SLEEP_H */
