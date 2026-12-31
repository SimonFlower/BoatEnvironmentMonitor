#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

char *str_upr (char *s);
char *str_trim(char *str);
char *strncpy_term (char *dst, const char *src, size_t dsize);
bool parse_int(const char *s, int *value);
size_t get_next_token(const char *str, size_t *whitespace_len);
uint32_t TimeToSeconds(uint8_t hours, uint8_t minutes, uint8_t seconds);
uint8_t DaysInMonth(uint8_t year_2digit, uint8_t month);

#endif /* UTILS_H */
