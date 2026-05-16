// TinyUSB 構成
//   Device (rhport0, RP2350 ネイティブ USB / USB-C) : Boot Keyboard 単独
//       …Debug モード時のみ CDC ログを追加（PS5 モードでは複合化しない。仕様書 10 / 22.1）
//   Host   (rhport1, Pico-PIO-USB / USB-A)          : HID（8BitDo ドングル）
#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

// Debug ビルドは -DBRIDGE_DEBUG=1 で切替（既定 = PS5 モード = CDC 無効）
#ifndef BRIDGE_DEBUG
#define BRIDGE_DEBUG 0
#endif

// ---------- 共通 ----------
#define CFG_TUSB_MCU                 OPT_MCU_RP2040   // RP2350 も rp2040 ファミリ portable を使用
#define CFG_TUSB_OS                  OPT_OS_PICO

#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif
#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN           __attribute__ ((aligned(4)))
#endif

// ---------- Device : RP2350 ネイティブ USB (rhport 0) ----------
#define CFG_TUD_ENABLED              1
#define CFG_TUD_MAX_SPEED            OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE       64

#define CFG_TUD_HID                  1                 // Boot Keyboard
#define CFG_TUD_CDC                  (BRIDGE_DEBUG ? 1 : 0)
#define CFG_TUD_MSC                  0
#define CFG_TUD_MIDI                 0
#define CFG_TUD_VENDOR               0

#define CFG_TUD_HID_EP_BUFSIZE       16
#if BRIDGE_DEBUG
#define CFG_TUD_CDC_RX_BUFSIZE       256
#define CFG_TUD_CDC_TX_BUFSIZE       256
#endif

// ---------- Host : Pico-PIO-USB (rhport 1) ----------
#define CFG_TUH_ENABLED              1
#define CFG_TUH_RPI_PIO_USB          1                 // USB-A を PIO ホスト化（D+ = GPIO12）
#define CFG_TUH_MAX_SPEED            OPT_MODE_FULL_SPEED

#define CFG_TUH_HUB                  0                 // 初期版 Hub 非対応（仕様書 6.1）
#define CFG_TUH_DEVICE_MAX           1                 // 1 台のみ（仕様書 6.1）
#define CFG_TUH_HID                  4                 // composite/複数 IF を読む余地（仕様書 8.2）
#define CFG_TUH_HID_EPIN_BUFSIZE     64
#define CFG_TUH_HID_EPOUT_BUFSIZE    64
#define CFG_TUH_ENUMERATION_BUFSIZE  256

#ifdef __cplusplus
}
#endif

#endif // _TUSB_CONFIG_H_
