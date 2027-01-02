# TamaNest 1.24.0

## Thank you, Rurounik

Digimon Color 20th support and the new way of recognising Digimon cartridges are Rurounik's work. Thank you!

## New

- **Digimon Color 20th version REVIVAL:** the English 20th edition runs, with both partners, its own Digimon Bank and Digidex, its eight
  built-in backups and its Single, Tag, Other and Copy connections, with a second TamaNest nearby or online.
- **Patched and modded Digimon Color and Pendulum Color cartridges** now run as the version they are built on. For
  example, patched Pendulum Colors that would not open before now start.
- **Bigger Tama-Go and Friends screen:** the screen now fills the width of the game area (inside the same box, at every
  SIZE), with the icon rows moved to the top and bottom edges. Screenshots and GIFs show it the same way.
- **CUSTOM ICONS and CUSTOM BACKGROUND for the classic toys:** quick menu > SHELL, chosen per game and shown live, like
  CUSTOM SHELLS. Put PNG pictures in `skins/CUSTOM ICONS/` and `skins/CUSTOM BACKGROUNDS/`. Tama-Go and Friends take an
  icons picture too: a row of icons, or a square picture of the whole screen with each icon where it shows. Your old
  `skins/<game>/` pictures are moved into the new folders automatically, and each game keeps its choice. NestManager's
  SHELLS tab has SHELLS, ICONS and BACKGROUNDS.
- **Settings backup:** your TamaNest settings are kept on the SD card too. After a reinstall that erased the device,
  TamaNest offers to put them back (also SETTINGS > BACKUPS > TAMANEST SETTINGS).
- **BACKUPS > GAME SAVES:** keep the daily save backups for 7 days, 30 days, only the last one, or all of them.
- **GAME INFO** in every game: the game's name and file, and the time to the next growth where TamaNest knows it
  (including Digimon Color and Pendulum Color).
- **SETTINGS > CONTROLS:** open the quick menu with A or C, and choose the QUICK QUIT key (A, C or off).
- **SETTINGS > EZTOOLS ON/OFF** hides EZTOOLS from the quick menu.
- **Wi-Fi:** up to three saved networks (SETTINGS > WI-FI); TamaNest tries them in turn, the last one that worked first.
- **LCD EFFECT on the classic toys** (quick menu > PICTURE), with or without a custom background.
- **A faint outline round the border clock and battery**, so they stand out on any shell.
- **P's letters, stamp cards and connection recipes, and iD L letters and happy mail** can be added as DLC.
- **Pride, trans and Palestinian flags** in the UPDATE screens.

## Better

- **Game lists open much faster**, also the first time after switching on.
- **Over-long names slide** on the highlighted row instead of being cut (menus, and the file name in GAME INFO).
- **LCD GAPS** is now on by default for the classic toys (GHOSTING stays off by default).
- **Games saved while asleep wake up when loaded:** Meets/On/Some and Digimon Color / Pendulum Color now do this too.
- **A Digimon save that does not fit its cartridge** (made with another version of it) no longer stops the game: TamaNest
  offers to start fresh and keeps the old save as a .old file.

## Fixes

- **4U/4U+ Bluetooth** (the app link and Touch Spot cards) would not start in 1.23.0. Fixed.
- **Settings stopped being saved** on devices with many games, because their storage filled up. Picture choices now take
  much less room, and TamaNest tells you once if a setting could not be saved.
