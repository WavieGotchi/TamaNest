idf_component_register(
    SRCS "main.c" "rtc_pcf85063.c" "battery_axp2101.c" "wifi_update.c" "file_server.c" "font_p2_woff2.c" "dlc.c" "t18_bench.c" "t18_game.c" "t18_ble.c" "battery_lcd154.c" "classic_game.c" "classic/mini191x.c" "classic/v3/v3cpu.c" "classic/t7/t7.c" "classic/t7/t7_cpu.c" "classic/t7/t7_memory.c" "classic/t7/t7_eeprom.c" "classic/t7/t7_sound.c" "classic/t7/figure_data.c" "classic/t7/tn_t7_port.c" "classic/friends_link.c" "skin_img.c" "motion.c"
    INCLUDE_DIRS "."
    LDFRAGMENTS "classic.lf"
    REQUIRES tama_core t18_core fatfs esp_timer esp_partition nvs_flash esp_driver_gpio perfmon esp_pm esp_driver_usb_serial_jtag app_update esp_wifi esp_netif esp_event esp_http_client mbedtls esp_http_server dns_server bt esp_adc
)

# Developer build (battery diary, flash-save records, traces) without editing main.c: idf.py -DTAMANEST_DEV=1 ...
if(TAMANEST_DEV)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_DEVLOG=1)
endif()
if(TAMANEST_MPTEST)   # 2026-12-05: one-time memory protection test at start-up (must end in a protection fault)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_MPTEST=1)
endif()
if(TAMANEST_SNAP)   # quick menu SNAPSHOT items (RAM + screen to SD:/snaps, for finding pet data addresses)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_RAMDUMP=3)
endif()

# 2026-12-03: the firmware is built for size (room for Bluetooth); main keeps -O2 (screen conversion, sound, emulator glue)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
idf_component_get_property(LVGL_LIB lvgl__lvgl COMPONENT_LIB)
target_compile_options(
    ${LVGL_LIB}
    PRIVATE
        -DLV_LVGL_H_INCLUDE_SIMPLE
        -Wno-attributes
)
if(TAMANEST_AUTOTEST)   # 2026-12-03: starts roms/on_magic_en.bin by itself, presses C every 1.5 s (with and without screen updates), no save
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_AUTOTEST=${TAMANEST_AUTOTEST})
endif()
if(TAMANEST_MENUSHOT)   # 2026-12-07: README screenshots - a menu shown unchanged for 3 s is printed over USB (MSHOT lines)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_MENUSHOT=1)
endif()
if(TAMANEST_T18BENCH)   # T18 (Meets/On) speed test at start-up, ROM in SD:/t18/
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_T18BENCH=1)
endif()
# Connection v3 core (Paramix Studio): the deferred-timer path, as Paramix ships it
set_source_files_properties(classic/v3/v3cpu.c PROPERTIES COMPILE_OPTIONS "-DV3_TMFAST;-Wno-parentheses")
set_source_files_properties(classic/t7/t7.c classic/t7/t7_cpu.c classic/t7/t7_memory.c classic/t7/t7_eeprom.c classic/t7/t7_sound.c classic/t7/figure_data.c classic/t7/tn_t7_port.c PROPERTIES COMPILE_OPTIONS "-Wno-error;-Wno-unused-variable;-Wno-unused-function;-O2"
    # Paramix ESP options (as Paramix t7/src/app/build.sh and Rurounik's port): small buffers, no trace, game clock in real time at 3.03 MHz
    COMPILE_DEFINITIONS "T7_FASTRUN;T7_VIDEO_CYCLES;T7_NO_SYNTH;T7_STOP;T7_STOP_KEYACT=4000000u;T7_PW_FIX;SPI_TRACE_MAX=1;T7_SND_RING=256u;T7_SND_SYN_N=4u;T7_TBH_RATE=1515150u;T7_HOT=")
