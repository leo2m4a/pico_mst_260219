#ifndef GLOBAL_DEF_ISR_SAFE_H
#define GLOBAL_DEF_ISR_SAFE_H
#include <stdint.h>
#include "hardware/sync.h"

// [fix] ISR 與主迴圈共用變數的保護
// gPARAM_actflag 會被 timer / UART ISR 設旗標、被主迴圈清旗標。
// `x |= m` / `x &= ~m` 是「讀 → 改 → 寫」三步，主迴圈做到一半被 ISR 打斷，
// ISR 剛設的旗標就會被主迴圈寫回的舊值蓋掉（掉旗標）。
// RP2040 的 Cortex-M0+ 沒有 LDREX/STREX，所以用「短暫關中斷」保證原子性。
// 一律用下面兩個函式改旗標（ISR 內呼叫也安全）。
extern volatile uint32_t gPARAM_actflag;

static inline void actflag_set(uint32_t m)
{
  uint32_t s = save_and_disable_interrupts();
  gPARAM_actflag |= m;
  restore_interrupts(s);
}

static inline void actflag_clr(uint32_t m)
{
  uint32_t s = save_and_disable_interrupts();
  gPARAM_actflag &= ~m;
  restore_interrupts(s);
}
#endif

// 韌體版號：開機時顯示在 LCD，用來確認新程式真的燒進去了。每次改完程式請加一號。
//
// [格式] 開頭一個字母（m = master、s = slave），後面三碼是**十六進位**流水號。
//   所以遞增順序是 ... 008, 009, 00a, 00b ... 00e, 00f, 010, 011 ...
//   也就是 00f 的下一版是 010（不是 00a 跳到 010，也不是 019 跳到 020）。
//   到目前為止用到的數字都只有 0-9，所以舊版號當成十六進位讀是一樣的值，
//   不需要回頭重編。
//   選十六進位是因為 LCD 上只有三格可用，十六進位每格的資訊量比較大：
//   三碼十進位到 999 就滿了，十六進位可以到 fff（4095 版）。
#define FW_VERSION "m017"

// ---------------------------------------------------------------------------
// [autopoll] 自動輪詢的間隔
// ---------------------------------------------------------------------------
// 單位是「100 ms timer 的跳數」，也就是 1 = 100 ms。
//   20 = 每 2 秒輪一台（原本寫死在「奇數秒」的行為，預設維持不變）
//   10 = 每 1 秒
//    5 = 每 500 ms
//    2 = 每 200 ms（目前參數下的下限，見下面的 #error）
//
// 一圈要多久 = APOLL_INTERVAL_100MS x 100 ms x 輪詢台數（gPARAM_APOLL_cnt_lmt + 1）。
//   預設 20、4 台  -> 8 秒一圈
//   改成 2、16 台  -> 3.2 秒一圈
//
// 下限是怎麼來的：一次 poll 交握要佔掉這麼多時間
//   m->s poll 12 bytes                                      41.22 ms
//   s->m ping 回應 20 bytes                                 56.58 ms
//   slave 收到到回話之間（SPI + slv_rf_cmd_proc + LCD + 模式切換） 約 4 ms
//   合計                                                 約 102 ms
// （SF7 / BW125 / CR 4-5 / preamble 8 / CRC on。改 SF 或封包長度就要重算。）
// 所以間隔必須 >= 2 跳（200 ms）。設 1 的話上一次交握還沒結束下一次就被觸發，
// 旗標會堆積、RF_TX_PENDING() 會一直擋，輪詢實際上會變得不規則。
//
// 另外要注意空中佔用率：間隔 2 跳、16 台的話是 16 x 97.8ms / 3.2s = 49%，
// 相當高。920-925 MHz 的工作週期規定請依 NCC LP0002 確認。
#define APOLL_INTERVAL_100MS 20

#if (APOLL_INTERVAL_100MS) < 2
#error "APOLL_INTERVAL_100MS 不可小於 2：一次 poll 交握約需 102 ms，放不進 100 ms"
#endif

// ---------------------------------------------------------------------------
// [rf] 發射相關設定
// ---------------------------------------------------------------------------
// 發射功率（dBm）。SX1262 可設範圍 -9 .. +22。master / slave 不必相同。
//
// 注意：920-925 MHz 在台灣屬「低功率射頻電機」，實際允許的上限依 NCC
//   低功率射頻器材技術規範（LP0002）為準；而且天線增益要計入 EIRP，
//   模組的輸出功率不等於實際輻射功率。調高之前請先確認法規上限。
#define RF_TX_POWER_DBM 20

