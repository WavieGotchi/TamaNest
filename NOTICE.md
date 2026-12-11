# TamaNest: authors and licences

TamaNest (https://github.com/WavieGotchi/TamaNest) is free software under the GNU General Public License, version 3 (see [LICENSE](LICENSE)).

Copyright (C) 2026 WavieGotchi (https://github.com/WavieGotchi)

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, version 3, with the additional terms below. This program is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

TamaNest contains no game ROMs. Tamagotchi is a trademark of Bandai; TamaNest is not affiliated with or endorsed by Bandai.

Parts of TamaNest are based on the work of other people. Their copyright and licences stay in force.

## Emulator core (`components/tama_core`)

- **TamaEmu** by maragotchi, https://github.com/maragotchi/tamaemu, GNU GPL version 3
  (`components/tama_core/LICENSE-tamaemu`). The S1C33 core, the LCD (`tc_lcd.c`) and the 4U PN512 stub follow TamaEmu.
- **Paramix Studio** by mameise, https://github.com/mameise/Paramix-Studio, GNU GPL version 3 or later: the embedded C core TamaNest started from (itself derived
  from tamaemu), and the pet-data table used by EZTOOLS and the custom status bars.
- **DLC** (`main/dlc.c`): the store tables, record format and routing follow TamaEmu's `tools/dlc.c`.
- Changes for TamaNest: the generated threaded interpreter (`gen_turbo.py` -> `tc_turbo.c`), native graphics and
  drawing routines (`tc_hle.c`), timing, audio, save and flash-page handling, and the ESP32-S3 host (`main/`).

## Meets/On core (`components/t18_core`)

- **T18 core of Paramix Studio** (from the T18Emu app) by mameise, https://github.com/mameise/Paramix-Studio, GNU GPL
  version 3 or later: the ARM7TDMI and GPEL3101A system emulation for the Tamagotchi Meets / On firmware.
- Changes for TamaNest: the translator to ESP32 code (`t18xjit.c`), faster interpreter paths, native routines for
  the firmware's polling, flash and delay loops (`t18cpu.c`), reading the ROM from TamaNest's ROM store, and the
  ESP32-S3 host (`main/t18_game.c`, `main/t18_ble.c`).

## Classic core (`main/classic`)

- **E0C6200 interpreter** (`main/classic/epson6200.h`) by **Rurounik** (TamaNest contribution of 2026-12-06, GNU GPL
  version 3), used unchanged (their newer version of 2026-12-08, with the link pin for battles and a buzzer fix): the
  CPU and peripherals of the Epson E0C6200 family for the classic Tamagotchi and Digimon toys, based on
  **BrickEmuPy** by azya52 (https://github.com/azya52/BrickEmuPy, `E0C6200.py`, CC0 1.0).
- **Digimon battles** (`main/classic/classic_dm_link.h`) by **Rurounik**, used unchanged: two E0C6200 cores wired
  together on the toys' link pin. The opponents (`classic_dm_opponents.h`) are not shipped: TamaNest makes them at
  run time from the player's own Digimon ROMs, following Rurounik's set-up.
- **Classic sound profiles** (`main/classic/classic_audio.h`, the AUDIO setting's FILTERED and ENHANCED) by **Rurounik**,
  used with the changes noted at the top of the file.
- **Friends link** (`main/classic/t7/friends_bump22.h`, `friends_v8_*.h`) by **Rurounik** (from their Friends V8 work,
  GNU GPL version 3): Bump, and the visits, exchanges, BFF and Special connections with a friend made from the game's
  own data. Used with these changes, marked in the files: no font or character pictures are shipped (TamaNest draws
  the friend list in its own menus and reads the game's sample names and character pictures from the player's ROM),
  and the hooks in the core (`t7_run.inc`, `t7.c`, `tn_t7_port.c`) and the board glue (`main/classic/friends_link.c`)
  are TamaNest's adaptation of Rurounik's.
- **GPL191X interpreter** (`main/classic/mini191x.c`, `.h`) by **Rurounik** (TamaNest contribution, GNU GPL version 3),
  used unchanged (their newer version of 2026-12-08, with the D-Tector's step timer and Wave inputs): the General
  Plus GPL191X of the Tamagotchi Mini (2017) and the Digimon D-Tector, based on
  BrickEmuPy's GPL191X model by azya52 (CC0 1.0).
- **Connection V3 core** (`main/classic/v3`) from **Paramix Studio** (V3Emu) by mameise, GNU GPL version 3 or later,
  used unchanged: the Sunplus SPLB32 and its EEPROM, ported by mameise from BrickEmuPy's `SPLB32.py` and
  `HT24LC08.py` by azya52 (CC0 1.0).
- **Tama-Go / Friends core** (`main/classic/t7`) from **Paramix Studio** (T7Emu) by mameise, GNU GPL version 3 or later,
  with one fix by TamaNest (a save now keeps the CPU's flags, `t7.c` / `t7_cpu.c`, marked "TamaNest 2026-12-07") and
  Rurounik's hooks for Tama-Go figures and Friends Bump (`t7_memory.c`, `t7_run.inc`, marked): a C port of the JavaScript emulator **tamago** by asterick (https://github.com/asterick/tamago,
  declared under the BSD licence; the notes in the source files stay). Built with Paramix's own ESP32 options. The
  adapter that runs it without the Paradise's file system (`tn_t7_port.c`, `.h`, `tn_6502_api.h`) is by **Rurounik**.
- **Icons of the Connection V3, Tama-Go and Friends** (`main/classic/paramix_icons.h`): the 20x20 icons drawn by
  mameise for Paramix Studio, GNU GPL version 3 or later, used unchanged.
- TamaNest's own: the glue and picture (`main/classic_game.c`), the icon art of the other classic toys
  (`main/classic/classic_icons.h`) and skins.

## Contributions

- **Rurounik**: the classic toys (CLASSIC TMGC: the E0C6200 and GPL191X cores and the T7 adapter above, ROM list and
  key mapping from their 2026-12-06 handoff, and the D-Tector's inputs: the step detector, followed in TamaNest's own
  `main/main.c`, and the light sensor / trigger on the two halves of the touch screen), their 2026-12-08 handover
  (Digimon battles, Tama-Go figures, Friends Bump, the classic sound profiles and palette sets, case taps, the
  Connection V3 restart that keeps the pet, and the Meets/On drawing improvements that TamaNest followed in
  `components/t18_core/t18hle.c`), and (TamaNest contribution of 2026-12-03, GNU GPL version 3): the design of the MyMeets Bluetooth bridge
  (a NimBLE peripheral "TMGC_meets", followed in TamaNest's own `main/t18_ble.c`), the button queue for Meets/On, the
  radio-module delay loops and the location of the flash byte loop that TamaNest runs natively (`t18cpu.c`), and for
  the Waveshare ESP32-S3-LCD-1.54: the pin map (checked against Waveshare's examples) and keeping the LCD's pins
  set up during light sleep (`bsp/esp32_s3_touch_lcd_1_54`).
  Their December 2026 display and Wi-Fi work (TamaNest 1.7.0): the MATRIX and STRIPE patterns of LCD EFFECT, the
  safer Meets/On start (memory checks before the translator runs, a save that cannot be loaded is left untouched),
  the Wi-Fi scan / connect retries, the Meets/On stable-picture and room-buffer improvements (`main/t18_game.c`) and
  the LCD 1.54's batched screen sending; and the Friends link (see Classic core).

## Fonts

- **Press Start 2P** by codeman38 (Cody "CodeMan38" Boisclair), SIL Open Font License 1.1 (`main/font_menu.h`, and a
  cut-down copy for TamaNest's own web pages in `main/font_p2_woff2.c`).
- **Silkscreen** by Jason Kottke, SIL Open Font License 1.1 (`main/font_small.h`).

## Other components

- **Board support** for the Waveshare ESP32-S3-Touch-AMOLED-2.16, Waveshare, Apache License 2.0 (`bsp/`, with changes listed in `bsp/README.md`).
- **Board support** for the Waveshare ESP32-S3-LCD-1.54 (`bsp/esp32_s3_touch_lcd_1_54`): written for TamaNest, Apache
  License 2.0, with pins and panel set-up from Waveshare's examples (github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54).
- **ESP-IDF**, **esp_tinyusb**, **esp_lvgl_adapter** and other Espressif components, Apache License 2.0.
- **LVGL**, MIT License, including Project Nayuki's **QR Code generator** library (MIT License), used for the QR
  codes on the Wi-Fi screens.
- **DNS server** for phone setup (`components/dns_server`), from Espressif's ESP-IDF captive portal example,
  Unlicense OR CC0-1.0 (changed: task stack in PSRAM, clean shutdown).
- **ESP Web Tools** (installer page, loaded from a CDN), Apache License 2.0.
- **web-serial-polyfill** by Google LLC (installer page on Android, `web/web-serial-polyfill.js`), Apache License 2.0.

The pixel art drawn for TamaNest (menu icons, loading eggs, battery, low-battery character) is part of TamaNest and
under the same licence.

## Additional terms (GNU GPL version 3, section 7)

These terms apply to the parts of TamaNest written for TamaNest (not to the code of TamaEmu or Paramix Studio,
which keep their own licences). Anyone who conveys TamaNest, modified or not, must:

1. **Keep the attributions** (section 7(b)): the "About & Credits" screen, from the TamaNest main menu, and the credits in this file and in the README must
   stay, naming the TamaNest authors (**WavieGotchi**), **TamaEmu by maragotchi** and **Paramix Studio by mameise**, with the link to the
   source code of the version being conveyed.
2. **Mark modified versions** (section 7(c)): a modified version must say clearly, on its About screen and in its
   documentation, that it has been changed from the original TamaNest, and must not present itself as the original.
3. **Not use the name** (section 7(e)): no rights to the name "TamaNest" or its logo are granted. A modified version
   must use a different name; it may say that it is based on TamaNest.

These terms add to the GPL; they do not limit anyone's right under the GPL to copy, change and share the software,
including commercially, as long as the source code is provided.
