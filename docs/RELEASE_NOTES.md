# TamaNest 1.7.0

## Thank you, Rurounik

A lot of this release is **Rurounik**'s work again: the Friends link, the new LCD EFFECT patterns, the safer Meets/On
start, the Wi-Fi retries and the faster screen on the LCD 1.54. I brought it into TamaNest and tested it on both
boards. Thank you, Rurounik!

## New

- **Friends link (Tamagotchi Friends):** EXCHANGE, BFF, VISIT and SPECIAL now work without a second toy. In the game's
  connection menu TamaNest shows a list instead of the radio: meet a new friend, or one you have met before (with
  their friendship level). Quick menu > GAME > BUMP LIMIT can lift the game's daily limit.
- **LCD EFFECT** replaces LCD SHADER (SETTINGS > SCREEN, or the quick menu's DISPLAY): OFF, GRID, MATRIX or STRIPE,
  each explained on screen. MATRIX (dark gaps between the pixels, like the real screens) is the new default on the
  AMOLED 2.16; if you had changed LCD SHADER before, your choice is kept. INTENSITY (1X, 2X, 3X) sets how strong the
  pattern is, and the effect now covers the shell, the status bars, the battery and the clock too.
- **Quick menu tidied up:** BRIGHTNESS, SOUND, then DISPLAY (size, LCD effect, saturation, palette, buttons),
  BORDER (shell, status bars, border clock, battery) and GAME (audio, game speed, fast menus or screen off). Each
  one only lists what the game you are playing uses. MENU BAR, LOADING and THEME are only in SETTINGS > SCREEN now.

## Improvements

- **ENHANCED sound is the new default** for every game (quick menu > GAME > AUDIO). If you had picked FILTERED
  for a game, it stays; ORIGINAL is still there if you prefer the plain buzzer.
- **Plus Color minigames** now run at the real toy's speed (they ran about twice as fast). This also applies to
  Hexagontchi.
- **Smoother screen on the AMOLED 2.16:** game pictures reach the screen about twice as fast.
- **Meets/On/Some:** a safer start (a save that cannot be loaded is left untouched and you are told), and steadier
  pictures.
- **Wi-Fi:** finding networks and connecting try again by themselves when memory is short.
- **LCD 1.54:** faster screen updates.

## Known issues

- **Meets/On/Some after MyMeets (LCD 1.54):** receiving an item can be slow again (around a minute and a half of PLEASE WAIT),
  and TamaNest restarts when you leave the game afterwards. Your game is saved before the restart. A fix is on the
  way.

## Removed

- **DISPLAY (AUTHENTIC / BALANCED / SMOOTH)** and **TIMING**: every game now uses the smooth setting, which looked
  best in every test.

<br>

# TamaNest 1.6.2

## Fixes

- **Tamagotchi P's English patches:** Mr. Blinky's English patches now install completely. Before, patches 3 and 4
  ran out of room and the game could end up broken. TamaNest now has room for 2 MB of changes
  to a game's flash memory (it was 1 MB), and only uses the memory a game actually needs. If a game ever does run out
  of room, the NOT SAVED screen now says so, and your last good save is kept.
- **Date in iD L and P's:** the date now follows TamaNest's clock for every pet. Before, it was only corrected for
  some pets, so many players saw the time update but not the date. The 4U now follows the date too.

**Patching tip:** the patches take about a minute and a half each on TamaNest. The P's holds only two destinations
at a time, so remove EP001 and EP002 in the DLC menu before adding EP003 and EP004. Patching changes your pet's
game permanently, so it is worth keeping a copy of your save first.

<br>

# TamaNest 1.6.1

## A big thank you to Rurounik

1.6.1 is a small fix on top of 1.6.0, and most of 1.6.0 is **Rurounik**'s work. They built and researched the Digimon
battles, Tama-Go figures, Friends Bump, the AUDIO modes, the classic palettes, case taps, the Connection V3 restart and
the new D-Tector inputs, and shared the ideas behind the faster Meets/On drawing. I brought their work over into
TamaNest and tested it on both boards. Thank you, Rurounik! See the 1.6.0 notes below for everything that is new.

## Fixes

- **Online updates:** CHECK ONLINE could keep downloading the update over and over, mostly on the LCD 1.54 after
  playing a few games. Fixed for future updates.

**Updating to 1.6.1 itself:** if CHECK ONLINE keeps downloading, turn TamaNest off and on again (home menu > POWER
OFF), then go straight to SETTINGS > UPDATE > CHECK ONLINE before starting a game. You can also update from the
installer page or the SD card.

<br>

# TamaNest 1.6.0

**If CHECK ONLINE keeps downloading over and over:** turn TamaNest off and on again (home menu > POWER OFF), then go
straight to SETTINGS > UPDATE > CHECK ONLINE before starting a game. You can also update from the installer page or the
SD card. This is fixed in 1.6.1.

## A big thank you to Rurounik

Most of this update is **Rurounik**'s work. They built and researched the Digimon battles, Tama-Go figures, Friends
Bump, the AUDIO modes, the classic palettes, case taps, the Connection V3 restart and the new D-Tector inputs, and
shared the ideas behind the faster Meets/On drawing. I brought their work over into TamaNest and tested it on both
boards. Thank you, Rurounik!

## New for the classic toys

- **Digimon battles.** Choose connect in your Digimon's battle menu, then tap the screen: your Digimon automatically starts a fight
  from one of your Digimon ROMs (V1-V4), run by a second copy of the emulator. Both toys play the battle out
  themselves, nothing is made up by TamaNest. The opponents are prepared in the background the first time you play
  a Digimon ROM (about a minute) and kept on the SD card.
- **Tama-Go figures.** Put your figure dumps in `dlc/TAMAGO/` (folders are fine), then quick menu > DLC in the
  Tama-Go. The figure stays on when you leave and come back, until you take it off.
- **Friends Bump.** In the Friends' Bump screen (BFF or Special), tap the screen and a pretend friend or kiosk
  answers. Visiting a friend's pet is not supported yet.
- **AUDIO** (quick menu, every game): ORIGINAL, FILTERED (a softer tone) or ENHANCED (a brighter tone), for each
  game.
- **PALETTE** (quick menu, classic toys): 22 colour sets for the LCD, or your own with CUSTOM, for each game. Palettes are most noticeable when you are not already using skins.
- **Angel, Morino, Umino:** tap the device (motion sensor) for the toy's case contact. What each game does with it
  still needs testing, so please tell us what you find.
- **D-Tector (beta):** the step counter, the light sensor and the trigger have been reworked to follow the real toy
  more closely. These changes are still untested, so the D-Tector stays in beta.

## New for Meets/On/Some

- **Locations as DLC.** Put location files in `dlc/ON/`, then quick menu > DLC > ADD FROM SD. A new location replaces
  the one already on the toy, as on the real one.
- **Fan-made items:** DLC files whose check number does not match (often fan translations) are now listed with a
  **!** and can be added anyway. Before, they were hidden.
- Faster drawing in busy scenes.

## Fixes

- **Connection V3:** RESTART ROM no longer loses your pet. The game is saved first, then the toy is reset; on the egg,
  press B and choose DOWNLOAD to bring your pet back, as on the real toy.

<br>

# TamaNest 1.5.0

## Haven't reinstalled over USB since 1.4.0?

1.4.0 changed how the device's memory is divided, and 1.5.0 needs the new layout. If you haven't reinstalled
TamaNest over USB since 1.4.0 (for example, you updated to 1.4.0 over Wi-Fi or the SD card), please reinstall once
from https://waviegotchi.github.io/TamaNest (INSTALL / UPDATE under your board, **without** selecting erase).
Settings, saves and ROMs are kept. Until then, an update to 1.5.0 over Wi-Fi or the SD card is refused and TamaNest
stays as it is.

## New classic toys

- **Tamagotchi Mini (2017)**, **Tamagotchi Connection V3**, **Tamagotchi Friends** and **Tamagotchi Tama-Go** in
  CLASSIC TMGC (no figures or connecting to other toys yet).
- **Digimon D-Tector (beta).** Walk with the device to count steps (motion sensor). Touch the left half of the screen
  for the light sensor and the right half for the trigger. Steps are confirmed working; the light sensor and trigger
  still need more testing, so please report how they behave.
- Connection V3, Tama-Go and Friends use mameise's icons from Paramix Studio.

## New

- **SCREEN OFF** for classic toys (quick menu > EXTRAS): most classic toys never switch their screen off, so TamaNest
  can do it after 1, 2 or 5 minutes without a button press (default 2 minutes, or NEVER). The game keeps running; any
  button wakes the screen without acting in the game, and the screen also wakes when the toy beeps.
- ABOUT & CREDITS has a page for the classic toys' emulators.

## Good to know

- **Battery:** the D-Tector and Tama-Go need more of the processor than the other classic toys, so they use the
  battery noticeably faster while their screen is on (the D-Tector also keeps the motion sensor on to count steps).
  The other classic toys are light on the battery. Battery improvements are planned.

<br>

# TamaNest 1.4.0

## Please reinstall once

TamaNest needs more room for the next updates, so 1.4.0 changes how the device's memory is divided. This needs **one
reinstall over USB** from the installer page, https://waviegotchi.github.io/TamaNest (INSTALL / UPDATE under your
board, **without** selecting erase). Settings, saves and ROMs are kept. Until then, TamaNest shows a reminder once
after each update.

