// slv_stat.cpp — 每台 slave 的連線狀態追蹤
//
// host 從 0xA0 封包拿到 slave 的資料，但原本沒有辦法分辨三件事：
//   1. 這筆資料是剛收到的，還是上一輪留下來的舊值
//   2. 這台 slave 是真的離線，還是這一輪剛好還沒輪到它
//   3. 中間有沒有漏掉某一輪的回報
// 所以把 0xA0 原本保留的 byte 17..19 拿來放「資料年齡 / 連續未回應次數 / 序號」。
// 這樣 host 端不必自己算逾時，也不會把「還沒輪到」誤判成「掛了」——
// 導入 TDMA 之後一輪要好幾秒，這個誤判會變得很容易發生。
//
// [執行緒] 這裡的狀態只在主迴圈被讀寫：slvstat_poll_sent() 由
//   mst_compose_rf_poll() 呼叫、slvstat_reply() 由 mst_compose_rf_rsp_echo()
//   呼叫，兩者都在主迴圈內，所以不需要臨界區，也不需要 volatile。
//
// [時間] 用 time_us_64() 而不是 Stru_curTime，理由有兩個：它是單調遞增的，
//   不必處理跨午夜換日；而且不會和 100 ms timer 搶同一份時間結構。

#include "pico/stdlib.h"
#include "slv_stat.h"

static uint64_t s_t_rx_us[SLV_STAT_N];   // 最後一次收到回應的時刻
static uint8_t  s_miss[SLV_STAT_N];      // 連續未回應次數（0xff 飽和不再往上加）
static uint8_t  s_seq[SLV_STAT_N];       // 收到一次回應就 +1
static bool     s_pending[SLV_STAT_N];   // poll 已發出、回應還沒到
static bool     s_valid[SLV_STAT_N];     // 曾經收到過回應

// 發出 poll 時呼叫。
// 上一次的 poll 還沒等到回應就又發了一次，代表上一輪這台沒回 → 累計一次。
void slvstat_poll_sent(uint8_t sid)
{
    if (!SLV_SID_IS_UNICAST(sid)) { return; }   // 0xff 廣播等等不列入統計
    uint8_t i = SLV_SID_TO_IDX(sid);
    if (s_pending[i] && (s_miss[i] < 0xff)) { s_miss[i]++; }
    s_pending[i] = true;
}

// 收到該 slave 的回應時呼叫。
void slvstat_reply(uint8_t sid)
{
    if (!SLV_SID_IS_UNICAST(sid)) { return; }
    uint8_t i = SLV_SID_TO_IDX(sid);
    s_t_rx_us[i] = time_us_64();
    s_miss[i]    = 0;
    s_pending[i] = false;
    s_valid[i]   = true;
    s_seq[i]++;   // 刻意讓它在 255 之後繞回 0，host 比對相鄰兩筆的差值即可
}

// 資料年齡（秒）。0..254 為實際秒數（254 表示 254 秒以上），
// SLV_AGE_NEVER(0xff) 表示從開機到現在沒收到過。
uint8_t slvstat_age_s(uint8_t sid)
{
    if (!SLV_SID_IS_UNICAST(sid)) { return SLV_AGE_NEVER; }
    uint8_t i = SLV_SID_TO_IDX(sid);
    if (!s_valid[i])              { return SLV_AGE_NEVER; }

    uint64_t d = (time_us_64() - s_t_rx_us[i]) / 1000000u;
    return (d > 254u) ? (uint8_t)254u : (uint8_t)d;
}

uint8_t slvstat_miss(uint8_t sid)
{
    if (!SLV_SID_IS_UNICAST(sid)) { return 0xff; }
    return s_miss[SLV_SID_TO_IDX(sid)];
}

uint8_t slvstat_seq(uint8_t sid)
{
    if (!SLV_SID_IS_UNICAST(sid)) { return 0; }
    return s_seq[SLV_SID_TO_IDX(sid)];
}

// [alive] 「在線」= 曾經回應過，而且連續未回應次數沒超過 SLV_ALIVE_MISS_MAX。
//   注意這是「master 記錄到的」在線數，不是「實際存在的」台數：
//   沒有被放進 gPARAM_APOLL_SID[] 輪詢的 slave 永遠不會被問到，自然也不會在線。
uint16_t slvstat_alive_mask(void)
{
    uint16_t m = 0;
    for (uint8_t i = 0; i < SLV_STAT_N; i++)
    {
        if (s_valid[i] && (s_miss[i] <= SLV_ALIVE_MISS_MAX))
        {
            m |= (uint16_t)(1u << i);
        }
    }
    return m;
}

uint8_t slvstat_alive_count(void)
{
    uint16_t m = slvstat_alive_mask();
    uint8_t  n = 0;
    while (m) { n += (uint8_t)(m & 1u); m >>= 1; }
    return n;
}
