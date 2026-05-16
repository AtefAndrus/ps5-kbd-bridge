// USB Device 記述子（USB-C / PS5・PC 側）
//   PS5 モード   : 単一 HID Boot Keyboard のみ（仕様書 6.2 / 22.1）
//   Debug モード : 上記 + CDC（ログ用、複合）。BRIDGE_DEBUG=1 で有効
//
// TODO(spec 22.1): VID/PID は実装時に「汎用キーボードとして矛盾のない固定値」を確定し
//   docs に記録する。下記は確定前のプレースホルダ。
#include "tusb.h"
#include "pico/unique_id.h"

#define USB_VID   0xCAFE   // PLACEHOLDER — 仕様書 22.1 で確定すること
#define USB_PID   0x4001   // PLACEHOLDER
#define USB_BCD   0x0200

// ---------- Device Descriptor ----------
static const tusb_desc_device_t desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = USB_BCD,
    .bDeviceClass       = 0x00,           // インタフェース単位でクラス指定
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01
};

const uint8_t *tud_descriptor_device_cb(void) {
    return (const uint8_t *) &desc_device;
}

// ---------- HID Report Descriptor ----------
// Report ID 無し = 8 バイト Boot Keyboard（仕様書 7 / 22.1）
static const uint8_t desc_hid_report[] = {
    TUD_HID_REPORT_DESC_KEYBOARD()
};

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance) {
    (void) instance;
    return desc_hid_report;
}

// ---------- Configuration Descriptor ----------
enum {
    ITF_NUM_HID = 0,
#if BRIDGE_DEBUG
    ITF_NUM_CDC,
    ITF_NUM_CDC_DATA,
#endif
    ITF_NUM_TOTAL
};

#define EPNUM_HID        0x81
#define EPNUM_CDC_NOTIF  0x82
#define EPNUM_CDC_OUT    0x03
#define EPNUM_CDC_IN     0x83

#if BRIDGE_DEBUG
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN + TUD_CDC_DESC_LEN)
#else
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)
#endif

static const uint8_t desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),

    // Boot Keyboard: Boot Interface Subclass / Keyboard Protocol / Interrupt IN 1 本
    TUD_HID_DESCRIPTOR(ITF_NUM_HID, 0, HID_ITF_PROTOCOL_KEYBOARD,
                       sizeof(desc_hid_report), EPNUM_HID,
                       CFG_TUD_HID_EP_BUFSIZE, 5),

#if BRIDGE_DEBUG
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, EPNUM_CDC_NOTIF, 8,
                       EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
#endif
};

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    (void) index;
    return desc_configuration;
}

// ---------- String Descriptors ----------
enum { STRID_LANGID = 0, STRID_MANUFACTURER, STRID_PRODUCT, STRID_SERIAL };

static const char *string_desc_arr[] = {
    (const char[]){0x09, 0x04},   // 0: English (0x0409)
    "ps5-kbd-bridge",             // 1: Manufacturer
    "PS5 HID Keyboard Bridge",    // 2: Product
    NULL,                         // 3: Serial（チップ固有 ID から生成）
    "Bridge Debug CDC",           // 4: CDC（Debug のみ）
};

static uint16_t desc_str[32 + 1];

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void) langid;
    size_t chr_count;

    switch (index) {
        case STRID_LANGID:
            memcpy(&desc_str[1], string_desc_arr[0], 2);
            chr_count = 1;
            break;

        case STRID_SERIAL: {
            pico_unique_board_id_t uid;
            pico_get_unique_board_id(&uid);
            chr_count = 0;
            for (int i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; i++) {
                for (int n = 0; n < 2; n++) {
                    uint8_t nib = (uid.id[i] >> (n == 0 ? 4 : 0)) & 0xf;
                    desc_str[1 + chr_count++] = (uint16_t)(nib < 10 ? '0' + nib : 'A' + nib - 10);
                }
            }
            break;
        }

        default:
            if (index >= TU_ARRAY_SIZE(string_desc_arr)) return NULL;
            {
                const char *str = string_desc_arr[index];
                chr_count = strlen(str);
                if (chr_count > 31) chr_count = 31;
                for (size_t i = 0; i < chr_count; i++) desc_str[1 + i] = str[i];
            }
            break;
    }

    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return desc_str;
}
