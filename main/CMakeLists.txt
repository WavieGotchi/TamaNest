# Pokemon mini (2026-12-13): PokeMini by JustBurn (GPL-3.0-or-later), the source Rurounik pinned for his port, with his two
# changed files in classic/pokemini/generated (PokeMini.c: memory in PSRAM; MinxAudio.c: his AUDIO modes) and his
# wrapper pmmini_core.c. Only the files PokeMini needs on the device (its file / libretro helpers included).
set(PM "classic/pokemini")
set(TN_PMMINI_SOURCES
    "${PM}/freebios/freebios.c" "${PM}/source/CommandLine.c" "${PM}/source/Hardware.c" "${PM}/source/Joystick.c"
    "${PM}/generated/MinxAudio_enhanced08.c" "${PM}/source/MinxColorPRC.c" "${PM}/source/MinxCPU_CE.c" "${PM}/source/MinxCPU_CF.c"
    "${PM}/source/MinxCPU_SP.c" "${PM}/source/MinxCPU_XX.c" "${PM}/source/MinxCPU.c" "${PM}/source/MinxIO.c" "${PM}/source/MinxIRQ.c"
    "${PM}/source/MinxLCD.c" "${PM}/source/MinxPRC.c" "${PM}/source/MinxTimers.c" "${PM}/source/Multicart.c" "${PM}/source/PMCommon.c"
    "${PM}/generated/PokeMini_psram07.c" "${PM}/source/Video_x1.c" "${PM}/source/Video_x2.c" "${PM}/source/Video_x3.c"
    "${PM}/source/Video_x4.c" "${PM}/source/Video_x5.c" "${PM}/source/Video_x6.c" "${PM}/source/Video_x7.c" "${PM}/source/Video.c"
    "${PM}/resource/PokeMini_ColorPal.c"
    "${PM}/libretro/libretro-common/compat/compat_posix_string.c" "${PM}/libretro/libretro-common/compat/compat_snprintf.c"
    "${PM}/libretro/libretro-common/compat/compat_strcasestr.c" "${PM}/libretro/libretro-common/compat/compat_strl.c"
    "${PM}/libretro/libretro-common/compat/fopen_utf8.c" "${PM}/libretro/libretro-common/encodings/encoding_utf.c"
    "${PM}/libretro/libretro-common/file/file_path.c" "${PM}/libretro/libretro-common/file/file_path_io.c"
    "${PM}/libretro/libretro-common/streams/file_stream.c" "${PM}/libretro/libretro-common/streams/file_stream_transforms.c"
    "${PM}/libretro/libretro-common/streams/memory_stream.c" "${PM}/libretro/libretro-common/string/stdstring.c"
    "${PM}/libretro/libretro-common/time/rtime.c" "${PM}/libretro/libretro-common/vfs/vfs_implementation.c"
    "${PM}/pmmini_core.c")
idf_component_register(
    SRCS "main.c" "mix_air.c" "mix_now.c" "wg_panel.c" "rtc_pcf85063.c" "battery_axp2101.c" "wifi_update.c" "file_server.c" "png_out.c" "gif_out.c" "gif_in.c" "font_p2_woff2.c" "dlc.c" "t18_bench.c" "t18_game.c" "t18_ble.c" "t18_nest_link.c" "tn4u_ble.c" "battery_lcd154.c" "classic_game.c" "classic/mini191x.c" "classic/v3/v3cpu.c" "classic/ura/vintage_uracpu.c" "classic/t7/t7.c" "classic/t7/t7_cpu.c" "classic/t7/t7_memory.c" "classic/t7/t7_eeprom.c" "classic/t7/t7_sound.c" "classic/t7/figure_data.c" "classic/t7/tn_t7_port.c" "classic/friends_link.c" "classic/cls_pet.c" "classic/dpower/dpower_port.cpp" "classic/devil/devil_bridge.cpp" ${TN_PMMINI_SOURCES} "skin_img.c" "jpg_thumb.c" "motion.c" "irlink.c" "food_rom.c" "poop_paint.c" "report.c" "settings_backup.c"
    INCLUDE_DIRS "."
    LDFRAGMENTS "classic.lf"
    REQUIRES dmc tama_core t18_core tcp_transport esp-tls fatfs esp_timer esp_partition nvs_flash esp_driver_gpio perfmon esp_pm esp_driver_usb_serial_jtag app_update esp_wifi esp_netif esp_event esp_http_client mbedtls esp_http_server dns_server bt esp_adc
)

# 2026-12-29 NestManager: the web page (main/web/nest.html) is compressed at build time and built into the firmware;
# file_server.c sends it as it is (Content-Encoding: gzip)
idf_build_get_property(TN_PY PYTHON)
set(NEST_GZ "${CMAKE_CURRENT_BINARY_DIR}/nest.html.gz")
add_custom_command(OUTPUT ${NEST_GZ}
    COMMAND ${TN_PY} -c "import gzip,sys;d=open(sys.argv[1],'rb').read();open(sys.argv[2],'wb').write(gzip.compress(d,9,mtime=0))"
            "${CMAKE_CURRENT_SOURCE_DIR}/web/nest.html" ${NEST_GZ}
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/nest.html" VERBATIM)
add_custom_target(nest_page DEPENDS ${NEST_GZ})
target_add_binary_data(${COMPONENT_LIB} ${NEST_GZ} BINARY DEPENDS nest_page)

# 2026-12-28 crash reports: our hook runs inside ESP-IDF's crash handler first (main/report.c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")

# Developer build (battery diary, flash-save records, traces) without editing main.c: idf.py -DTAMANEST_DEV=1 ...
if(TAMANEST_DEV)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_DEVLOG=1)
endif()
if(TAMANEST_CRASHTEST)   # 2026-12-28: one-time crash report test (crashes on purpose, then prints crash.txt)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_CRASHTEST=1)
endif()
if(TAMANEST_MPTEST)   # 2026-12-05: one-time memory protection test at start-up (must end in a protection fault)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_MPTEST=1)
endif()
# 2026-12-31: Digivice games in the lists (only with -DTAMANEST_DIGIVICE=1, also in developer builds: room for online play). Without them the Digivice emulator is not
# built at all (components/dmc uses digivice_lite.cpp: ~144 KB of app space for online play)
if(DEFINED TAMANEST_DIGIVICE)
    set(TN_DV ${TAMANEST_DIGIVICE})
