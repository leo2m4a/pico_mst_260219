//parameter
uint32_t gPARAM_fcnt_100ms;
uint32_t gPARAM_fcnt_1s;
volatile uint32_t gPARAM_actflag;   // [fix] volatile：ISR 與主迴圈共用

// [tx power] begin() 之後讀回的 OCP 設定值（mA）。預期為 RF_OCP_MA (140)。
//   0 = setCurrentLimit() 失敗；明顯小於 140（例如 RadioLib 留下的 60）表示
//   OCP 沒設成功，實際發射功率會低於 RF_TX_POWER_DBM 的設定。開機時會在 LCD 示警。
uint16_t gPARAM_rf_ocp_ma = 0;

uint32_t gVAR_btn_u=0;
uint32_t gVAR_btn_d=0;

//volatile bool timer_fired = false;
uint8_t gPARAM_UR1RX_buf[32];
uint8_t gPARAM_UR1RX_buf_lat[32];
uint8_t gPARAM_UR1RX_buf_cnt;
uint8_t gPARAM_UR1RX_buf_leng=32;
uint8_t gPARAM_UR1RX_buf_ptr = 0;



uint8_t gPARAM_UR1TX_buf[32];
uint8_t gPARAM_UR1TX_buf_leng;
//radio
uint8_t gPARAM_RFTX_buf[32];
uint8_t gPARAM_RFTX_buf_leng;
uint8_t gPARAM_RFRX_buf[32];
uint8_t gPARAM_RFRX_buf_lat[32];
uint8_t gDisp_BUF_2[8];
//
uint8_t gPARAM_APOLL_SID[8]= {0x81,0x82,0x83,0x84,0,0,0,0};
uint8_t gPARAM_APOLL_en;
uint8_t gPARAM_APOLL_cnt;
// [autopoll] 100 ms 跳數計數器，數到 APOLL_INTERVAL_100MS 就觸發一次輪詢。
//   在 timer 回呼（中斷）裡遞增，所以要 volatile。
volatile uint8_t gPARAM_APOLL_tick;
// [beacon] 開機後還要補發幾次 beacon，由 BEACON_BOOT_COUNT 起始，每送一次減一。
//   在 timer 回呼（中斷）裡遞減，所以要 volatile。
volatile uint8_t gPARAM_bcn_boot_left;
uint8_t gPARAM_APOLL_cnt_lmt;
uint8_t gPARAM_APOLL_RXDATA[16];

uint8_t gPARAM_ACT_DATA[8];

uint8_t gSCH_RLY[24 * 4];