// OCP（過電流保護）上限，單位 mA。SX1262 的裝置預設是 140 mA。
//
// 為什麼要自己設：RadioLib 的 SX126x::begin() 會寫入 setCurrentLimit(60.0)，
//   把 OCP 壓到 60 mA；而 SX126x::setOutputPower() 的流程是
//   「讀出目前 OCP → 呼叫 SetPaConfig → 把剛才讀到的值寫回」，
//   所以 SetPaConfig 本來會把 OCP 回復成裝置預設 140 mA，卻又被那個 60 蓋回去。
//   SX1262 在 +22 dBm 時的典型總消耗電流是 118 mA（Semtech AN1200.37, 3.3 V），
//   PA 電流被掐在 60 mA 的話，實際輸出就達不到設定的功率。
//   因此必須在 begin() 之後呼叫 setCurrentLimit(RF_OCP_MA) 設回來。
//   設好之後再呼叫 setOutputPower() 也會維持此值（因為它是讀了再寫回）。
//
// 調高 OCP 等於允許更大的 TX 突波電流（約 100 mA 以上，持續一個封包的
//   airtime，SF7/BW125 下 12-20 bytes 約 41-57 ms）。USB 供電沒問題，
//   電池或較弱的 LDO 要確認不會掉壓重開。
#define RF_OCP_MA 140.0f

// beacon 送出間隔（秒）。時間點對齊時鐘（當日秒數 % 間隔 == 0）。
// 必須能整除 86400（一天的秒數），這樣跨日時間隔才不會變。
// 常用值：10、15、20、30、60、120、300、600、900、1800、3600
#define BEACON_INTERVAL_S 20
#if (BEACON_INTERVAL_S < 1) || ((86400 % BEACON_INTERVAL_S) != 0)
#error "BEACON_INTERVAL_S 必須 >= 1 且能整除 86400"
#endif

// [autopoll x beacon] 輪詢間隔必須整除 beacon 間隔的跳數，兩者才會固定重合。
//
// 兩者都是從同一個 100 ms tick 推出來的：beacon 每 (BEACON_INTERVAL_S x 10) 跳、
//   輪詢每 APOLL_INTERVAL_100MS 跳。整除的時候它們每隔一段就落在同一跳上，而
//   主迴圈的旗標順序是 beacon(0x10) 排在輪詢(0x80) 之前、radio->transmit() 又是
//   阻塞式的，所以重合時會乾淨地序列化：beacon 先送完，poll 晚 41 ms 出去，
//   兩個都送得出去，誰也不會被吃掉。
//
// 不整除的話相位會慢慢漂移，beacon 遲早會落在「poll 已經送出、slave 的回應還在
//   空中」的那大約 100 ms 窗口裡。那時 master 一發射就蓋掉那個回應，而且因為自己
//   在發射，也收不到。以交握 97.8 ms、輪詢 2 秒估算，大約 5% 的 beacon 會這樣撞上，
//   也就是七分鐘左右掉一次 poll。
//
//   症狀會是 slvstat 的 miss 計數出現零星的 1、找不到原因，而且只在特定參數組合下
//   出現——這種 bug 幾個月後沒人查得出來，所以在編譯期擋掉。
//   目前 200 % 20 == 0 是巧合，不是保證。
#if (((BEACON_INTERVAL_S) * 10) % (APOLL_INTERVAL_100MS)) != 0
#error "APOLL_INTERVAL_100MS 必須整除 BEACON_INTERVAL_S x 10，否則 beacon 會漂移到 poll 交握中間撞掉回應"
#endif

// [beacon] 開機後要補發幾次 beacon。
//
// 為什麼需要：slave 一上電是從 00:00:00 開始數（param_init() 把計數歸零），要等到
//   收到第一個 beacon 才對得上。BEACON_INTERVAL_S 拉長到 600 秒之後，這個等待
//   最久是 10 分鐘，期間 slave 顯示的時間是錯的。開機補發就幾乎立刻對上。
//
// 設 1（預設）= 開機送一次。缺點是這一次如果掉包，slave 就要等完整一個
//   BEACON_INTERVAL_S。設 3 可以明顯降低這個風險，代價只有兩個封包的空中時間
//   （SF7/BW125 下每個 41 ms），所以如果實測發現 slave 偶爾要等很久，調成 3。
//   補發是連續幾秒各送一次，不是同一秒連送。
// 設 0 = 不補發，回到原本的行為。
//
// 注意：這只解決「master 開機」。如果是 master 已經在跑、單獨重開某一台 slave，
//   那台還是要等下一個週期性 beacon。
#define BEACON_BOOT_COUNT 1

