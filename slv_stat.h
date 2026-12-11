#ifndef SLV_STAT_H
#define SLV_STAT_H

#include <stdint.h>

// slave id 0..15（與 TDMA frame 的 slot 3..18 對應）
#define SLV_STAT_N 16

// age 的特殊值：從開機到現在完全沒收到過這台的回應
#define SLV_AGE_NEVER 0xff

void    slvstat_poll_sent(uint8_t sid);
void    slvstat_reply(uint8_t sid);
uint8_t slvstat_age_s(uint8_t sid);
uint8_t slvstat_miss(uint8_t sid);
uint8_t slvstat_seq(uint8_t sid);

#endif