- **The screen sometimes lit up by itself** in colour Tamagotchis (the game's regular battery check). It stays dark now.
- **GAME SPEED** could keep the screen on, or wake it, at high speeds (P's).
- **Umino:** the polar bear always left; its tap sensor now works as it should.
- **EZGOTCHI** allows up to 99999 points on Meets/On/Some and M!X.
- **D-Power and Pocket Pikachu** now count steps while the screen is off.
- **Lists** no longer lose their last row behind the screen's rounded corner.

## Known issues

- **Umino** polar bear event has not been tested in play since its tap fix.
- **RECORD GIF** and **PINK POOP** can still say there is not enough memory in a big game running from memory (for
  example some M!X editions). Pin the game in SETTINGS > ROMS > FAST LOAD.

# TamaNest 1.23.0

## Thank you, Rurounik

Online play in this update is Rurounik's work, including the relay server it runs on. Thank you!

## New

- **Online play:** play with a friend anywhere in the world over Wi-Fi.
  - **Digimon Color and Pendulum Color:** online battles (Pendulum Color: Xros Wars and Jogress too).
  - **Tamagotchis:** the games' own connections: Plus Color and Hexagontchi, iD and iD L, P's (up to four players),
    4U and 4U+, M!X and Meets/On/Some.
  - **How:** go to the game's own connection screen (for example BATTLE > CONNECT, or the Tamagotchi's connection
    menu). An **ONLINE** button appears under the game: tap it (or hold A for a second). Choose HOST to get a six-digit
    room code; your friend chooses JOIN and types it; then you both press B. On the 4U, receiving at home is quick
    menu > 4U ONLINE.
  - Each TamaNest runs its own game; only the data the game would send to the other toy travels. If the connection drops
    before the end, your game goes back to where it was before.
- **Online play and your data:** online play goes through TamaNest's own relay server, hosted on Cloudflare. It passes the
  game's link data on and stores nothing: no ROMs, saves, Wi-Fi passwords or pictures are sent. Both players need the same
  TamaNest version.
- **LOCAL button (Digimon Color / Pendulum Color):** at BATTLE > CONNECT a LOCAL button sits beside ONLINE. Tap it on one
  of the two TamaNests to start a battle between two TamaNests nearby (it does the same as pressing B there).

## Better

- **The ROM list tells English ROMs apart by themselves:** iD L (and its editions), P's, 4U+, On and the English Meets
  patches are marked EN from the text inside the ROM, whatever the file is called. (Plus Color, Hexagontchi and iD still
  need EN in the file name.)

## Fixes

- **Connecting two TamaNests** (P's, Plus Color, iD, iD L, M!X) could fail to start its radio when memory was short,
  for example on the LCD 1.54. TamaNest now makes room for the radio while it is on.
- **With many different ROMs used over time**, TamaNest could copy a big game into its fast storage again at every start
  (a much longer PLEASE WAIT). Fixed.

## Known issues

- **Meets/On online:** in testing, one playdate stopped at LINKING.. and ended with LINK ERROR, RETRY. Trying again
  worked.
- **RECORD GIF** and **PINK POOP** can still say there is not enough memory in a big game running from memory (for
  example some M!X editions). Pin the game in SETTINGS > ROMS > FAST LOAD.

# TamaNest 1.22.0

## New

- **POOP** (quick menu > GAME), kept for each game:
  - **Every colour Tamagotchi** (Plus Color to 4U+, M!X and Meets/On/Some): NORMAL or PINK.
  - **Digimon Color / Pendulum Color:** NORMAL, PINK or RAINBOW.

  Only the picture changes: saves and exports keep the game's own colours. If a game's poop pictures cannot be found
  (for example in some modded ROMs), TamaNest tells you.
- **LCD GAPS and GHOSTING** for the classic toys (quick menu > PICTURE), kept for each game:
  - **LCD GAPS:** thin lines between the dots, like the real LCD.
  - **GHOSTING:** dots fade out slowly instead of vanishing at once, like a real LCD.
- **Global defaults for SIZE and TONE**, set in the main menu's SETTINGS (not the in-game quick menu):
  - **SETTINGS > PICTURE > SIZE:** the size every game starts at, unless you have chosen a size for that game in
    its quick menu.
  - **SETTINGS > TONE:** the tone every game uses, unless you have chosen a tone for that game in its quick menu.
    TONE now offers PIEZO too; with PIEZO as the default, games that have no PIEZO tone play ORIGINAL.
- **Patched classic ROMs** are named after their files (for example P2 EN B CARD MATCH) and sit in their toy's family
  in the list, so you can tell your mods apart.
- **English Princess Spacy:** EZGROW and Virtual Deka now work with it.
- **NestManager > SHELLS** shows every list in `skins/CUSTOM SHELLS/`, including ones you made yourself, and has a
  NEW LIST button.

## Fixes

- **Pokémon Breeder mini:** its clock now follows the device's clock (with CLOCK SYNC on), also after being away for
  a long time, and it wakes up from its own sleep with one key press.
- **M!X:** EZMISTAKE always said it failed. It now works.
- **Meets and Some** no longer show the "not tested" note.
- **Patched P1 Japan ROMs** (for example card match or slots mods) were listed as homebrew. They now run as P1.
- **Big games with a custom shell** are less likely to run short of memory: the shell picture is counted when
  TamaNest decides whether a game can run from memory.

## Known issues

- **RECORD GIF** still says there is not enough memory when a big game running from memory leaves very little free
  (for example some M!X editions). Pin the game in SETTINGS > ROMS > FAST LOAD and it will record.
- **PINK POOP** can need more memory than a big game running from memory leaves (for example some M!X editions).
  TamaNest then says so and keeps the normal colour. Pin the game in SETTINGS > ROMS > FAST LOAD.

# TamaNest 1.21.0

## Thank you, Rurounik

The new Digimon Color / Pendulum Color battle link in this update is Rurounik's work. Thank you!

## New

- **EZMISTAKE** (quick menu > EZTOOLS): raise or lower your pet's care mistakes. Works on the colour Tamagotchis,
  Meets/On/Some, the M!X, Digimon Color and Pendulum Color. On most of them the count is for the current growth
  stage.
- **Digimon Color / Pendulum Color EZTOOLS** (quick menu > EZTOOLS):
  - **EZCARE:** fills hunger and strength, cancels a call that is already counting down, and cures sickness the way
    the game's own medicine does.
  - **EZMISTAKE:** see above.
  - **EZGROW:** your Digimon grows to its next stage now and is as old as if that time had passed. A Digimon that
    does not meet the needs of its next form yet stays as it is.
- **Digimon Color / Pendulum Color MISTAKES:** quick menu > SHELL > STATUS BARS > MISTAKES shows the care mistakes
  under the picture, like the Tamagotchis.
- **PINK POOP** (Digimon Color / Pendulum Color, quick menu > GAME): pink poop, like the TV show. Kept for each game.

## Better

- **Digimon Color / Pendulum Color battles** between two TamaNests use a new link. Both devices need TamaNest
  1.21.0 to battle.
- **RECORD GIF** writes the clip to the SD card while recording, so it needs much less memory and now also records
  in most big games that run from memory, on the LCD 1.54 too.

## Fixes

- **LCD 2.16:** holding B (the middle key) for 4 seconds switched the device off, for example while changing a value
  in a menu. It now takes 10 seconds, so a frozen device can still be switched off by holding the middle key longer.
- **Digimon Color / Pendulum Color** no longer note a memory problem in `logs/memory.txt` every time they save.

## Known issues

- **RECORD GIF** still says there is not enough memory when a big game running from memory leaves very little free
  (for example some M!X editions). Pin the game in SETTINGS > ROMS > FAST LOAD and it will record.

# TamaNest 1.20.0

## Thank you, Rurounik

The Meets/On/Some speed-ups and the Digimon Bank in this update are Rurounik's work. Thank you!

## New

- **NESTMANAGER** (main menu > FILE TRANSFER, was WI-FI TRANSFER): manage TamaNest from any web browser on the same
  Wi-Fi, with four tabs:
  - **GAMES & SAVES:** every game with its pet, age and last save. Download, replace or delete a save, restore one of
    the daily backups, or give a save without a game to the right game. The current save is copied to
    `saves/backups/` before it is replaced.
  - **SCREENSHOTS:** your screenshots and GIFs by game. Filter by game, show only pictures or only GIFs, sort by game
    or date, view them full size, download them (pictures as PNG), rename or delete them. SELECT ALL picks every
    picture of a game.
  - **SHELLS:** your custom shells in their lists. Drop pictures onto a list to add them (any picture becomes a
    480 x 480 PNG), move shells between lists, rename or delete them.
  - **FILES:** the whole SD card, as before.

  Every delete asks first.
- **DIGIMON BANK** (Digimon Color / Pendulum Color, quick menu): keep Digimon on the SD card and swap them with the
  one on your cartridge, with a Digidex of the Digimon you have met. Its colours follow your menu THEME; SETTINGS >
  MENUS > DIGIBANK switches to its ORIGINAL look.
- **ROM folders:** games can sit in folders at any depth inside `roms/`, long file names work, and each game list
  holds up to 256 games. With SETTINGS > ROMS > ROM FOLDERS on AUTO, games copied anywhere else on the SD card are
  moved into `roms/` and filed for you.

## Faster

- **Meets/On/Some:** smoother pictures, faster menus and quicker item saves. With FAST MENUS on (quick menu > GAME)
  the faster menu drawing is used around menus and room changes.

## Fixes

- **Classic toys, PALETTE:** with a skin that only changes the icons, the background now takes new custom colours
  straight away, instead of only after starting the game again.
- **Pendulum Color GIFs** keep their colours.
- **Pet pictures:** babies no longer show as big as adults in the game list, on the loading screen and in
  NestManager.
- **RECORD GIF on the LCD 1.54** now starts in the Plus Color, Hexagontchi and iD games when a custom shell is used.

## Known issues

- **RECORD GIF on the LCD 1.54** may not start in a big game (iD L, P's, 4U...) that runs from memory because the ROM
  store is full. Pin the game in SETTINGS > ROMS > FAST LOAD and it will record.

# TamaNest 1.19.0

## New

- **Reports for bug reports:** if TamaNest ever crashes, it writes what happened to `logs/crash.txt` on the SD card
  when it starts again (the error, the game you were playing and the last things it did). When a save fails or a
  session is not saved it writes `logs/last_log.txt`, and `logs/memory.txt` notes when the device runs short of
  memory. Please attach these files when you report a problem on GitHub or Discord. They hold no passwords or
  Wi-Fi names, and making them costs no speed.
- **PICTURE settings for each game:** SIZE, LCD COLOURS, LCD EFFECT, INTENSITY and SATURATION in quick menu >
  PICTURE are now kept for each game. A game you have not set opens at PERFECT size and uses the settings in
  SETTINGS > PICTURE.
- **GAME settings for each game:** FAST MENUS, SCREEN OFF, BUMP LIMIT and GAME SPEED > REMEMBER are now kept for each
  game too.
- **Digimon Color / Pendulum Color:** the screenshot bar's GIF button works, and quick menu has RECORD GIF.
- **Screenshot bar for the Digimon V-pets** (LCD 2.16): tap the camera or GIF button without the touch reaching the
  game.
- **Shell TEXT COLOUR WHITE.**
- **Care mistakes** are shown as a small squiggle and a number.
- **English iD:** EZGROW and Virtual Deka now work with it.

## Better

- **SIZE SMALL:** the clock and battery sit above the picture, in line with its edges, and the status bars are as
  tall as the picture. Digimon Color / Pendulum Color hearts sit beside the picture at every size.
- **Classic toys use less battery with their screen off** (P1, Tama-Go and the others let the device sleep between
  their steps). Uratama needs much less work, so it uses less battery too.

## Faster

- **Meets/On/Some:** the room change animation (home, backyard, clock) shows straight away instead of freezing for a
  moment, and its chime no longer plays stretched.
- **Colour games:** in 1.18.0 part of the emulator's working memory ended up in slower memory; it is back in fast
  memory.

## Fixes

- **CHECK ONLINE after a Meets/On/Some game** no longer restarts TamaNest, and when memory is short it connects
  straight away instead of trying for 12 seconds first.
- **Digimon Color / Pendulum Color:** scrambled pieces of the picture no longer appear.
- **Digimon Color screenshot bar** no longer closes by itself when you open it again.
- **Digimon V-pets:** an attack during a battle no longer becomes the pet's picture in the game list.
- **Game lists** now hold up to 160 games each (before, games past the 64th were left out).

## Known issues

- **Pendulum Color GIFs** record with the wrong colours. This will be fixed in the next update.

# TamaNest 1.18.0

## New

- **RECORD GIF:** record a short clip of the game (3, 5 or 10 seconds) as an animated GIF in `screenshots/`. On the
  LCD 2.16 the screenshot bar has a GIF button next to the camera; otherwise use quick menu > RECORD GIF. Clips play
  in the main menu's SCREENSHOTS, and SEND TO PHONE sends them as a GIF.
- **Status bars for the classic toys:** hunger and happy hearts beside the game for the P1, P2, Angel, Morino, Umino,
  Genjintchi, Mothra, Digimon V1-V4, Yasashii, Tamaotch, Santaclautchi, Connection V3, Uratama, Tama-Go, Friends
  and Devilgotchi. The places of the P1 values come from SuperCodingBear's TamaKit notes.
- **Care mistakes:** SHELL > STATUS BARS > MISTAKES shows the care mistakes under the status bars, and quick menu >
  GAME INFO shows them too. Colour games count them for the current growth stage; the P1, P2 and Angel count them
  for the whole life; Meets/On/Some show the game's own count.
- **SIZE SMALL (LCD 2.16):** a smaller picture with the status bars next to it, and (SHELL > STATUS BARS > NAME & AGE)
  the pet's name and age underneath.
- **Shell settings for each game:** the clock, battery, text colour, status bars, food icons and mistakes in quick
  menu > SHELL are now kept for each game. Games keep your old setting until you change it there.
- **GAME SPEED > REMEMBER:** turn it off and every game starts at x1 again.

## Faster

- **Meets/On/Some:** busy scenes (menus, switching rooms) need less work, so they fall behind less often. More work
  on this is coming.

## Fixes

- **4U/4U+ app link on the LCD 1.54:** it worked once, then the app could not find TamaNest until the next restart.
- **LCD 1.54:** no more restart after SEND TO PHONE and other Wi-Fi screens.
- **LCD 2.16:** a menu or the loading screen sometimes did not appear after certain games (Pokémon mini, Tama-Go,
  Friends, Digimon, Meets/On).
- **SEND TO PHONE** sometimes restarted TamaNest.
- **Wake after a long sleep:** the shell now lights at once when you press a key.
- **Meets/On/Some:** a little less battery use while the game's screen is off.
- **Classic pet pictures:** the Angel's halo is now part of its picture in the game list and on the loading screen.

# TamaNest 1.17.1

**Thank you, Rurounik,** for the Pendulum Color and wake-up work in this update.

## New

- **SORT > RECENT:** SETTINGS > MENUS > SORT can now order the game lists by when each game was last played,
  newest first. With RECENT or MOST PLAYED, a game you just left moves to its new place at once, and the cursor
  stays on it.
- **Pendulum Color Ver. 8 and 9** are now supported (from Rurounik).
- **M!X Dream, later firmware:** a later version of the Dream firmware is now recognised and listed as
  M!X DREAM PURPLE (before, it said "not supported" and showed a black screen).

## Fixes

- **M!X Sanrio: the Gudetama game ran very slowly** with odd sound. It now runs at full speed, and other M!X games
  with busy loops run more smoothly too.
- **M!X: the status bars came and went** during the game corner's games. They now stay hidden while the pet is out.
- **M!X EZGROW** no longer says the pet is asleep when it is awake.
- **Custom theme:** choosing a colour that would make the menus hard to read now changes the other colours to match
  instead of refusing (for example a black background with black text). RESET COLOURS goes back to the standard
  colours, and the highlight box in the colour grid is always visible.
- **Digimon Color / Pendulum Color:** after the screen goes dark, waking it now waits for the game's own picture, and
  less of the screen is redrawn when little changes (from Rurounik).

# TamaNest 1.17.0

## New

- **BUTTONS for each game:** quick menu > GAME > BUTTONS changes where the buttons are for that game only, and
  TamaNest remembers it. For example the Digimon can have their buttons on the side and the Tamagotchis at the bottom.
  SETTINGS > BUTTONS is still used in the menus and for games without their own.
- **GAME SPEED is remembered for each game** and comes back the next time you start it.
- **Custom shells for every game, classics too.** `skins/CUSTOM SHELLS/` now has a folder for each game list
  (COLOUR TMGC, COLOUR DIGIMON, CLASSIC TMGC, CLASSIC DIGIMON, CLASSIC OTHER), and quick menu > SHELL > CUSTOM
  SHELLS lists them with the game's own list first. NONE takes the picture away. Your existing shells are moved
  over by themselves the first time TamaNest starts: the old `skins/TMGC COLOUR SHELLS/` folder, and shell pictures
  inside skin folders (`skins/DIGIMON V1/shell.png` becomes `CUSTOM SHELLS/CLASSIC DIGIMON/DIGIMON V1.png`). Games
  that used them keep them, so nothing changes on screen.
- **Classic skins in parts:** for a classic toy with a skin, quick menu > SHELL has SKIN SHELL, SKIN SCREEN and SKIN
  ICONS, so each game can use only the parts you want (for example the skin's screen with a custom shell).
- **Your own menu colours:** SETTINGS > MENUS > THEME > CUSTOM lets you pick the four menu colours (CUSTOM COLOURS).
  SAVE TO SD CARD adds them to `themes.txt` on the SD card so you can share them, and themes in that file show up in
  the THEME list. See Menu themes in the README for the format.
- **DARK MODE BLACK:** a pure black menu background (looks great on the AMOLED).
- **WI-FI TRANSFER:** rename, move and copy files. Tick them, press MOVE or COPY, open the folder they should go to,
  then PASTE HERE.
- **DLC:** on an item's big picture, A shows the next one.

# TamaNest 1.16.2

**Thank you, Rurounik,** for the battery and speed work in this update.

## Fixes

- **P's: DLC games and VDPs froze** when started (for example PETALGET or the Royal Change VDP). This was a mistake
  in how TamaNest kept track of the game's flash; they now run.
- **Meets/On: DLC folders several levels deep restarted TamaNest** when opened. Folders can now go up to 12 deep.
- **Screenshots:** on the LCD 1.54 a screenshot could slow the game down, stop the buttons from working and leave a
  file that could not be opened. Screenshots now save in well under a second, and an interrupted one no longer
  leaves a broken file.
- **WI-FI TRANSFER:** if the SD card cannot be read, the page now says so instead of showing an empty folder.

## Improvements

- **Better battery life for the M!X, Digimon Color and Pendulum Color** while the pet sleeps with the screen off
  (Rurounik's timed sleep). The Digimon Color's clock is checked so it keeps time, and the Pendulum Color's shake
  is steadier.
- **Faster drawing** in several colour Tamagotchis (Rurounik's work).
- **GAME SPEED:** in the colour Tamagotchis the screen now stays on for its normal time at x2 to x8, instead of
  switching off after a few seconds.
- **Classic toys:** menus and the pet appear whole again instead of being drawn across the screen.
- **CHECK ONLINE:** if the install question is left waiting, Wi-Fi switches off after 45 seconds to save the battery.
  Press B to reconnect and install.

# TamaNest 1.16.1

## Fixes

- **Digimon Color and Pendulum Color:** dumps of played cartridges no longer say CHECK 8 MB FILE. A cartridge keeps
  its saved pet in the ROM, so its file never matched a clean dump; it now loads with that pet.
- **English-patched Digimon Color ROMs** (Ver.1 to Ver.6) load and are listed with EN. The fan-made Ver.6 is listed
  as DMC VER.6.

# TamaNest 1.16.0

**Thank you, Rurounik!** This update brings a lot of Rurounik's work into TamaNest: the Tamagotchi M!X, the Digimon
Color and Pendulum Color, and links between two TamaNests.

## New

- **Tamagotchi M!X** (20th Anniversary, Dream, Gift, Melody, Sanrio and Spacy ver.) in COLOUR TMGC: full speed,
  custom status bars that hide when the pet goes out, EZTOOLS (EZGOTCHI, EZCARE, EZGROW), the date follows the
  device's clock, and the pet's picture and age in the game list.
- **Digimon Color and Pendulum Color** in the new COLOUR DIGIMON menu: status bars with the hearts from your own
  ROM, the shell, LCD effects, screenshots, the quick menu and saves like the other games. Pendulum Color: shake
  the device for the pendulum. Put each game ROM in `roms/` and the toy's internal ROM (BIOS) in `bios/`
  (`internal_rom_221017A.bin` for the Digimon Color, `internal_rom_231024A.bin` for the Pendulum Color).
- **Connect two TamaNests:** the game's own connection menu works between two devices running TamaNest, over their
  radios, for the M!X and the Meets/On (no Wi-Fi network needed). The Digimon Color connection is in too, but still
  untested.
- **CLASSIC OTHER:** the Pokémon mini games and Pocket Pikachu have their own menu. The main menu only shows the game
  lists you have games for.
- **Pocket Pikachu:** touch near an edge of the screen for its D-pad and the middle for SELECT, with its clock, gift
  and coin icons. The toy itself reads its buttons only about twice a second, so TamaNest holds a quick tap until the
  toy has read it (no more lost taps).
- **SETTINGS > MENUS > SORT:** order the game lists by release year, A-Z or MOST PLAYED.
- **SETTINGS > ROMS:** ROM FOLDERS and FAST LOAD together. ROM FOLDERS also sorts the new toys into
  `roms/COLOUR TMGC/MIX/`, `roms/COLOUR DIGIMON/DMC/` and `PENC/`, and `roms/CLASSIC OTHER/`.
- **Translated classics** (P1, Angel, Digimon and others) are recognised by their contents, whatever the file is
  called, and listed with EN or MOD.
- **Lists:** hold C and press A to move up.

## Improvements

- **Game lists open quickly,** also the first time after switching on: TamaNest keeps them on the SD card
  (`saves/list_cache.bin`) and only reads a game again when its save has changed.
- **TONE:** every game now starts on ENHANCED (a tone you already chose for a game is kept).
- **EZGROW** updates the pet's age in years straight away on every colour toy, now including the M!X.
- **Shell pictures** also load in big games that leave little memory free.
- **Closing the quick menu** wakes a game that switched its screen off while the menu was open.
- **Uratama:** the Japanese dump is the original; the English patch is listed as URATAMA EN.

## Known issues

- The **Digimon Color / Pendulum Color connection** between two TamaNests has not been tested yet.
- **Pocket Pikachu** reacts slowly to its buttons, like the toy itself.
- **GAME SPEED** also speeds up the time before a colour Tamagotchi switches its screen off.

# TamaNest 1.15.0

## New

- **SCREENSHOTS in the main menu:** your screenshots, grouped by game with a small picture. Open one to see it
  large, then MORE > SEND TO PHONE: TamaNest joins your Wi-Fi and shows a QR code, and scanning it with a phone on the
  same Wi-Fi opens the picture (as a PNG) ready to save or share. MORE > DELETE removes it.
- **Screenshot button (LCD 2.16):** quick menu > SCREENSHOT puts a camera button on the screen; tap it to take a
  screenshot, tap the X to close it. Games that use touch themselves, and the LCD 1.54, keep the 3-second countdown.
- **CLASSIC DIGIMON:** the Digimon toys (V1-V4 with their English patches, D-Tector, D-Power) have their own menu;
  CLASSIC TMGC keeps the Tamagotchis and the other classics.
- **Pocket Pikachu (beta)** in CLASSIC TMGC: A, B and C are its A, B and START keys, and walking with the device
  counts steps. Thanks to Rurounik for its core.
- **ROM folders follow the main menu:** with ROM FOLDERS on AUTO, ROMs are sorted into `roms/COLOUR TMGC/<toy>/`,
  `roms/CLASSIC TMGC/` and `roms/CLASSIC DIGIMON/`. ROMs already sorted into the old folders (`roms/PS/`,
  `roms/CLASSIC/` ...) move by themselves, and the empty old folders are removed. Saves are not affected.
- **Character names:** the game list shows the pet's character name for the English Meets, On and Some (when the pet
  has no name of its own) and for the English 4U+, for example MAMETCHI.
- **SAVE & POWER OFF** in the quick menu: saves the game and switches TamaNest off.
- **Wi-Fi transfer:** drop whole folders onto the page, or use UPLOAD FOLDER; the folders are made on the SD card.
- **Unknown files** in `roms/` say UNKNOWN FILE in the list; you can still start them with START ANYWAY.

## Improvements

- **Battery life in the menus:** the speaker kept the device awake while the menus were asleep. They now sleep
  properly.
- **Pet pictures keep their clothes** and accessories in the game list and on the loading screen.
- **ROM files a little short of 8 MB** (some dumps miss the empty end) are recognised as the game they are.
- **No restart after a Wi-Fi transfer** when memory was tight but still enough.
- **Main menu:** SETTINGS, SCREENSHOTS and FILE TRANSFER now sit below the line, under the game lists.

# TamaNest 1.14.1

## Fixes

- **Games wrongly marked NOT SUPPORTED:** 1.14.0 marked some working ROMs, such as some English iD L files, as not
  supported, so they would not start. That check is switched off again, and those games start as before.

# TamaNest 1.14.0

## New

- **New game list:** every game shows its pet bigger, with three lines: the game's name, the pet's name (or when you
  last played), and the pet's age and generation with the date you last played. The classic list has the same look.
- **Food icons from your own game:** the status bars now show the food pictures and empty slots from the game you are
  playing, read from your own ROM (all the colour Tamagotchis TamaNest plays). Quick menu > SHELL > FOOD ICONS
  switches back to TamaNest's own drawings.
- **Tidier menus:** the quick menu now has PICTURE (size, LCD colours and effect, saturation, palette), SHELL (shell
  colours and pictures, text colour, status bars, clock, battery) and GAME (game speed, clock sync, tone, fast menus or
  screen off), with actions such as EZTOOLS, DLC and screenshots below them. SETTINGS has PICTURE, MENUS (theme, dark
  mode, menu bar, loading), BUTTONS, DATE/TIME and GAME LIST (ROM order, ROM folders, fast load). Settings that are
  kept for each game separately say THIS GAME at the top. AUDIO is now called TONE, and the menus have new icons.
- **LCD effect on the shell** is now a choice (PICTURE > ON THE SHELL), off by default: the pattern stays on the game
  picture only.
- **Long DLC names** slide sideways on the highlighted row and on the item page, so you can read all of them.
- **Games TamaNest cannot play** (other Tamagotchi models, or a damaged file) now say so in the list instead of
  failing to start.

## Improvements

- **English-patched Meets (Fantasy, Pastel, Sanrio, Sweets):** fixed the room turning green and the grey copies of a
  pet's ears or face. This came from the English patch itself, and TamaNest now corrects it when the game starts; your
  ROM file is not changed. If a save already shows a green room, change room once (for example go outside and back).
- **EZGROW ages:** after EZGROW the pet's age in years is right straight away, instead of jumping the next day.
- **Big patches and VDPs:** the P's with all the English patches, VDPs and lots of DLC no longer runs out of room for
  its save data. Games that take patches keep extra memory free for them, and if memory does run short, DLC now says
  NOT ENOUGH MEMORY with a tip instead of showing no files.
- **Custom shells** load again in games with very big saves.
- **Closing the quick menu** wakes the game if it switched its screen off while the menu was open.
- **Loading screen pets** have steady sizes and a steadier walking pace.
- **Meets and On** are named correctly in the list whatever the ROM file is called.
- **Classic SCREEN OFF** now waits 50 seconds by default, with more choices (30 seconds to 5 minutes).

# TamaNest 1.13.0

## New

- **Connect two TamaNests:** the games' own connection menus now work between two TamaNests, over the air, just like
  pointing two toys at each other. Play, visits, presents and the rest, for Plus Color, Hexagontchi, iD, iD Lovely
  Melody, iD L and P's. Start the connection on both, as on the real toys. Both TamaNests need version 1.13.0 or
  newer. (4U, 4U+, Meets and On all connect differently; they come later.) P's connections take a while to link for
  now; they will load faster in a future update.
- **BORDER TEXT** (quick menu > BORDER): the border clock and battery are now easy to read on dark shells. AUTO
  switches to light text on a dark shell colour or picture; DARK and LIGHT choose one yourself.
- **12 or 24 hour clock** (SETTINGS > DATE/TIME > CLOCK).

## Improvements

- **Saves with big patches and lots of DLC:** a game with a lot of changed save data (for example the Japanese P's
  with the English patches and many downloads) now goes into the fast-load store by itself, so it no longer runs short
  of memory. If a game ever does run out of room for its save data, TamaNest now stops it straight away, so only the
  last few minutes are lost instead of the whole session.
- **GAME SPEED:** above x1, TamaNest keeps saving every 5 minutes, also while the game's screen is off.
- **Waking from menu sleep:** fixed a rare freeze on the 2.16 when waking up from the menus.
- **Pets in the game list** are drawn with the same pixel grid as the menus.

# TamaNest 1.12.0

## Thank you, Rurounik

The 4U / 4U+ BUMP, Touch Spot cards and app link, and the classic EZTOOLS are **Rurounik**'s work. I brought them
into TamaNest and tested them. Thank you, Rurounik!

## New

- **BUMP for the 4U and 4U+** (quick menu > GAME > BUMP): the toy's own NFC BUMP without a second toy. Choose it on
  the home screen while your pet is awake; if a little animation is playing, TamaNest waits and tries again.
- **Touch Spot cards and app link for the 4U and 4U+:** with Rurounik's companion app on an Android phone or tablet,
  TamaNest receives Touch Spot cards and links with the app over Bluetooth.
- **Classic EZTOOLS** (quick menu > EZTOOLS): EZCARE and EZGROW for P1, P1 (Japan), P2, Angel, Morino, Umino,
  Genjintchi, Mothra, Tamaotch (EZGROW moves it on by an hour), Yasashii, Digimon V1 (English), V2, V3 and V4,
  Connection V3, Uratama, Tama-Go and Friends, plus EZGOTCHI (points) for Connection V3, Uratama, Tama-Go and Friends.
  The Santaclautchi has EZCARE.

## Improvements

- **Saves while the pet sleeps:** while the game's screen is off, TamaNest now saves every hour (every 5 minutes
  while you play). Before, a sleeping pet was sometimes saved only when you left the game.
- **P's catch game:** its occasional slow moments should be much less noticeable now, as the game no longer races
  ahead afterwards to catch up.
- **EZGROW** now also works on the Japanese P's and on more 4U+ dumps.

# TamaNest 1.11.0

## Thank you, Rurounik

EZGROW for Plus Color, iD, iD L, P's, 4U and 4U+, VIRTUAL DEKA and the Devilgotchi's EZTOOLS are **Rurounik**'s
work. I brought them into TamaNest and tested them. Thank you, Rurounik!

## New

- **EZGROW** (quick menu > EZTOOLS): your pet grows to its next stage now. TamaNest only brings the moment forward;
  the game evolves the pet itself, with its own animation. Works for Plus Color, Hexagontchi, iD, iD Lovely
  Melody, iD L (incl. 15th Anniversary and Princess Spacy), P's English, 4U, 4U+ English and Meets/On/Some. On
  Meets/On/Some, TamaNest asks the game itself whether the pet is asleep,
  and if it is, EZGROW waits for another time.
- **VIRTUAL DEKA** (quick menu > EZTOOLS): donate 1000 Gotchi Points to the Big Heart Tamagotchi for the
  Magokorotchi item. For Plus Color, Hexagontchi, iD, iD Lovely Melody and iD L (incl. 15th Anniversary and Princess
  Spacy).
- **Devilgotchi EZTOOLS:** EZCARE and EZGROW for the Devilgotchi.
- **Battery percentage while playing:** quick menu > BORDER > BATTERY: OFF, ICON or ICON+%.
- **5% steps** for SOUND and BRIGHTNESS (SOUND now goes down to 5%).
- **DARK MODE** (SETTINGS > SCREEN): dark menus, in every menu colour.
- **DLC pictures:** ADD FROM SD shows a picture of each item, and B on an item opens a page with a big picture,
  its name and what it is. The lists of installed items show pictures and names too.

## Improvements

- **Wi-Fi and MyMeets after a Meets/On game:** TamaNest now keeps more memory free, so CHECK ONLINE no longer
  restarts TamaNest after a Meets/On game, and MyMeets gifts save at full speed.
- **Meets/On "CANNOT LOAD SAVE":** when the ROM store was full, a Meets/On game could run short of memory and refuse
  its save (the save itself was never harmed). It now goes into the ROM store instead (the first start after that
  takes a little longer).
- **Walking pet:** the P's loading-screen pet no longer mixes in pictures of its earlier stages.

# TamaNest 1.10.0

## New

- **Classic pets in the menu:** CLASSIC TMGC now shows each classic's pet next to its name, like COLOUR TMGC, with
  the pet's age for most Tamagotchis and the Digimon (AGE 3). The pet is found on the toy's own dots while you play,
  so a game shows its pet after its next save. The loading screen shows it too, and SETTINGS > SCREEN > LOADING > PET
  works for the classics as well.
- **Classic families:** editions of the same classic (for example P1, P1 JAPAN and P1 EN) are grouped into one row,
  like the colour games.
- **CLOCK SYNC:** quick menu > GAME > CLOCK SYNC, for each game. ON (as before): the game's clock follows the
  device's clock. OFF: the game keeps its own time, so a time you set in the game stays.
- **English-patched Meets:** the Meets English patch now runs at full speed with fast saves, and a pet's name no longer
  shows up before its speech bubble or on top of menus.
- **FAST MENUS is faster:** the On's menus now open and scroll about as quickly as you can press, and closing a menu
  with C goes straight back to the room (the toy normally waits half a second there). Only the menus are sped up:
  the pet, walks, outings and games keep their normal speed.
- **10-icon skins:** a skin's `icons.png` can now replace the 10 icons of Connection V3 and Uratama (two rows of five,
  or one row of ten).

## Improvements

- **The COLOUR TMGC list opens quickly after a restart:** TamaNest remembers which ROMs it has already checked.
- **Meets/On animations during big saves:** to get through a big save quickly (for example hatching after a marriage
  or a MyMeets gift), TamaNest used to run the whole game faster, so an animation playing at the same time could look
  sped up. Now only the writing of the save is quicker; the pet and its animations keep their normal speed.
- **MyMeets gifts save faster when memory is short:** when Bluetooth has to borrow memory from TamaNest's fast Meets/On
  engine, a gift's save used to slow right down. In that case it is now about 3 times faster. More work on this is on
  the way, so that Bluetooth does not need to borrow at all.
- **Classic toys use a little less battery** while their screen is off. Further battery improvements are being worked
  on.

## Known issue

- **CHECK ONLINE after playing a Meets/On game** can restart TamaNest once (nothing is lost). Check again after the
  restart. A fix is being worked on.

# TamaNest 1.9.2

## Thank you, Rurounik

Much of this release is **Rurounik**'s work again: Uratama, Santaclautchi and Devilgotchi, the faster colour-game
pictures, the idea for the PIEZO sound, and the report that led to the fix for the 30-second hiccups. I brought it
into TamaNest and tested it on both boards. Thank you, Rurounik!

## New

- **Three more classic toys:** **Tamagotchi Santaclautchi**, **Tamagotchi Devilgotchi** and
  **Ura Jinsei Enjoi! Tamagotchi Plus (Uratama)**. Their clocks follow the device's clock
  like the other classics, and each has its own icons. Santaclautchi's date and time screens need a long press of C
  (about a second). The Devilgotchi runs from Rurounik's Devilgotchi file (`.tnx`), not a plain dump.
- **The CLASSIC TMGC list opens much faster:** TamaNest remembers the ROMs it has already checked.
- **No more hiccups every 30 seconds:** checking for the pet's picture now waits until the game is idle.
- **Smoother colour games:** pictures are passed on as soon as the game has finished drawing them (at most 40 a
  second), and loading screens draw faster.
- **PIEZO sound for colour games:** quick menu > GAME > AUDIO > PIEZO gives a colour game the brighter sound of a
  real toy's buzzer, like the Meets/On.
- **LCD COLOURS** is now its own setting (SETTINGS > SCREEN, or quick menu > DISPLAY), and LCD EFFECT only chooses
  the pattern (GRID, MATRIX or STRIPE). On the LCD 1.54 LCD COLOURS is off by default.
- **Shell pictures:** a picture saved as WebP with a `.png` name now gets a clear message ("SAVE IT AGAIN AS PNG"),
  and PNG pictures need less memory to load. If one still cannot load because the game leaves too little memory, the
  screen says so.

# TamaNest 1.9.1

- **Walking pet on the loading screen:** SETTINGS > SCREEN > LOADING has a third choice, PET: the game's pet walks
  along the loading bar. TamaNest collects a few pictures of the pet's own animation while you play at home and keeps
  them when the game saves. A game without a pet picture yet shows the egg. The pet learns which way to face by
  watching where it walks, so give a game a minute or two at home after updating.
- **Pets in the menus face the front or to the right**, never to the left.
- **Loading bar:** when a game loads quickly, the egg or pet now rolls smoothly to the end instead of jumping.
- **Pet names in the game list:** the English P's now shows the pet's character name, like PETITHANATCHI - AGE 0 -
  GEN 1 (read from your own ROM; babies and young forms keep just the age and generation).
- **Long lines in the game list** slide sideways on the highlighted game, so nothing is cut off. Other rows end in
  "..".
- **Games without a pet picture** show an egg in the game list.
- Pet pictures no longer pick up bits of the room around their edges, and pictures shown at their own size get the
  same LCD look as the rest.

# TamaNest 1.9.0

- **Your pets in the game list:** COLOUR TMGC shows each game's current pet next to its name, bigger rows with the
  pet's age and generation underneath (for example AGE 4 - GEN 1; the English On also shows the pet's name, like
  POMPOTCHI - AGE 1 - GEN 2). The picture is taken from the game screen while you play at home and kept when the game
  saves, so a game shows its pet after its next save. Games without a pet yet show when they were last played. The
  loading screen shows the pet under the bar.
- **Custom shells:** put any number of shell pictures (480x480 PNG or BMP) in `skins/TMGC COLOUR SHELLS/`, then in a
  colour game open quick menu > BORDER > CUSTOM SHELLS and step through them with A and B. Each game keeps its own.
  The colour list is now called SHELL COLOURS.
- **Skins for every ROM of a toy:** a skin folder named like the `roms/` folder (for example `skins/PS/`) is used by
  all ROMs of that toy.
- **Fixed (LCD 1.54):** the screen could freeze when waking TamaNest from menu sleep.

# TamaNest 1.8.3

- **Meets/On/Some locations:** two downloaded locations at a time (it was one), like the toys themselves. Also fixed:
  on the Meets and Some, adding a location changed the wrong setting in the pet's data, so the location did not show.
- **DLC folders:** subfolders always show now, also in folders with hundreds of files (before, a folder stopped
  being read after 200 entries). Big folders open faster after the first visit.
- **Homebrew classic ROMs:** any 12 KB `.bin` made for the P1 / P2 hardware is listed under CLASSIC TMGC by its file
  name and runs like a P1. Its clock is its own (it does not follow the device's clock).

# TamaNest 1.8.2

- **Classic toys:** smoother scrolling, for example the Digimon and P1 clock screens. Based on Rurounik's display
  timing, thanks Rurounik!
- **Classic toys with a skin** draw faster.

# TamaNest 1.8.1

- **Pokémon Breeder mini:** the left and middle keys are swapped. The left key is now A and the middle key is B.
  Before, carrying the egg meant holding the middle key, and on the AMOLED 2.16 holding that key switches the device
  off.
- Fixed a crash that could happen when waking TamaNest from menu sleep after playing a game.

# TamaNest 1.8.0

## Thank you, Rurounik

This release brings **Rurounik**'s Vintage Classics work into TamaNest's classic toys: two new toys, English patches
and a Digimon battle update. TamaNest has one classic engine for all of it, so your saves and settings work the same
for every toy. Thank you, Rurounik!

## New (beta)

These are new and have only had a little testing so far. Please report anything odd on GitHub or Discord.

- **Digimon D-Power (EU 1.01):** walk with the device to count steps, touch the top, bottom, left or right of the
  screen for its arrow buttons, and swipe down from the top of the screen when it asks for a card.
- **Pokémon Breeder mini (English)**, through the PokeMini emulator by JustBurn: left key = B, middle key = A, right
  key = C, and touch near an edge of the screen for the D-pad. Put the Pokémon mini BIOS (`.min`, 4 KB) in `roms/`
  as well; without it PokeMini's free BIOS is used.
- **English patches of the classic toys:** English Tamagotchi and Digimon ROMs are listed next to the originals. A file
  named like `TamagotchiP1_EN.bin` shows as EN, other patched copies as MOD. The 32 KB English Digimon patches work
  too.
- **Digimon battles:** with the English Digimon patches, an opponent from another version is drawn as it looks in its
  own version.

## Changes

- **Classic toys' fourth input** (Angel, Morino, Umino, Genjintchi and Tamaotch's shake) is now A, B and C together.
  A+B and A+C now reach the game as two buttons, as on the real toys.
- **Classic toys' quick menu** opens only when C is held on its own, so button chords never open it.
- **CLASSIC TMGC** can list up to 64 games (it stopped at 24).
- **LCD 1.54:** the low brightness settings (10% to 60%) are dimmer, for playing in the dark. Holding B to power off
  only counts when B is held on its own.

## Known issues

- **Pokémon Breeder mini:** its clock keeps its own time from the save; it is only set from TamaNest's clock when the
  game starts fresh.
- **Meets/On/Some after MyMeets (LCD 1.54):** receiving an item can still be slow, and TamaNest restarts when you leave
  the game afterwards. Your game is saved before the restart.

<br>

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