// RTC 校正系統時鐘的時間點：每天 RTC_SYNC_HOUR_A 與 RTC_SYNC_HOUR_B 點的第 RTC_SYNC_MIN 分
#define RTC_SYNC_HOUR_A 0
#define RTC_SYNC_HOUR_B 12
#define RTC_SYNC_MIN    5
// 午夜過後第幾秒向 RTC 讀日期（留一點餘裕，避免 RTC 還沒跨日）
#define RTC_DATE_SEC    10

// SPI Defines
// We are going to use SPI 0, and allocate it to the following GPIO pins
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define SPI_PORT spi1
#define PIN_MISO 12
#define PIN_CS   13
#define PIN_SCK  10
#define PIN_MOSI 11

// I2C defines
// This example will use I2C0 on GPIO8 (SDA) and GPIO9 (SCL) running at 400KHz.
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define I2C_PORT i2c1
#define I2C_SDA 6
#define I2C_SCL 7

// UART defines
// By default the stdout UART is `uart0`, so we will use the second one
#define UART_ID uart1
#define BAUD_RATE 115200

// Use pins 4 and 5 for UART1
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define UART_TX_PIN 8
#define UART_RX_PIN 9

#define UART_EXT 21
// NSS pin
#define RADIO_CS_PIN 3
// DIO1 pin (中斷引腳)
#define RADIO_DIO1_PIN 20
// Reset pin
#define RADIO_RST_PIN 15
// Busy pin
#define RADIO_BUSY_PIN 2

//------ADC
// 分壓電阻配置 (單位: MΩ)
#define VOLTAGE_R1 1.5  // 下電阻 (連接 GND)
#define VOLTAGE_R2 1.0  // 上電阻 (連接外部電壓)

// 電壓校正係數 (根據實際測量調整)
// 計算方法: 校正係數 = 實際電壓 / 顯示電壓
// 例如: 實際 3.5V 顯示為 3.37V，則 校正係數 = 3.5 / 3.37 = 1.0386
#define VOLTAGE_CALIBRATION 1.0386  // 預設校正係數

#define GPIO_BTN_U_PIN 18
#define GPIO_BTN_D_PIN 19

#define MY_MID 0x02
#define MY_SID1 0x81
#define MY_SID2 0x83
//const char * days[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};

// time資料結構（使用 packed 避免記憶體對齊問題）
typedef struct {
    uint8_t sec;
    uint8_t min;
    uint8_t hour;
    uint8_t caldone;
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t dow;
//    uint32_t device_id;      // 裝置唯一 ID (4 bytes)
//    uint32_t u32data0;       //  (4 bytes)
//    uint32_t u32data1;          //  (4 bytes)
//    uint16_t checksum;       // CRC-16 校驗碼 (2 bytes)
} __attribute__((packed)) TimeData;  // 總共 14 bytes

// beacon資料結構（使用 packed 避免記憶體對齊問題）
typedef struct {
    uint8_t hdr;
    uint8_t length;
    uint8_t mid;
    uint8_t sid;
    uint8_t subcmd;
    uint8_t sec;
    uint8_t min;
    uint8_t hour;
    uint8_t fcnt;
    uint8_t data9;
    uint8_t data10;
    uint8_t data11;
//    uint32_t device_id;      // 裝置唯一 ID (4 bytes)
//    uint32_t u32data0;       //  (4 bytes)
//    uint32_t u32data1;          //  (4 bytes)
//    uint16_t checksum;       // CRC-16 校驗碼 (2 bytes)
} __attribute__((packed)) BcnData;  // 總共 14 bytes

// 感測器資料結構（使用 packed 避免記憶體對齊問題）
typedef struct {
    uint8_t hdr;
    uint8_t length;
    uint8_t mid;
    uint8_t sid;
    uint8_t subcmd;
    uint8_t addr;
    uint8_t data6;
    uint8_t data7;
//    uint32_t device_id;      // 裝置唯一 ID (4 bytes)
//    uint32_t u32data0;       //  (4 bytes)
//    uint32_t u32data1;          //  (4 bytes)
//    uint16_t checksum;       // CRC-16 校驗碼 (2 bytes)
} __attribute__((packed)) PollData;  // 總共 14 bytes

typedef struct {
    uint8_t dig100;
    uint8_t dig10;
    uint8_t dig1;
    uint8_t dot1;
    uint8_t dot10;
} __attribute__((packed)) dec5Dig;  // 總共  bytes

typedef struct {
    uint8_t dig100;
    uint8_t dig10;
    uint8_t dig1;
} __attribute__((packed)) dec3Dig;  // 總共  bytes

typedef struct {
    uint8_t rcv_ts;
    uint8_t sid;
    uint8_t temp[4];
    uint8_t humd[4];
    uint8_t rly;
    uint8_t adc0[4];
} __attribute__((packed)) slv_Data;  // 總共  bytes