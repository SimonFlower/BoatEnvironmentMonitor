#ifndef APP_IWDG_H
#define APP_IWDG_H

// Longest single sleep between watchdog refreshes. This MUST be comfortably
// shorter than the IWDG timeout set in iwdg.c
#define IWDG_SLEEP_CHUNK_SEC  10U

void SetIWDGInitialised (void);
void PingIWDG (void);

#endif /* APP_IWDG_H */