else()
    set(TN_DV 0)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_DIGIVICE=${TN_DV})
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
if(TAMANEST_TESTWIFI)   # 2027-01-01 developer: a local header with a network for a board that has none (never in git)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TESTWIFI_H="${TAMANEST_TESTWIFI}")
endif()
if(TAMANEST_TESTHOST)   # 2027-01-01 developer: the two-board test server (AUTOTEST 22), e.g. -DTAMANEST_TESTHOST=10.0.0.2:8123
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TESTHOST="${TAMANEST_TESTHOST}")
endif()
if(TAMANEST_AUTOTEST)   # 2026-12-03: starts roms/on_magic_en.bin by itself, presses C every 1.5 s (with and without screen updates), no save
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_AUTOTEST=${TAMANEST_AUTOTEST})
endif()
if(TAMANEST_BRIGHT)   # 2026-12-30: test boards - sets BRIGHTNESS to this value (5..100) once at start-up and saves it
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_SET_BRIGHT=${TAMANEST_BRIGHT})
endif()
if(TAMANEST_TOURFAM)   # 2026-12-30: memory tour (AUTOTEST 10) with up to 3 games of one ROM family only (4 = Digimon Color)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TOUR_FAM=${TAMANEST_TOURFAM})
endif()
if(TAMANEST_TOURGROW)   # 2026-12-30: memory tour: Digimon Color EZGROW on the board (saves copied first and put back)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TOUR_GROW=1)
endif()
if(TAMANEST_TOURNAME)   # 2026-12-30: memory tour: only games whose file name contains this text (with TAMANEST_TOURFAM)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TOUR_NAME="${TAMANEST_TOURNAME}")
endif()
if(TAMANEST_ST24PS)   # 2027-01-02: self-test 24 with only the P's recipe and screen timeout
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_ST24_PS=1)
endif()
if(TAMANEST_STBREEDER)   # 2026-12-31: self-test (AUTOTEST 17) with only Pokemon Breeder
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_ST_BREEDER=1)
endif()
if(TAMANEST_TOURQUICK)   # 2026-12-29: memory tour (AUTOTEST 10) with only one Meets/On game + CHECK ONLINE
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TOUR_QUICK=1)
endif()
if(TAMANEST_TOURFULL)    # 2026-12-30: memory tour of every game on the card (default: one game per kind)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_TOUR_FULL=1)
endif()
if(TAMANEST_MENUSHOT)   # 2026-12-07: README screenshots - a menu shown unchanged for 3 s is printed over USB (MSHOT lines)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_MENUSHOT=1)
endif()
if(TAMANEST_T18BENCH)   # T18 (Meets/On) speed test at start-up, ROM in SD:/t18/
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TL_T18BENCH=1)
endif()
# Connection v3 core (Paramix Studio): the deferred-timer path, as Paramix ships it
set_source_files_properties(classic/devil/devil_bridge.cpp PROPERTIES COMPILE_OPTIONS "-O2;-Wno-error")
set_source_files_properties(classic/v3/v3cpu.c classic/ura/vintage_uracpu.c PROPERTIES COMPILE_OPTIONS "-DV3_TMFAST;-Wno-parentheses")
set_source_files_properties(classic/t7/t7.c classic/t7/t7_cpu.c classic/t7/t7_memory.c classic/t7/t7_eeprom.c classic/t7/t7_sound.c classic/t7/figure_data.c classic/t7/tn_t7_port.c PROPERTIES COMPILE_OPTIONS "-Wno-error;-Wno-unused-variable;-Wno-unused-function;-O2"
    # Paramix ESP options (as Paramix t7/src/app/build.sh and Rurounik's port): small buffers, no trace, game clock in real time at 3.03 MHz
    COMPILE_DEFINITIONS "T7_FASTRUN;T7_VIDEO_CYCLES;T7_NO_SYNTH;T7_STOP;T7_STOP_KEYACT=4000000u;T7_PW_FIX;SPI_TRACE_MAX=1;T7_SND_RING=256u;T7_SND_SYN_N=4u;T7_TBH_RATE=1515150u;T7_HOT=")
# Pokemon mini: its include folders and build options (as Rurounik's port: libretro build, PokeMini's own 44.1 kHz)
target_include_directories(${COMPONENT_LIB} PRIVATE "${PM}/source" "${PM}/resource" "${PM}/freebios" "${PM}/libretro"
    "${PM}/libretro/libretro-common/include")
set_source_files_properties(${TN_PMMINI_SOURCES} PROPERTIES COMPILE_DEFINITIONS "__LIBRETRO__;MINX_AUDIOFREQ=44100;MINX_AUDIOINC=184969"
    COMPILE_OPTIONS "-Wno-error;-O2")
