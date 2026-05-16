cmake_minimum_required(VERSION 3.13)

# SDK の import shim 等が単一引数 FetchContent_Populate を使うため OLD を許可（CMake 3.30+）
if (POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif ()

# =============================================================================
# PS5 HID Keyboard Bridge — RP2350-USB-A
#
# 依存ピン留め（仕様書 14.1 / docs/01-pinned-versions.md）:
#   - Pico SDK     : tag 2.1.1   （CMake FetchContent、lib/tinyusb サブモジュール込み）
#   - Pico-PIO-USB : tag 0.7.2   （CMake FetchContent）
#   - TinyUSB      : Pico SDK 同梱（個別ピンしない）
# git submodule は使わない。pin は本ファイルの GIT_TAG が唯一の真実。
#
# 注意（Phase 2 ビルド検証で確定）:
#   - FetchContent で取得した SDK の lib/tinyusb が必要（無いと USB 無効化される）。
#   - RP2350 で旧 SDK は hcd_pio_usb.c の早期 return 除去が要る報告あり。要否は Phase 2 で確認し、
#     必要なら CMake パッチで吸収する（SDK/TinyUSB ソースの手編集はしない）。
# =============================================================================

set(PICO_SDK_GIT_TAG     "2.1.1" CACHE STRING "Pinned Pico SDK tag (spec 14.1)")
set(PICO_PIO_USB_GIT_TAG "0.7.2" CACHE STRING "Pinned Pico-PIO-USB tag (spec 14.1)")

# Waveshare RP2350-USB-A は RP2350A 汎用。pico2 ボード定義で代替（USB-A は PIO ホスト、後述）。
set(PICO_BOARD pico2 CACHE STRING "Target board")
set(PICO_PLATFORM rp2350 CACHE STRING "Target platform")

# --- Pico SDK を pinned tag で取得（lib/tinyusb サブモジュールを明示取得） ----------
# PICO_SDK_PATH を環境で与えた場合はそれを優先（ローカル既存 SDK 利用可）。
if (NOT DEFINED ENV{PICO_SDK_PATH} AND NOT PICO_SDK_PATH)
    include(FetchContent)
    FetchContent_Declare(pico_sdk
        GIT_REPOSITORY https://github.com/raspberrypi/pico-sdk
        GIT_TAG        ${PICO_SDK_GIT_TAG}
        GIT_SUBMODULES "lib/tinyusb"          # USB に必須。これが無いと SDK が USB を無効化する
        GIT_SUBMODULES_RECURSE FALSE          # tinyusb 配下の他 mcu は不要
        GIT_SHALLOW    TRUE
    )
    FetchContent_GetProperties(pico_sdk)
    if (NOT pico_sdk_POPULATED)
        message(STATUS "Fetching Pico SDK ${PICO_SDK_GIT_TAG} (with lib/tinyusb)")
        FetchContent_Populate(pico_sdk)
    endif ()
    set(PICO_SDK_PATH ${pico_sdk_SOURCE_DIR})
endif ()

include(pico_sdk_import.cmake)

# --- Pico-PIO-USB を pinned tag で「取得のみ」 --------------------------------
# CMakeLists の評価（pico_generate_pio_header 使用）は pico_sdk_init() 後でないと不可。
# ここでは source だけ取得し、add_subdirectory は init 後に行う。
include(FetchContent)
FetchContent_Declare(pico_pio_usb
    GIT_REPOSITORY https://github.com/sekigon-gonnoc/Pico-PIO-USB
    GIT_TAG        ${PICO_PIO_USB_GIT_TAG}
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(pico_pio_usb)
if (NOT pico_pio_usb_POPULATED)
    message(STATUS "Fetching Pico-PIO-USB ${PICO_PIO_USB_GIT_TAG}")
    FetchContent_Populate(pico_pio_usb)
endif ()
# SDK 同梱 TinyUSB の PIO ホスト層へ Pico-PIO-USB の場所を伝える（init より前に必要）
set(PICO_PIO_USB_PATH ${pico_pio_usb_SOURCE_DIR} CACHE PATH "Pico-PIO-USB source" FORCE)

project(ps5_kbd_bridge C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

# pico_sdk_init() 後なら pico_generate_pio_header が使える → ここで Pico-PIO-USB を追加
add_subdirectory(${pico_pio_usb_SOURCE_DIR} ${CMAKE_BINARY_DIR}/pico_pio_usb_build)

add_executable(ps5_kbd_bridge
    src/main.c
    src/usb_descriptors.c
    src/host_parser.c
)
target_include_directories(ps5_kbd_bridge PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

# USB-A ホスト D+ = GPIO12 / D- = GPIO13（公式回路図確定。docs/00-board-investigation.md）
target_compile_definitions(ps5_kbd_bridge PRIVATE
    PIO_USB_DP_PIN_DEFAULT=12
)

# Debug モード: `cmake -DBRIDGE_DEBUG=1` をコンパイラ定義へ伝播（既定 OFF=PS5 モード）。
# これが無いと #if BRIDGE_DEBUG が常に 0 となり CDC ログが入らない。
option(BRIDGE_DEBUG "Enable Debug-mode CDC enumeration log" OFF)
if (BRIDGE_DEBUG)
    target_compile_definitions(ps5_kbd_bridge PRIVATE BRIDGE_DEBUG=1)
    message(STATUS "BRIDGE_DEBUG=1 (Debug build: HID + CDC log)")
else ()
    message(STATUS "BRIDGE_DEBUG=0 (PS5 build: HID only)")
endif ()

# tinyusb_board（TinyUSB サンプル用 BSP / hw/bsp の family.c）はリンクしない。
# 本実装は board_init() を使わず pico_stdlib で自前初期化するため不要。
# （BSP は BOARD_TUH_RHPORT 等のボード定義を要求しビルド不能になる）
target_link_libraries(ps5_kbd_bridge PRIVATE
    pico_stdlib
    pico_unique_id
    tinyusb_device
    tinyusb_host
    pico_pio_usb
    hardware_pio
    hardware_dma
)

# SDK 同梱 TinyUSB の hcd_pio_usb.c が pio_usb.h を見つけられるよう include を伝播
if (TARGET tinyusb_host AND TARGET pico_pio_usb)
    target_link_libraries(tinyusb_host INTERFACE pico_pio_usb)
endif ()

# UF2 / ELF / map 等を生成
pico_add_extra_outputs(ps5_kbd_bridge)

# PS5 モードでは CDC を出さない（仕様書 10.1）。stdio は UART/CDC とも既定無効。
pico_enable_stdio_usb(ps5_kbd_bridge 0)
pico_enable_stdio_uart(ps5_kbd_bridge 0)