- Until you reinstall, TamaNest keeps working, but later updates may not fit and will be refused.
- After reinstalling, each ROM takes a little longer the first time you load it, while TamaNest copies it again.

## New

- **Tamagotchi Tamaotch.** Shake the device to play with the pet (the motion sensor is only on while the game asks
  for it), or press A and C together.
- **Tamagotchi Yasashii.** Its six lamp buttons sit in the border above and below the game and light up like the
  toy's. Tap them on the touch screen, or press A to move a cursor to a button and hold A to press it. B and C are the
  toy's select and cancel. Skins can give the buttons your own pictures (`buttons.png`, see the README).
- Classic toys without a skin now have the same faint shadow under the LCD dots as with a skin.

## Fixes

- AMOLED 2.16: the gap around the game is now a very dark shade of the shell instead of black. This makes the faint
  lighter lines from its corners to the screen edge much less visible.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page. Updates only
install the version for your board.

# TamaNest 1.3.1

## Fixes

- Meets/On/Some: CONNECTION > APP (VISIT / DOWNLOAD with MixingMeets or WebMeets) could make TamaNest switch off.
  1.3.0 left too little memory free for Bluetooth; that is fixed.
- Classic toys: Angel, Morino, Umino, Genjintchi and Mothra showed the wrong icon for some menu items (for example
  Umino's food icon opened the status screen). Each toy now shows its icons in its own order.
- The shell colour picker no longer looks frozen when the game switches its screen off while you choose (P's does
  this after about 30 seconds). The game's picture stays while you pick, for up to 5 minutes.
- MyMeets: TamaNest now shows up to the app more often while it searches, which should help the Windows app find it.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page. Updates only
install the version for your board.

# TamaNest 1.3.0

## New

- **Classic toys.** A new CLASSIC TMGC menu for the original toys: Tamagotchi P1, P1 (Japan), P2, Angel, Morino,
  Umino, Genjintchi and Mothra, and Digimon V1 (English and Japanese), V2, V3 and V4. Put the ROM files in `roms/`
  as usual. The LCD is drawn dot by dot with icons of TamaNest's own design, the toy's clock follows the device's
  clock, and saves and daily backups work as for the colour toys. Angel, Morino, Umino and Genjintchi: press A and C
  together for the toy's fourth input.
- **Skins.** Give a game your own pictures in `skins/<game>/`: `shell.png` for the border, and for the classic toys
  `screen.png` (shown behind the LCD) and `icons.png`. TamaNest doesn't come with any skins; see the README.
- **Menu colour.** SETTINGS > SCREEN > THEME: green, mint, sea glass, blue, lavender, pastel pink, pink, berry, amber
  or grey.

## Fixes

- No more flash of the old picture when TamaNest starts.
- If a ROM can't be loaded, the screen now says why (for example file not found or not enough memory).

## Known issues

- The Meets can slow down a little in busy scenes.
- Meets/On/Some: after adding a room through DLC while it is on screen, part of the old room can stay until the
  game draws the screen again.
- Plus Color: the arcade games run a bit too fast.
- 4U and 4U+ can still lag briefly after fast button presses.
- P's: the catch game can sometimes slow down for a few seconds.

## Thanks

- A big thank you to **Rurounik**, who brought the classic toys to TamaNest, and before that designed the MyMeets
  Bluetooth bridge, ported TamaNest to the LCD 1.54 and shared many Meets/On speed-up ideas. ABOUT & CREDITS now has
  a page for them.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page. Updates only
install the version for your board.

# TamaNest 1.2.0

## New

- **Tamagotchi Meets and Some.** The Japanese Meets (tested with Magic) and the Korean Some (tested with Fairy) now
  play, with the same features as the On. As they are new, they show a short note the first
  time you open them.
- **Status bars, EZTOOLS and DLC for the Meets/On/Some.** Hunger and happiness beside the game (hidden while
  the pet is out), EZGOTCHI / EZCARE in the quick menu, and DLC from `dlc/ON/` (food, items, accessories and rooms;
  a new room replaces the current one; tested on the On).
- **Status bars and EZTOOLS for iD, iD Lovely Melody and Hexagontchi.** The bars now also hide while the pet is out
  in these, and in iD L 15th Anniversary, Princess Spacy and 4U.
- **DLC for iD L 15th Anniversary and Princess Spacy** (from `dlc/IDL/`).
- **Shell colours** (quick menu > EXTRAS > SHELL), chosen per game: AUTO (the toy's own colour), OFF or one of 17
  colours, changing live around the game. Add your own colours with a `shells.txt` file on the SD card (see the
  README).
- **ROM folders.** ROMs can sit in folders inside `roms/`. TamaNest offers once to sort them into one folder per toy
  (SETTINGS > ROM FOLDERS: AUTO / OFF). Up to 64 ROMs.
- **SAVE CHECK.** If you replace a ROM file with a different one under the same name, TamaNest notices, reads the
  new file and asks before loading a save made with the old one.
- **Buttons on the side** for one-handed play: SETTINGS > SCREEN > BUTTONS now also has LEFT and RIGHT.
- 4U and 4U+: the happiness gauge fills with the toy's own rainbow colours.
- LCD 1.54: new colour defaults (SATURATION 100 %, LCD SHADER on) and a better colour curve on the screen.

## Fixes

- Sounds in the colour toys (iD, iD L, P's, 4U, 4U+ ...) no longer stretch or rush when the game is briefly busy,
  for example after pressing B.

## Known issues

- The Meets can slow down a little in busy scenes.
- Meets/On/Some: after adding a room through DLC while it is on screen, part of the old room can stay until the
  game draws the screen again.
- Plus Color: the arcade games run a bit too fast.
- 4U and 4U+ can still lag briefly after fast button presses.
- P's: the catch game can sometimes slow down for a few seconds.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page. Updates only
install the version for your board.

# TamaNest 1.1.2

## New

- **Waveshare ESP32-S3-LCD-1.54 support.** TamaNest now also runs on the smaller 1.54" board. On the installer
  page, press INSTALL / UPDATE under your board. Differences on the LCD 1.54:
  - the game is drawn at 1.5 screen pixels per game pixel with softened edges (SIZE: NORMAL, LARGE, FULL);
  - type Wi-Fi passwords with the buttons, or use SET UP WITH A PHONE;
  - no clock chip of its own, so the clock stops while it is switched off: TamaNest remembers the time and asks at
    the next start whether to continue from it, set it from the internet or by hand;
  - the clock and battery sit in the screen's corners (the LCD 1.54's screen has square corners);
  - SATURATION up to 120 % (default 110 %), LCD SHADER off by default;
  - hold the middle key (PWR) for 5 seconds to save and switch off (it goes off when you let go).
- The installer checks the device before installing and warns you if you picked the other board's version.
- SETTINGS > UPDATE shows which board TamaNest was built for.
- **Tamagotchi On and Meets save much faster.** The first-start PLEASE WAIT, egg hatching and other saves now take
  a few seconds instead of over 20 (faster than the real toy).

## Fixes

- The Tamagotchi On no longer shows the "not tested yet" note when you start it.
- The installer no longer crashes Chrome when an install is stopped.
- The first notes of the Tamagotchi On / Meets start-up melody are no longer skipped.

Thanks to **Rurounik** for findings from their own LCD 1.54 port.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page. Updates only
install the version for your board.

# TamaNest 1.1.1

## Fixes

- After playing a Tamagotchi On or Meets game, Plus Color, Hexagontchi, iD and iD Lovely Melody could no longer be
  started ("CANNOT LOAD ROM") until TamaNest was restarted. Those ROMs now load in small pieces, and the On / Meets
  emulator gives back all of its memory when you leave the game.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page.

# TamaNest 1.1.0

## New

- **Tamagotchi On and Meets.** TamaNest now plays the On (tested with the Magic, Fairy and Wondergarden
  versions) and should play the Meets (same firmware, not tested yet). Put the ROM in `roms/` as usual. A new
  emulator core makes it run at full speed on the device, with the On's own sounds and screen.
- **MyMeets over Bluetooth** (On / Meets): when the game asks you to connect to the app, TamaNest shows up as the toy
  and MyMeets (or MixingMeets) can send Gotchi Points, items and more, just like the real toy. Bluetooth is only on
  while the game is in its app mode.
- **FAST MENUS** (On / Meets, quick menu > EXTRAS, on by default): lists in the On's menus scroll faster than on the
  real toy. Gameplay, sounds and the clock are not sped up.
- **Power saving for the On and Meets**: while the game's screen is off the device naps between short bursts of game
  time, like it already does for the colour toys.
- TamaEmu and Paramix exports (`.sav` ROM images) work in `roms/` as they are, no renaming needed.
- Tamagotchi 4U: the happiness gauge beside the game now uses the 4U's own colours.

## Fixes

- Wi-Fi could fail to start ("Wi-Fi would not start") when setting the time from the internet.
- CHECK ONLINE no longer restarts TamaNest after finding that it is already up to date.
- Sound now plays at a higher sample rate on every toy (a little crisper).

## Known issues (On / Meets)

- After receiving an item through MyMeets the game pauses on the gift screen for around 15-20 seconds while it
  saves the item.
- No custom status bars, DLC or EZTOOLS for the On and Meets yet.
- Battery life while playing the On is shorter than with the colour toys.

## Thanks

Thanks to **Rurounik** for the MyMeets Bluetooth design, the button queue idea and several Meets/On speed-up ideas,
from their port of TamaNest to the Waveshare ESP32-S3-Touch-LCD-1.54. The On / Meets core is based on the T18 core of
Paramix Studio by mameise.

<br>

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page.

---

# TamaNest 1.0.3

- Fixed: Tamagotchi 4U could get stuck in the evening - a green block where the pet should be, a long tone, and
  the game no longer responding. TamaNest's sped-up drawing for the 4U's evening colour tint had a mistake. If this
  happened to you, quick menu > RESTART ROM brings the game back (your pet comes from the game's own last save).
- New: daily save backups. For each game, TamaNest keeps the save from the start of each day in
  `saves/backups/` (the last 7 days). To go back to one, copy it over the game's file in `saves/` (rename it to
  `<game>.sav`) with WI-FI TRANSFER or USB DRIVE.

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page.

---

# TamaNest 1.0.2

## New

- **Wi-Fi transfer** (main menu > FILE TRANSFER > WI-FI TRANSFER): manage the SD card from any web browser on the same
  Wi-Fi - phone, tablet or computer, no app needed. Scan the QR code on TamaNest's screen (or type the address and
  code it shows), then upload ROMs, saves and DLC, download saves, exports and screenshots, make folders and delete
  files. The access code is new every time, and the page only works while that screen is open.
- **Set up Wi-Fi with your phone** (SETTINGS > UPDATE > WI-FI > SET UP WITH A PHONE): TamaNest opens its own small
  Wi-Fi network. Scan the QR code to join it, and a setup page opens where you choose your network and type the
  password on your phone, with a "show password" option.
- **Better keyboard** for typing on TamaNest's screen: SHIFT for capitals, number and symbol keys on the bottom row,
  and an eye key that shows the password so you can check for typos.
- **FILE TRANSFER** in the main menu groups USB DRIVE and WI-FI TRANSFER.

## Fixes

- Long Wi-Fi network names now wrap onto two lines instead of running off the screen.
- File names with accents or Japanese characters now work on the SD card.
- The connecting and Wi-Fi setup screens show the right title (WI-FI TRANSFER, DATE/TIME or UPDATE).

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page.

---

# TamaNest 1.0.1

- The menus now go to sleep after 1 minute without a button press (was 3 minutes).
- Fixed: after waking from menu sleep, the menus never went to sleep again.

Update from the device (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or with the installer page.

---

# TamaNest 1.0.0

TamaNest turns the Waveshare ESP32-S3-Touch-AMOLED-2.16 into a colour Tamagotchi that plays the firmware of the toys
you own, aiming to be as close to the real thing as it can get. Built on TamaEmu by maragotchi and Paramix Studio by
mameise.

## Supported Firmwares

| Toy | Editions recognised |
|---|---|
| Tamagotchi Plus Color (2008) | Hexagontchi (2009) |
| Tamagotchi iD (2009) | Lovely Melody ver. (2010) |
| Tamagotchi iD L (2011) | 15th Anniversary ver. (2011), Princess Spacy ver. (2012) |
| Tamagotchi P's (2012) | |
| Tamagotchi 4U (2014) | |
| Tamagotchi 4U+ (2015) | |

**4U and 4U+ are playable, but need further optimisation before they are perfect** (see Known issues).

Japanese originals and English translations are both recognised. A version TamaNest has not been tested and optimised
for still runs if an emulation core supports it, but may be slow; TamaNest says so the first time. Please report it on GitHub.

## Highlights

- Full speed on Plus Color, iD, iD L and P's (4U and 4U+ playable), with real-time clock and date, sleep and wake
  like the real thing.
- Automatic saves, plus the game's own saves (items, purchases) kept; export a save as a ROM image for TamaEmu / Paramix.
- Status bars beside the game (hunger and happiness), a shell colour per toy, battery and clock.
- Quick menu while playing: brightness, sound, screen options (size, saturation, LCD look, display mode, buttons),
  extras, game speed, EZTOOLS (Gotchi Points editor, full care), DLC, save & quit, restart, export.
- DLC: install items, food, games and destinations (including English patches delivered as destinations) from the
  SD card's DLC folder, for iD, iD L, P's, 4U and 4U+.
- Install and update from the web page on a computer (Chrome or Edge) or an Android phone or tablet (Chrome).
- USB DRIVE: the SD card appears on your computer, no card reader needed.
- TamaNest Updates over Wi-Fi (SETTINGS > UPDATE > CHECK ONLINE), from the SD card, or from the web installer. A failed update rolls back.
- Battery friendly: about 0.7 % per hour while the pet sleeps; TamaNest menus sleep after 3 minutes.

## Other devices

TamaNest 1.0 runs on the Waveshare ESP32-S3-Touch-AMOLED-2.16. Interested in another ESP32-S3 device? Please open a
request (issue) on GitHub.

## Known issues

- **4U and 4U+ (playable, still being optimised):** pressing buttons quickly through menus can make the game fall briefly behind (up to about a quarter
  of a second), which stretches the button sounds.
- **iD Lovely Melody:** slows down in the rhythm arcade game.
- **English patches** may apply slowly (about 80 seconds for the 4U patch). Leave the game running until it finishes.
- **TamaNest's own status bars** (the hunger and happiness display around the game) are not available yet for iD,
  iD Lovely Melody or Hexagontchi. The games' own status screens work normally. TamaNest status bars for these firmwares is planned.

## If something goes wrong

TamaNest cannot permanently damage your device. To reinstall at any time: hold the **BOOT key** (left key when the buttons are on top) while plugging
the device into a computer or Android phone/tablet, open the installer page in Chrome (or Edge) and press INSTALL. Your SD card (ROMs and saves)
is not touched by reinstalling.

## Credits

TamaNest by WavieGotchi is free software (GPL-3.0): https://github.com/WavieGotchi/TamaNest. Emulator based on tamaemu by maragotchi and
Paramix Studio by mameise. Fonts: Press Start 2P and Silkscreen (SIL OFL). Not affiliated with or endorsed by Bandai.
