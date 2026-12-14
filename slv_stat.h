#ifndef SLV_STAT_H
#define SLV_STAT_H

#include <stdint.h>

// slave id 0..15（與 TDMA frame 的 slot 3..18 對應）
#define SLV_STAT_N 16

// [sid] 封包裡的 SID 編碼：高 4 位元固定是 0x8，低 4 位元才是 slave 編號 0..15。
//   例如 0x81 = 1 號、0x84 = 4 號（slave 自己的 PARAM_SID 也是這個格式）。
//   0xff 是 beacon 用的廣播位址，不屬於任何一台，必須被排除。
//
//   [fix] 原本這裡直接拿 SID 當陣列索引、用 sid >= SLV_STAT_N 做範圍檢查，
//         但真正的 SID 是 0x81 以上（129 以上），所以每一台都被判成超出範圍、
//         直接 return，整個模組等於沒有作用：0xA0 封包的 byte 17/18/19 一直是
//         0xff / 0xff / 0。改成先驗證高 4 位元，再取低 4 位元當索引。
#define SLV_SID_BASE       0x80
#define SLV_SID_IS_UNICAST(sid) (((sid) & 0xf0) == SLV_SID_BASE)
#define SLV_SID_TO_IDX(sid)     ((uint8_t)((sid) & 0x0f))
#define SLV_IDX_TO_SID(idx)     ((uint8_t)(SLV_SID_BASE | ((idx) & 0x0f)))

// age 的特殊值：從開機到現在完全沒收到過這台的回應
#define SLV_AGE_NEVER 0xff

// [alive] 判定「在線」的門檻：曾經回應過，而且連續未回應次數不超過這個值。
//   設 3 表示連續三次 poll 都沒回才算掉線。調大比較寬容（偶爾掉包不會閃掉），
//   調小反應比較快。輪詢間隔由 master 的 APOLL_INTERVAL_100MS 決定，所以
//   實際的掉線判定時間 = SLV_ALIVE_MISS_MAX x 輪詢一圈的時間。
#define SLV_ALIVE_MISS_MAX 3

void     slvstat_poll_sent(uint8_t sid);
void     slvstat_reply(uint8_t sid);
uint8_t  slvstat_age_s(uint8_t sid);
uint8_t  slvstat_miss(uint8_t sid);
uint8_t  slvstat_seq(uint8_t sid);

// [alive] 目前在線的台數（0..16）。給沒有 host 的時候用 LCD 直接看。
uint8_t  slvstat_alive_count(void);
// [alive] 哪幾台在線的位元圖：bit n = slave 編號 n。
//   顯示成 4 位十六進位就看得出是「哪幾台」而不只是「幾台」，
//   測試時比單純的台數有用，例如 0x001e = 1..4 號都在。
uint16_t slvstat_alive_mask(void);

#endif
