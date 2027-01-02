# <img src="docs/logo.png" width="44" height="44" align="absmiddle" alt="TamaNest logo"> TamaNest

[![Discord](https://img.shields.io/badge/Discord-join%20the%20community-5865F2?logo=discord&logoColor=white)](https://discord.gg/X9EURyrZmZ)

A Tamagotchi emulator for the **Waveshare ESP32-S3-Touch-AMOLED-2.16** and the **Waveshare ESP32-S3-LCD-1.54**,
built on the emulators by **maragotchi**
([TamaEmu](https://github.com/maragotchi/tamaemu)) and **mameise** ([Paramix Studio](https://github.com/mameise/Paramix-Studio)).

TamaNest runs the original firmware dumped from toys you own, so your pet grows, plays and keeps time much like the
real toy. It's not perfect yet. Some things still behave a bit differently, and they're listed on the
[issues page](https://github.com/WavieGotchi/TamaNest/issues), where you can also report any issues you find.

Questions, help or ideas? Join the [TamaNest Discord](https://discord.gg/X9EURyrZmZ).

## Screenshots

| | | |
|:-:|:-:|:-:|
| <img src="docs/screenshots/menu-home-2.png" width="240" alt="TamaNest main menu"> | <img src="docs/screenshots/game-list.png" width="240" alt="Game list"> | <img src="docs/screenshots/loading.png" width="240" alt="Loading a game"> |
| Main menu | Game list (editions grouped by toy) | Loading a game |
| <img src="docs/screenshots/quick-menu-2.png" width="240" alt="Quick menu"> | <img src="docs/screenshots/settings-2.png" width="240" alt="Settings"> | <img src="docs/screenshots/date-time.png" width="240" alt="Date and time"> |
| Quick menu (while playing) | Settings | Date and time |

## Supported Firmwares

| Toy | Status |
|---|---|
| Tamagotchi Plus Color | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest |
| Hexagontchi (Plus Color edition) | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest |
| Tamagotchi iD | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest |
| Tamagotchi iD Lovely Melody ver. | Full speed (the rhythm arcade game slows down), custom status bars, EZTOOLS, connects to a second TamaNest |
| Tamagotchi iD L, incl. 15th Anniversary and Princess Spacy ver. | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest |
| Tamagotchi P's | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest |
| Tamagotchi 4U | Playable, but needs further optimisation before it is perfect; custom status bars, EZTOOLS, BUMP, Touch Spot cards and app link |
| Tamagotchi 4U+ | Playable, but needs further optimisation before it is perfect; custom status bars, EZTOOLS, BUMP, Touch Spot cards and app link |
| Tamagotchi Meets/On/Some | Full speed, MyMeets over Bluetooth, FAST MENUS, custom status bars, EZTOOLS, DLC, connects to a second TamaNest. Tested: On Magic, Fairy and Wondergarden, Meets Magic (can slow down a little in busy scenes), Some Fairy, and Meets Sanrio (with the English patch) |
| Tamagotchi M!X (20th Anniversary, Dream (both firmwares), Gift, Melody, Sanrio, Spacy ver.) | Full speed, custom status bars, EZTOOLS, connects to a second TamaNest (M!X with M!X) |

English and Japanese dumps both work. Special editions are recognised automatically when they are known.
"Connects to a second TamaNest" means the game's own connection menu works between two devices running TamaNest, over
their radios (no Wi-Fi network needed).

### Digimon Color and Pendulum Color (COLOUR DIGIMON)

| Toy | Notes |
|---|---|
| Digimon Color (Digital Monster Color, incl. the English 20th edition with both partners), Pendulum Color (incl. Ver. 8 and 9) | Patched and modded cartridges run as the version they are built on. Status bars with the hearts from your own ROM, the shell, LCD effects and screenshots like the other games. DIGIMON BANK (quick menu): keep Digimon on the SD card and swap them with the one on your cartridge, with a Digidex. EZTOOLS: EZCARE (meters full, calls cancelled, sickness cured), EZMISTAKE and EZGROW. MISTAKES under the picture, POOP (quick menu > GAME: NORMAL, PINK or RAINBOW). Online battles with a friend over Wi-Fi (see Online play). Pendulum Color: shake the device for the pendulum (motion sensor). Battles with a second TamaNest (both on the same TamaNest version) |

Each game ROM is a `.bin` in `roms/` like the other games. The toy's own internal ROM (BIOS) is needed too, in a `bios/`
folder on the card: `bios/internal_rom_221017A.bin` for the Digimon Color and `bios/internal_rom_231024A.bin` for the
Pendulum Color (TamaNest says CHECK BIOS FOLDER if it is missing). Dumps of played cartridges (with their own saved pet)
and English-patched ROMs work too: patched ones are listed with EN (name the file with "patch" or "english"), and the
fan-made Ver.6 is listed as DMC VER.6.

### Classic toys (CLASSIC TMGC, CLASSIC DIGIMON and CLASSIC OTHER)

| Toy | Notes |
|---|---|
| Tamagotchi P1, P1 (Japan), P2 | |
| Tamagotchi Angel, Morino, Umino | Press A, B and C together for the toy's fourth input, or tap the device (motion sensor; what the games use it for is still being tested). A+B and A+C reach the game as on the toy |
| Tamagotchi Genjintchi | Press A, B and C together for the toy's fourth input |
| Tamagotchi Mothra | |
| Tamagotchi Tamaotch | Shake the device (motion sensor), or press A, B and C together |
| Tamagotchi Santaclautchi | The date and time screens at the start need a long press of C (about a second) |
| Tamagotchi Devilgotchi | Needs Rurounik's Devilgotchi file (`.tnx`, 1 MB), not a plain dump |
| Tamagotchi Yasashii | Six lamp buttons above and below the game: tap them, or move the cursor with A and hold A to press; B and C are select and cancel |
| Digimon V1 (English and Japanese), V2, V3, V4 | Battles: choose connect in the battle menu, then tap the screen to fight one of your other Digimon ROMs. With the English patches the opponent is drawn as it looks in its own version |
| Tamagotchi Mini (2017) | |
| Digimon D-Tector (US v2) (beta) | Walk with the device to count steps (motion sensor). Touch the left half of the screen for the light sensor, the right half for the trigger. The step counter, light sensor and trigger were reworked in 1.6.0 and are still untested |
| Tamagotchi Connection V3 | |
| Ura Jinsei Enjoi! Tamagotchi Plus (Uratama) | |
| Tamagotchi Friends | The screen fills the width of the game area, icons above and below. Friends link: in the game's connection menu (EXCHANGE, BFF, VISIT, SPECIAL) TamaNest shows a list instead of the radio: meet a new friend or one you have met before. No second toy needed. Quick menu > GAME > BUMP LIMIT lifts the daily limit |
| Tamagotchi Tama-Go | The screen fills the width of the game area, icons above and below. Figures: put your figure dumps in `dlc/TAMAGO/`, then quick menu > DLC |
| Digimon D-Power (EU 1.01) (beta) | Walk with the device to count steps (motion sensor). Touch the top, bottom, left or right of the screen for its arrow buttons. When it asks for a card, swipe down from the top of the screen |
| Pokémon Breeder mini (English) (beta) | Left key = A, middle key = B, right key = C; touch near an edge of the screen for the D-pad. Put the Pokémon mini BIOS (`.min`, 4 KB) in `roms/` too; without it PokeMini's free BIOS is used |
| Pocket Pikachu (beta) | A, B and C are its A, B and START keys; touch near an edge of the screen for its D-pad, the middle for SELECT. Walk with the device to count steps (motion sensor). The toy itself reads its buttons only about twice a second, so its reactions are slow; TamaNest holds a quick tap until the toy has read it |

Put the ROM files (12 KB to 1 MB `.bin`, `.min` for the Pokémon mini, `.tnx` for the Devilgotchi) in `roms/` like the others; TamaNest recognises
these exact dumps and lists them in the main menu: the Digimon (V1-V4, D-Tector, D-Power) under CLASSIC DIGIMON, the
Pokémon mini games and Pocket Pikachu under CLASSIC OTHER, all the others under CLASSIC TMGC. English patches of the classic Tamagotchis and
Digimon work too (beta): a file named like `TamagotchiP1_EN.bin` is listed with EN, other patched copies with MOD. Homebrew made for the P1 / P2 hardware (any other 12 KB `.bin`) is listed by its file name and runs like a P1 (its clock is its own). Their clock follows the device's clock: set it once on the toy's own clock
screen and it jumps to the right time. Saves work as for the colour toys (no export; status bars with hunger and happy hearts for most of them, care mistakes for the P1, P2 and Angel; EZTOOLS for most of them, see below). Quick menu >
PICTURE > PALETTE gives the LCD other colours (22 sets, or your own).

> **Untested versions:** a firmware version that has not been tested and optimised yet will run, but it is likely to
> be slow in busy scenes (TamaNest shows a note the first time). Please open an issue or a request on
> https://github.com/WavieGotchi/TamaNest so it can be added.

> **Other devices:** TamaNest runs on the Waveshare ESP32-S3-Touch-AMOLED-2.16 and the Waveshare ESP32-S3-LCD-1.54.
> If you would like support for another ESP32-S3 device, please open a request (issue) on
> https://github.com/WavieGotchi/TamaNest.

## What you need

- A Waveshare ESP32-S3-Touch-AMOLED-2.16 or a Waveshare ESP32-S3-LCD-1.54 (with its battery).
- A microSD card, **8–32 GB, formatted FAT32** ("MS-DOS (FAT)" on a Mac). Bigger cards come as exFAT and are not read.
- The ROM files of your own toys (`.bin`). TamaNest does not include any ROMs.

## Installing

1. Open the TamaNest installer page, https://waviegotchi.github.io/TamaNest, in **Chrome or Edge** on a computer, or in
   **Chrome on an Android phone or tablet** (connected with a USB-C cable or adapter).
2. Connect your device with a USB-C data cable and press **INSTALL / UPDATE** under your board. The installer
   checks the device first and warns you if you picked the other board's version.
3. First install: select the erase.

Later updates: do NOT select erase — settings, saves, and your ROMs will not be erased.

Coming from a version before 1.4.0? Reinstall once from the installer page (without erase). 1.4.0 divides the
device's memory differently to make room for future updates; TamaNest reminds you after each update until
it is done.

## The LCD 1.54

Everything works the same on both boards, with a few differences on the smaller LCD 1.54:

- **Screen:** 240 x 240 pixels, so the game is drawn at 1.5 screen pixels per game pixel with softened edges (the
  AMOLED 2.16 shows each game pixel as a crisp 3 x 3 block). SIZE offers NORMAL, LARGE and FULL, plus SHARP: each
  game pixel as a crisp 2 x 2 block, filling the screen and cutting a little off the edges.
- **Typing:** Wi-Fi passwords are typed with the buttons, or use SET UP BY PHONE.
- **Clock:** the board has no clock chip with its own battery, so the clock stops while it is switched off. TamaNest
  remembers the time it was switched off and asks at the next start: CONTINUE FROM that time, SET FROM INTERNET (a few
  seconds) or set it BY HAND.
- **Colours:** SATURATION goes up to 120 % (default 100 %). LCD COLOURS (softer, LCD-like colours) is off by default.
  LCD EFFECT offers OFF, MATRIX and STRIPE; MATRIX and STRIPE need SIZE SHARP (at the other sizes they show no
  pattern), and choosing SHARP turns MATRIX 1X on. There is no pixel grid in the menus on this board.
- **Power:** hold the middle key (PWR) for 5 seconds: TamaNest saves the game and switches off when you let go.
  Press the middle key to switch on. (On USB power the board stays on.)

## SD card

```
roms/          your ROMs (.bin), loose or in folders (two levels). TamaNest can sort them like the main menu:
               COLOUR TMGC/ (with one folder per toy: COLOR, ID, IDL, PS, 4U, 4UPLUS, MIX, ON),
               COLOUR DIGIMON/ (DMC, PENC), CLASSIC TMGC/, CLASSIC DIGIMON/ and CLASSIC OTHER/
bios/          the Digimon Color / Pendulum Color internal ROMs (see above)
saves/         TamaNest saves (one per game, plus safety copies;
               saves/backups/ keeps each game's save from the start of the last 7 days)
dlc/           DLC files, one folder per game: ID, IDL, PS, 4U, 4UPLUS, ON (also locations), TAMAGO (figures)
exports/       exported saves (quick menu > EXPORT SAVE)
screenshots/   screenshots (quick menu > SCREENSHOT; see them in the main menu's SCREENSHOTS)
skins/         your own pictures: CUSTOM SHELLS/, CUSTOM ICONS/ and CUSTOM BACKGROUNDS/, a folder for each game
               list in each (see Custom shells and Skins below)
update/        put tamanest.bin here to update without a computer
```

TamaNest creates these folders the first time it starts with the card. An optional `wifi.txt` can sit next to them
(see Updates below), an optional `shells.txt` with your own shell colours (see Shell colours below) and an optional `themes.txt` with menu themes (see Menu themes below). You can copy files without a card reader from **FILE TRANSFER** in the main menu:

- **NESTMANAGER**: open TamaNest in any web browser on the same Wi-Fi (phone, tablet or computer). Scan the QR
  code on TamaNest's screen, or type the address and code it shows. Four tabs:
  - **GAMES & SAVES**: every game with its pet, age and last save. Download, replace or delete a save, restore one of
    the daily backups, or give a save without a game to the right game. Before a save is replaced, the current one is
    copied to saves/backups/.
  - **SCREENSHOTS**: your screenshots and GIFs by game. View them full size, download them (as PNG), rename or delete
    them; tick several to download or delete them together.
  - **SHELLS**: your custom shells in their five lists. Upload pictures (drop them onto a list; any picture becomes a
    480x480 PNG), move shells between lists, rename or delete them.
  - **FILES**: the whole card. Upload, download, delete, make folders; tick files or folders to rename, move or copy
    them: MOVE or COPY, open the folder they should go to, then PASTE HERE. (Folders can be moved but not copied. A
    game keeps its save under its file name, so if you rename a ROM, rename its files in saves/ too.)

  Every delete asks first.
- **USB DRIVE**: the card shows up as a drive on your computer (Mac, Windows, Linux, Android with USB-OTG). Eject the
  drive, then press C.

### Shell colours

To add your own colours to the SHELL COLOURS list, put a text file called `shells.txt` in the top folder of the SD card, one
colour per line with a name (up to 10 letters) and a hex colour:

```
# my shells
GOLD=#E8C878
MINT GREEN=#A8D8B8
SUNSET=#FF8040
```

Light and middle shades work best: the battery and clock are drawn in a darker shade of the shell. A game keeps its
colour even if you later change or delete the file.

### Custom shells

Put as many shell pictures as you like (PNG or BMP, 480x480 fits exactly; the middle is hidden under the game) in
`skins/CUSTOM SHELLS/`, in the folder for the game list they suit: `COLOUR TMGC`, `COLOUR DIGIMON`, `CLASSIC TMGC`,
`CLASSIC DIGIMON` or `CLASSIC OTHER` (you can make more folders too). In any game, quick menu > SHELL > CUSTOM
SHELLS lists the folders (the game's own list first), then steps through a folder's pictures with A and B while the
game stays on screen (C when you are done). NONE at the top takes the picture away. Each game remembers its own
picture. Choosing a colour in SHELL COLOURS goes back to plain colours. (Pictures from the old
`skins/TMGC COLOUR SHELLS/` folder are moved to `CUSTOM SHELLS/COLOUR TMGC/` automatically. So are shell pictures
inside skin folders, once: `skins/DIGIMON V1/shell.png` becomes `CUSTOM SHELLS/CLASSIC DIGIMON/DIGIMON V1.png`, and
the games that used it keep it as their custom shell.)

### Menu themes

SETTINGS > MENUS > THEME > CUSTOM lets you pick TamaNest's four menu colours yourself (CUSTOM COLOURS). SAVE TO SD
CARD there adds them to a text file called `themes.txt` in the top folder of the SD card, so you can share them. Themes
in that file appear in the THEME list under the line, up to 16, one per line with a name (up to 10 letters) and four hex
colours: background, faded text, text, highlight:

```
# my themes
NIGHT SKY = #101828, #506080, #E8F0FF, #283850
PEACH = #FFE0C8, #C89878, #402818, #F0B890
```

A theme you choose is remembered even if you later change or delete the file. CUSTOM and shared themes use exactly
their own colours, so DARK MODE does not change them (make a dark one instead).

### Skins

Classic toys can also have their own icons and the picture behind their LCD dots. They work like custom shells: put
the pictures (PNG or BMP) in `skins/CUSTOM ICONS/` or `skins/CUSTOM BACKGROUNDS/`, in the folder for the game list
(`CLASSIC TMGC`, `CLASSIC DIGIMON`, `CLASSIC OTHER`, or one you make), and choose them per game in the quick menu >
SHELL > CUSTOM ICONS and CUSTOM BACKGROUND (NONE takes a picture away). Any game may use any picture.

- Backgrounds: the picture behind the LCD dots (480x480 fits exactly; 128x128 works too), not for the Pokémon mini.
  Transparent parts show the shell.
- Icons: classic toys with 8 icons, either one row of 8 (128x16) or two rows of 4 (64x32), in the toy's order.
  Connection V3, Uratama, Tama-Go and Friends have 10 icons: one row of 10 or two rows of 5 (160x64 fits well), or
  (Tama-Go, Friends) a square picture of the whole screen with each icon where it shows. Dark pixels make the icon;
  light or transparent pixels are left out.
- Tamagotchi Yasashii: its CUSTOM ICONS picture is its six buttons, as a grid of 3 columns and 4 rows (192x256 fits
  exactly): top buttons (food, smile, heart) unlit, then lit, then bottom buttons (bath, light, scale) unlit, then lit.
  Transparent parts show the shell.

Skins made the old way (a folder in `skins/` named after the game, with `shell.png`, `screen.png`, `icons.png` or
`buttons.png` in it) are moved automatically: `skins/DIGIMON V1/icons.png` becomes
`CUSTOM ICONS/CLASSIC DIGIMON/DIGIMON V1 ICONS.png`, `screen.png` becomes `... BACKGROUND.png` in CUSTOM BACKGROUNDS,
and `shell.png` goes into CUSTOM SHELLS. The games that used them keep them as their choices.

TamaNest doesn't come with any skins. Only use pictures you made yourself or have permission to use.

## Controls

The three buttons on the top edge are **A, B, C** (left to right; SETTINGS > BUTTONS turns the screen if
you prefer the buttons at the bottom, or on the left or right side for one-handed play, where they read A, B, C from
top to bottom). BUTTONS in a game's quick menu (GAME) changes it for that game only, and TamaNest remembers it, so for
example the Digimon can have their buttons on the side and the Tamagotchis at the bottom.

| | |
|---|---|
| Menus | A next, B choose, C back |
| In a game | A, B, C are the toy's buttons |
| Hold C for 2 s | Quick menu (the game keeps running) |
| Tap C, then hold C for 2 s | Save and back to the game list |
| A and C together | The fourth input of Angel, Morino, Umino and Genjintchi |

## Features

| Feature | What it does |
|---|---|
| **Feels like the real toy** | Runs the toy's own firmware with its own sounds and evolutions; the date and time follow the device's clock; the pet sleeps and wakes like the toy. |
| **Clock sync** | Quick menu > GAME > CLOCK SYNC, for each game: ON (the game's clock follows the device's clock) or OFF (the game keeps its own time, for example a time you set in the game). |
| **Automatic saves** | When you leave a game and every 5 minutes (every hour while the game's screen is off), plus a daily backup of each game's save (last 7 days). The game's own saves (purchases, items) are kept. |
| **ROM folders** | Put ROMs loose in `roms/` or in folders of your own (any depth; long file names work; up to 256 games per list). With AUTO, games copied anywhere else on the SD card are moved into `roms/` too. TamaNest offers once to sort known ROMs like the main menu: `roms/COLOUR TMGC/<toy>/`, `roms/COLOUR DIGIMON/<toy>/`, `roms/CLASSIC TMGC/`, `roms/CLASSIC DIGIMON/` and `roms/CLASSIC OTHER/` (SETTINGS > ROMS > ROM FOLDERS: AUTO / OFF). The main menu only shows the game lists that have games. ROMs sorted by TamaNest 1.14 or older (`roms/PS/`, `roms/CLASSIC/` ...) move to the new folders by themselves. If a ROM file changes, TamaNest notices, reads it again and asks before loading a save made with the old file (SAVE CHECK). |
| **Game list** | Each colour game shows its current pet (taken from the screen when the game saves) with its age and generation, for the Meets/On also its name, for example POMPOTCHI - AGE 1 - GEN 2. For the English P's also its name, for example PETITHANATCHI - AGE 0 - GEN 1 (long lines slide sideways on the highlighted game). Games without a pet yet show an egg and when they were last played. CLASSIC TMGC shows each classic's pet and, for most Tamagotchis and the Digimon, its age; editions of the same toy (for example P1, P1 JAPAN and P1 EN) are grouped into one row. SETTINGS > MENUS > SORT orders the lists by release year (OLDEST or NEWEST first), A-Z, MOST PLAYED or RECENT (last played first). The list opens quickly: TamaNest keeps it on the card (`saves/list_cache.bin`) and only reads a game again when its save has changed. The loading screen shows the pet too, or (SETTINGS > MENUS > LOADING > PET) the pet walks along the loading bar. |
| **Shell colours** | Quick menu > SHELL > SHELL COLOURS, for each game: AUTO (the toy's own colour), OFF, 19 built-in colours or your own (see below). At the normal size the colour changes live around the game. |
| **Custom shells** | Quick menu > SHELL > CUSTOM SHELLS: shell pictures from `skins/CUSTOM SHELLS/` (a folder for each game list) for any game, classics too, chosen live (see below). |
| **Friends link** | Tamagotchi Friends: EXCHANGE, BFF, VISIT and SPECIAL without a second toy. In the game's connection menu TamaNest lists a new friend to meet, or friends you have met before with their friendship level. |
| **Classic toys** | The original Tamagotchi (P1, P2, Angel, Morino, Umino, Genjintchi, Mothra, Tamaotch, Yasashii, Santaclautchi, Devilgotchi), Tamagotchi Mini (2017), Connection V3, Uratama, Friends and Tama-Go, the Pokémon Breeder mini (beta) and Pocket Pikachu (beta) in CLASSIC TMGC; Digimon V1-V4, the D-Tector (beta) and the D-Power (beta) in CLASSIC DIGIMON, with the LCD drawn dot by dot. |
| **Skins** | Your own pictures for a game's shell, and for the classic toys the screen behind the LCD and the icons (see Skins below). |
| **LCD effect** | SETTINGS > PICTURE, or quick menu > PICTURE: LCD COLOURS ON/OFF (softer colours like a real LCD; on by default on the 2.16, off on the 1.54) and LCD EFFECT, the pattern: OFF, GRID (a fine pixel grid), MATRIX (the 2.16's default: dark gaps between the pixels, like the real screens) or STRIPE (a red and a blue edge on each pixel), each explained on screen. INTENSITY (B steps 1X, 2X, 3X) sets how strong the pattern is. ON THE SHELL (off by default) puts the pattern on the shell, status bars, battery and clock too, at the normal size. Classic toys get LCD EFFECT too on the 2.16 (not the Pokémon mini), and their PICTURE menu also has LCD GAPS (thin lines between the dots, like the real LCD) and GHOSTING (dots fade out slowly, like a real LCD): gaps are on and ghosting is off unless you change them for a game. The main menu's SETTINGS > PICTURE > SIZE is the global default: the size for every game that has no size of its own. |
| **Menu colour** | SETTINGS > MENUS > THEME: TamaNest's menus in green, mint, sea glass, blue, lavender, pastel pink, pink, berry, amber or grey, or CUSTOM with your own four colours (CUSTOM COLOURS), saved to `themes.txt` to share; themes from that file are listed too. DARK MODE gives the built-in ones dark menus; BLACK makes the background pure black. |
| **Custom status bars** | Hunger and happiness beside the game, in each toy's own style (hidden while the pet is out of its home); hearts for most classic toys. MISTAKES adds the care mistakes underneath. On the LCD 2.16, SIZE SMALL puts the bars next to a smaller picture, with the pet's name and age underneath (NAME & AGE). The shell settings (clock, battery, text colour, status bars, food icons, mistakes) are kept for each game. |
| **Quick menu** | Hold C for 2 s while playing: brightness, sound, PICTURE (size, LCD colours and effect, saturation, palette), SHELL (shell colours, custom shells, text colour, status bars and their food icons, clock, battery icon or icon and percentage), GAME (game speed, clock sync, tone, fast menus or screen off, poop colour, buttons for this game), then EZTOOLS, DLC, BUMP on the 4U/4U+, screenshot, SAVE & QUIT, RESTART ROM, EXPORT SAVE. |
| **EZTOOLS** | EZGOTCHI: edit Gotchi Points. EZCARE: fill hunger and happiness, cure sickness. EZMISTAKE: raise or lower the care mistakes (wherever MISTAKES can show them). EZGROW: grow to the next stage now; the game plays its own evolution (Plus Color, Hexagontchi, iD, iD L, P's, 4U, 4U+ and Meets/On/Some; not while the pet sleeps). Digimon Color and Pendulum Color: EZCARE, EZMISTAKE and EZGROW (the Digimon is as old as if the time had passed; one that does not meet its next form's needs yet stays as it is). VIRTUAL DEKA: donate 1000 Gotchi Points to the Big Heart Tamagotchi for the Magokorotchi item (Plus Color, Hexagontchi, iD, iD Lovely Melody, iD L). Classic toys: EZCARE and EZGROW for P1, P2, Angel, Morino, Umino, Genjintchi, Mothra, Tamaotch, Yasashii, the Devilgotchi, Digimon V1 (English) to V4, Connection V3, Uratama, Tama-Go and Friends (EZGOTCHI too for the last four); EZCARE for the Santaclautchi. |
| **Export save** | Writes the game with your pet as a `.sav` / ROM image to `exports/`, cross compatible with TamaEmu and Paramix. Their exported `.sav` files work too: put them in `roms/` as they are (no renaming). |
| **BUMP, Touch Spot cards and app link (4U/4U+)** | Quick menu > BUMP on the home screen: the toy's NFC BUMP without a second toy. Touch Spot cards and the app link come over Bluetooth from Rurounik's companion app for Android. |
| **MyMeets (Meets/On/Some)** | Connect the MyMeets app (or MixingMeets) over Bluetooth, like the real toy: Gotchi Points, items and more. Bluetooth is only on while the game is in its app mode. |
| **Connect two TamaNests** | Plus Color, Hexagontchi, iD, iD Lovely Melody, iD L, P's, M!X, Meets/On/Some and Digimon Color / Pendulum Color: the game's own connection menu works between two TamaNests over the air, like pointing two toys at each other (play, visits, presents, battles). Start it on both, as on the real toys. Digimon: at BATTLE > CONNECT on both, tap **LOCAL** under the game on one of them (or press B). Both need the same TamaNest version. |
| **Online play** | Play with a friend anywhere in the world over Wi-Fi: Digimon Color and Pendulum Color battles, and the Tamagotchis' own connections (Plus Color and Hexagontchi, iD and iD L, P's with up to four players, 4U and 4U+, M!X, Meets/On/Some). Go to the game's own connection screen (for example BATTLE > CONNECT, or the Tamagotchi's connection menu): an **ONLINE** button appears under the game (tap it, or hold A for a second). Choose HOST to get a six-digit room code; your friend chooses JOIN and types it; then B on both starts. On the 4U, receiving at home is quick menu > 4U ONLINE. Each TamaNest runs its own game; only the data the game would send to the other toy travels. Online play goes through TamaNest's own relay server (hosted on Cloudflare): it passes the game's link data on and stores nothing - no ROMs, saves, Wi-Fi passwords or pictures. Both need the same TamaNest version. |
| **FAST MENUS (Meets/On/Some)** | Quick menu > GAME: the On's menus open and scroll faster than on the real toy, and closing a menu with C goes straight back to the room. Only menus: walks, outings, games and animations keep their own speed. |
| **Screenshots** | Quick menu > SCREENSHOT: on the LCD 2.16 a camera button appears on the screen (tap it; the X closes it), otherwise a 3-second countdown; the game screen is saved to `screenshots/`. The main menu's SCREENSHOTS lists them by game with a small picture: open one large, then MORE > SEND TO PHONE shows a QR code that opens the picture (as a PNG) on a phone on the same Wi-Fi, or DELETE. |
| **GIF clips** | Record 3, 5 or 10 seconds of the game as an animated GIF: the GIF button in the LCD 2.16's screenshot bar, or quick menu > RECORD GIF. Saved to `screenshots/`, played in SCREENSHOTS, and SEND TO PHONE sends the GIF. |
| **DLC** | Put download files (items, food, games, destinations - also community patches, which arrive as destinations; locations for Meets/On/Some, two at a time) in the game's folder in `dlc/` (subfolders are fine), then quick menu > DLC > ADD FROM SD, which shows a picture of each item (B opens a page with a big picture; A there shows the next one). Works for iD, iD L, P's, 4U, 4U+ and Meets/On/Some. Files whose check number does not match (often fan-made) show a **!** and can be added anyway. |
| **Tone** | Quick menu > GAME > TONE, for each game: ENHANCED (brighter, the default), FILTERED (softer), ORIGINAL (a plain buzzer tone; on Meets/On a match for the real toy's buzzer) or, for colour games, PIEZO (the Meets/On buzzer sound). The main menu's SETTINGS > TONE is the global default: the tone for every game that has no tone of its own; with PIEZO there, games without a PIEZO tone play ORIGINAL. |
| **Poop colour** | Quick menu > GAME > POOP, for each game: NORMAL or PINK on every colour Tamagotchi (Meets/On/Some and M!X too), NORMAL, PINK or RAINBOW on Digimon Color / Pendulum Color. Only the picture changes: saves and exports keep the game's own colours. |
| **Date and time** | Set it by hand, or once from the internet with your time zone. It is never changed automatically. 12 or 24 hour clock (SETTINGS > DATE/TIME > CLOCK). |
| **NestManager** | FILE TRANSFER > NESTMANAGER: manage saves (with backups), screenshots, custom shells and every file on the SD card from any web browser on the same Wi-Fi, no app needed. A new access code every time; it only runs while the screen is open. |
| **USB DRIVE** | FILE TRANSFER > USB DRIVE: the SD card appears on your computer (Mac, Windows, Linux, Android with USB-OTG), no card reader needed. It can also show a card TamaNest cannot read (e.g. exFAT) so you can reformat it as FAT32. |
| **Battery friendly** | The device sleeps while the ROM sleeps (about 0.7 % per hour for the colour toys on the AMOLED 2.16; the On and Meets sleep too, in short naps between bursts of game time); the TamaNest menus sleep after 1 minute of inactivity. |
| **Updates** | SETTINGS > UPDATE > **CHECK ONLINE** over Wi-Fi (pick your network and type the password on the touch screen (AMOLED 2.16) or with the buttons, set it up from your phone with SET UP BY PHONE, or put `ssid=` / `password=` lines in `wifi.txt` on the SD card - TamaNest saves them and removes the password from the file so that your network information is never left exposed); or copy `tamanest.bin` to `update/` and choose SETTINGS > UPDATE > SD CARD; or use the installer page. Wi-Fi is only on while checking or downloading. |
| **Safe updates** | Updates must be signed by TamaNest, so a changed or unofficial file is refused. A new version that fails to start falls back to the previous one automatically. |

## If something goes wrong

TamaNest cannot permanently damage your device: the ESP32-S3's built-in installer mode is always available.

- **Frozen?** AMOLED 2.16: hold the middle key (PWR) for about 10 seconds to switch off, then press/hold it to switch on.
  LCD 1.54: hold the middle key for 5 seconds and let go; if nothing happens, unplug the USB cable and the battery for
  a moment, then switch on with the middle key.
- **Will not start / reinstall:** hold the **BOOT key** (left key when the buttons are on top) while plugging the device into a computer (or Android
  phone/tablet), open the installer page in Chrome (or Edge) and press INSTALL. Reinstalling does not touch the SD card (settings, saves, ROMs).
- **A game crashed:** TamaNest does not save a ROM that stopped working; your last good save is kept (and the copy
  from before each session is in `saves/` as `.sav.prev`). Older copies, one per day for the last 7 days, are in
  `saves/backups/`: copy one into `saves/` and rename it to `<game>.sav` to go back to it. If a game misbehaves,
  quick menu > RESTART ROM restarts it from the game's own last save, like the toy's reset button.
- **Still stuck?** Ask in the [TamaNest Discord](https://discord.gg/X9EURyrZmZ).

## Credits and licence

TamaNest by **WavieGotchi** (https://github.com/WavieGotchi). Copyright (C) 2026 WavieGotchi.
TamaNest is free software under the **GNU GPL-3.0**.

- Source code: https://github.com/WavieGotchi/TamaNest
- Community: https://discord.gg/X9EURyrZmZ
- Emulator core: based on **TamaEmu** by maragotchi (https://github.com/maragotchi/tamaemu, GPL-3.0) and the embedded core of
  **Paramix Studio** by mameise (https://github.com/mameise/Paramix-Studio, GPL-3.0), extended
  with a generated threaded interpreter and native graphics routines.
- Meets/On core: the T18 core of **Paramix Studio** (T18Emu) by mameise (GPL-3.0), with TamaNest's translator to
  ESP32 code and native routines.
- Classic cores: the E0C6200 and GPL191X interpreters by **Rurounik**, written after **BrickEmuPy** by azya52
  (https://github.com/azya52/BrickEmuPy, CC0); the Connection V3 and Tama-Go / Friends cores of **Paramix Studio**
  by mameise (GPL-3.0; the V3 core after BrickEmuPy, the Tama-Go core a port of **tamago** by asterick), and
  mameise's icons for those three toys (and Uratama); the Uratama core (Rurounik's version of the Connection V3 core) and
  the Devilgotchi runtime by **Rurounik**; the D-Power core by **Rurounik** (from VPetGO); the Pokémon mini emulator
  **PokeMini** by JustBurn (GPL-3.0), through Rurounik's port.
- Digimon Color / Pendulum Color core: **Fakonov**'s GPCE4 emulator (GPL-2.0 or later, after **MAME**), ported to
  TamaNest by **Rurounik**.
- Thanks to **Rurounik** for the Tamagotchi M!X, the Digimon Color and Pendulum Color (and the Digimon Color 20th), the links between two TamaNests (M!X,
  Meets/On, Digimon Color), online play and its relay server, the classic toys and their extras (Uratama, Santaclautchi and Devilgotchi, the D-Power, the Pokémon mini port, English patch
  support, Digimon battles and their English-patch pictures, Tama-Go figures, Friends Bump and the Friends link, the
  TONE modes, the classic palettes, case taps, the Connection V3 restart, the D-Tector's step counter and touch
  inputs, the classic EZTOOLS), the 4U/4U+ BUMP, Touch Spot cards and app link, the MyMeets Bluetooth design, the button queue idea, the Meets/On drawing and speed-up ideas, the MATRIX
  and STRIPE patterns of LCD EFFECT, the safer Meets/On start, the Wi-Fi retries, and findings and faster screen
  updates for the LCD 1.54 (from their own port to that board).
- Classic status bars: the P1 / P2 RAM places from **SuperCodingBear**'s TamaKit notes
  (https://github.com/SuperCodingBear/tamakit, GPL-3.0; facts only, no code).
- Fonts: **Press Start 2P** (CodeMan38) and **Silkscreen** (Jason Kottke), SIL Open Font License 1.1.
- Installer: **ESP Web Tools** (Apache-2.0), and Google's **web-serial-polyfill** (Apache-2.0) for Android.
  USB drive: Espressif **esp_tinyusb**.
- Board support: Waveshare / Espressif ESP-IDF (the LCD 1.54 board support is TamaNest's own, with pins and panel
  set-up from Waveshare's examples).

See NOTICE.md for all credits and the additional licence terms (keep the credits and the About screen, mark
modified versions, do not use the TamaNest name for them).

Not affiliated with or endorsed by Bandai. Tamagotchi is a trademark of Bandai. Please only use ROMs of toys you own.

## How TamaNest was made

TamaNest was built by WavieGotchi with the help of an AI coding assistant (Claude Code). I directed the
work, made the design decisions and tested every change on the real device; the assistant helped write and
check the code.

It was not "prompt it and ship it". Every feature was tried on the hardware, often many times, and compared with
the real toys: start-up melodies and button sounds were measured against recordings of real devices, and the
emulator's speed-ups were checked against the original code until they produced identical results over hundreds
of millions of instructions. Battery life was measured in overnight runs, updates are signed and checked, and
the code was reviewed for safety (it never touches the parts of the chip that could break a device).

If you find something that isn't right, please open an issue on GitHub or tell us on [Discord](https://discord.gg/X9EURyrZmZ).
