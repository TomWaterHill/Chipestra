# Game definition XML format

Chipestra reads its list of games, ROM requirements and tracks from small XML files. This document
describes how to write or edit them.

## 1. Overview

- One XML file defines **one game**: which sound hardware it runs on, which ROM files that hardware
  needs, and the list of tracks (music and sound effects) shown for it.
- The files live in the `xml` folder next to `Chipestra.exe`, in that folder or in any folder below it. Every
  file with the extension `.xml` is read. Where a file sits has **no effect** on how the game is listed: the
  game list is built from what is written in the file. The files shipped with Chipestra are sorted into
  folders by board (see "Folders of the shipped files" below); your own files can go anywhere in the `xml` folder.
- All files are read once, **when Chipestra starts**. Restart Chipestra after adding or changing a file.
- Files are read in the order of their **path inside the `xml` folder**, written with `/` and compared by
  plain character code (so `Arcade/a.xml` comes before `Arcade/b.xml`, and `A/x.xml` before `B/x.xml`). The
  order matters only when two files use the same game ID (see section 3).
- The game list on screen is grouped as category, manufacturer, system (board), game, and games are
  sorted by their `title`. Tracks are shown in the order they are written in the file.

### Folders of the shipped files

The files shipped in `xml` follow one rule, so that a new file has an obvious place. This is only for tidiness;
the program ignores the folders.

```
xml/Arcade/<maker of the board>/<board>/<file>.xml
xml/Console/<maker of the console>/<console>/<publisher>/<file>.xml
```

- A folder name is the name written without anything except letters and digits (spaces, `-` and other marks
  are removed), keeping the capitals: `Data East` becomes `DataEast`, `68000 Based` becomes `68000Based`,
  `X-Board` becomes `XBoard`, `Caveman Ninja Hardware` becomes `CavemanNinjaHardware`. A leading `The ` of a board name is dropped (`The Ninja Warriors` is
  `NinjaWarriors`).
- The maker and the board (or console) are the ones shown in the game list (section 3); the console's
  publisher is the file's `manufacturer`. The category is `Arcade` or `Console`.
- The repository's tests check that each shipped file is in the folders its content names.

Examples: `Arcade/Sega/XBoard/gprider.xml`, `Arcade/Taito/F2System/metalblk.xml`,
`Console/Nintendo/NES/Hudson/starsoldier.xml`.

## 2. File format

- The file must be **UTF-8**. A byte order mark (BOM) is accepted but not needed.
- The root element must be `<chipestra>`. Any other root element is an error ("no `<chipestra><game>`
  element found").
- An XML declaration (`<?xml version="1.0" encoding="UTF-8"?>`) is allowed but optional. Comments
  (`<!-- ... -->`) are allowed anywhere.
- `<!DOCTYPE ...>` is **not allowed**; a file containing it is rejected.
- The file may not be larger than 4 MiB (4,194,304 bytes).
- Only the first `<game>` element inside `<chipestra>` is used. Put one game in each file.
- Unknown elements and unknown attributes are ignored without any message. A misspelled optional
  attribute (for example `loop="false"`) therefore has no effect and is not reported.
- Attribute names and values are case-sensitive.

## 3. The `<game>` element

| Attribute | Required | Meaning |
|---|---|---|
| `id` | yes | Identifier of the game. Must be unique across all files. At most 63 bytes. |
| `title` | yes | Name shown in the game list. At most 127 bytes of UTF-8. |
| `machine` | yes | The board (sound hardware) the game runs on. See the table below. |
| `variant` | yes | The variant of that board. See the table below. |
| `manufacturer` | no | Arcade: informational only (the manufacturer in the game list comes from the board). Console: the **publisher** of the game, shown as its own level in the game list (see below). |
| `archive` | no | Name of the ROM set, used to find the ROM files (see section 4). At most 63 bytes. |
| `level_gain_db` | no | The correction, in decibels, that brings the songs of this game to the common loudness (see below). A number between -30 and 30, for example `-7.5` or `+4.2`. Not written: 0. A value that is not a number, or outside that range, is an error in this file. |

**Game list levels.** The list is `ARCADE` or `CONSOLE`, then the maker of the hardware, then the system, then the game. For a console game there is one more level between the system and the game, the publisher, taken from `manufacturer`: for example `CONSOLE > Nintendo > NES > Hudson > Star Soldier`. A console game without `manufacturer` (or with an empty one) is listed under a publisher named `Unknown`; it is not an error. Games of one publisher are listed together, publishers in alphabetical order. Arcade games are listed as before and ignore `manufacturer`.

A required attribute that is missing or empty is an error. Values longer than the limits above are
silently cut off.

**Level matching (`level_gain_db`).** The games differ in loudness by more than 20 LU. The setting "Level matching"
(Settings, off at first) multiplies the sound of the game by `level_gain_db` and sends the mix through a light
limiter before the final clamp, so that every game is about as loud as the others. The gain is the target of
-26 LUFS (ITU-R BS.1770-4, integrated) minus the loudness of the songs of the game, where the loudness is the median
over its songs, each measured over its length (a looping song over its first loop) with the analog filter off. A boost is
cut short so that the loudest measured sample of the game stays at or below -1 dBFS. The limiter leaves everything up to
-1 dBFS as it is. With the setting off, nothing is applied, and the sound is exactly the sound without the setting. The
values are written into the files by a measuring tool, not by hand.

`machine` and `variant` must match one of the following pairs **exactly** (they are not checked when
the file is read; an unknown value makes the game fail to load when you select a track, with the
message `Failed to load game: NotFound`):

| `machine` | `variant` | Board |
|---|---|---|
| `SEGA_XBOARD` | `XBOARD_BASE` | Sega X-Board (for example After Burner II, GP Rider, Thunder Blade) |
| `SEGA_OUTRUN` | `OUTRUN_BASE` | Sega Out Run hardware |
| `SEGA_SPACEHARRIER` | `SPACEHARRIER_BASE` | Sega Space Harrier hardware (the arcade game) |
| `KONAMI_GRADIUS_BUBBLESYSTEM` | `GRADIUS_BASE` | Konami GX400 hardware (Gradius) |
| `KONAMI_BUBBLESYSTEM_GRADIUS` | `BUBBLESYSTEM_BIOS_BASE` | Konami Bubble System, BIOS only (no game cartridge) |
| `KONAMI_BUBBLESYSTEM_GRADIUS` | `BUBBLESYSTEM_GRADIUS_BASE` | Konami Bubble System with the Gradius cartridge (no shipped file uses it) |
| `KONAMI_GYRUSS` | `GYRUSS_BASE` | Konami Gyruss hardware |
| `TAITO_DARIUS` | `DARIUS_BASE` | Taito Darius hardware |
| `TAITO_NINJAWARRIORS` | `NINJAWARRIORS_BASE` | Taito The Ninja Warriors hardware |
| `TAITO_F2SYSTEM` | `METALBLACK_BASE` | Taito F2 System (Metal Black) |
| `DATAEAST_VAPORTRAIL` | `VAPORTRAIL_BASE` | Data East Caveman Ninja hardware (Vapor Trail) |
| `NAMCO_SYSTEM1` | `SYSTEM1_BASE` | Namco System 1 (Dragon Spirit) |
| `CAPCOM_68000` | `SF_BASE` | Capcom 68000 Based (Street Fighter) |
| `NINTENDO_NES` | `NES_BASE` | Nintendo Famicom / NES cartridge (Star Soldier); needs a `<driver>` element, see section 4a |
| `NINTENDO_FDS` | `FDS_BASE` | Famicom Disk System (Metroid); needs a `<driver>` element with disk files, see sections 4a and 4b |

A game whose `machine` is not in this list still appears in the game list, under the manufacturer
"Unknown", but cannot be loaded.

**Duplicate game IDs.** If two files use the same `id`, the file that comes first in path order is
used and the later file is reported as an error that names both files, for example
`game id "gprider" is already defined by Arcade/Sega/XBoard/gprider.xml (My/gprider.xml is ignored)` (section 7).
A file moved to another folder must not be left in its old place as well.

## 4. ROM files: `<resources>` and `<rom>`

Chipestra does not include any game data. You provide the ROM files yourself and tell Chipestra where
they are in **Settings, ROM Root**. The ROM file names and checksums used in the shipped files follow
the ROM lists of the corresponding MAME sets.

`<resources>` contains one `<rom>` element per ROM file the board needs:

```xml
<resources>
  <rom name="soundcpu" file="epr-11112.17" size="65536"  crc32="d777fc6d"/>
  <rom name="pcm1"     file="mpr-10931.11" size="131072" crc32="9209068f"/>
</resources>
```

| Attribute | Required | Meaning |
|---|---|---|
| `name` | yes | The role of the ROM on the board (for example `soundcpu`, `pcm1`). Use exactly the names the board expects (see below). |
| `file` | yes | File name to look for. Several names separated by `\|` are alternatives (`a.smd\|a.bin`); a file that has any of them matches. |
| `archive` | no | The ROM set this one file comes from, when it is not the game's own (`archive` of `<game>`). Used by a board that needs a file of another set, for example the sound chip's table of a VRC7 game. Same rules as `archive` of `<game>` (see below). |
| `size` | no | Expected size in bytes (decimal). |
| `crc32` | no | Expected CRC-32, as hexadecimal digits (for example `d777fc6d`). Several values separated by `\|` (`94e80fce\|2477d0bc`) are alternatives, for example the same disk image with and without a file header; a file that matches any of them is accepted. |
| `sha1` | no | Expected SHA-1, as hexadecimal digits. |
| `crc_search` | no | `true` or `false` (default `false`). If `true`, a `.zip` entry is searched for by its CRC-32 when no file has a name from `file` (see "Finding a ROM by its CRC-32" below). Used by the console games, whose files people name in many ways. |
| `search_crc32` | no | CRC-32 values (hexadecimal, separated by `\|`) that only this search uses. They do not restrict a file found by its name. |
| `search_size` | no | Entry sizes in bytes (decimal, separated by `\|`) that only this search uses, when no entry had one of the CRC-32 values. |

All listed ROMs are required. A `size`, `crc32`, `search_crc32` or `search_size` value that is not a
valid number, and a `crc_search` that is neither `true` nor `false`, makes the file unreadable (the
message names the attribute). A `sha1` that is not a valid hash will not match anything.

**How a ROM is found.** When you select a track, Chipestra looks under the ROM Root folder, including
all sub-folders, in loose files and in `.zip` files (stored or deflate-compressed entries):

1. If `archive` is given, only a `.zip` file with that name (without the extension) or files inside a
   folder with that name are considered. Names are compared without regard to upper/lower case. The
   `archive` of the `<rom>` is used if it has one, otherwise the `archive` of the `<game>`. When the
   archive does not exist, the message names it (for example `ds1001.zip`).
2. The file name must equal `file`, or one of its alternatives (without regard to case; for a `.zip`, the name of the entry
   without its folder).
3. If `size`, `crc32` or `sha1` is given, the candidate must match it.
4. If more than one candidate is left, Chipestra does not choose one: the ROM is reported as
   ambiguous. Use `archive`, `size` or `crc32` to tell the candidates apart, or remove the duplicate
   files.
5. A file larger than 64 MiB is not read.

**Finding a ROM by its CRC-32.** If `crc_search="true"` and step 2 finds no file with a name from
`file`, Chipestra looks at every `.zip` entry under the ROM Root, whatever the `.zip` and the entry
are called (the `archive` is not applied, since a person's `.zip` can have any name). Loose files are
not searched.

1. The entries whose CRC-32, as the `.zip` declares it, is `crc32`, one of its alternatives or one of
   `search_crc32` are the candidates. If `size` is given, the entry must also have that size.
2. If there is none and `search_size` is given, the entries with one of those sizes are the candidates.
   Nothing about their content is checked here; the board checks it (the Mega Drive checks the
   cartridge against `cart_crc32` after laying it out).
3. One candidate is used, after its content is hashed again (an entry found by CRC-32 must really have
   one of the CRC-32 values, and `sha1` if given). More than one is ambiguous, as in step 4: nothing is
   chosen, and the message lists them.

When a ROM was found this way, the window shows `ROM found by its CRC-32 under another name:` and the
file that was used (`<zip>!<entry>`), and the resolution result keeps the path of every ROM it used.
A file with a name from `file` is never replaced by this search: if it exists but has another content,
the result is `HashMismatch`.

If a ROM cannot be resolved, the game does not load and the message lists each problem, for example
`ROM resolution failed: pcm3: NotFound (no candidate matched an accepted filename for 'pcm3')`. The
possible results are:

- `NotFound`: no file with that name (or none with the given `size`).
- `HashMismatch`: files with that name exist, but none has the given `crc32` / `sha1`.
- `AmbiguousMatch`: more than one candidate is left (the message lists them).
- `Unsupported`: a matching file could not be read (unsupported ZIP compression, or too large).

If the ROM Root is not set at all, the message is `ROM root is not set. Open Settings to configure it
before selecting a track.`

The ROM files are looked up before the board is created, so a wrong `machine` or `variant` is only
reported (as `Failed to load game: NotFound`) once all ROMs have been found.

A `name` that the board does not expect is **not reported**. On the X-Board, for example, a ROM with
a wrong name is simply ignored and that ROM socket stays empty, so the game loads but part of the
sound is missing; some other boards refuse to load. Always use the names in the table below.

**ROM names by board** (the `name` values used by the shipped files):

| Board | `name` values |
|---|---|
| `SEGA_XBOARD` | `soundcpu`, `pcm1`, `pcm2`, `pcm3` |
| `SEGA_OUTRUN` | `soundcpu`, `pcm1` to `pcm6` |
| `SEGA_SPACEHARRIER` | `soundcpu0` (the Z80's program from 0x0000), `soundcpu1` (from 0x4000), `pcm1` (the sample ROM from 0x0000), `pcm2` (from 0x8000) |
| `KONAMI_GRADIUS_BUBBLESYSTEM` | `soundcpu`, `wave0`, `wave1`, `maincpu_hi`, `maincpu_lo`, `maindata_hi`, `maindata_lo` |
| `KONAMI_BUBBLESYSTEM_GRADIUS` (BIOS only) | `soundcpu`, `wave0`, `wave1` |
| `KONAMI_GYRUSS` | `soundcpu_lo`, `soundcpu_hi`, `audio2` |
| `TAITO_DARIUS` | `soundcpu`, `adpcm` |
| `TAITO_NINJAWARRIORS` | `soundcpu`, `adpcma1`, `adpcma2`, `adpcma3`, `adpcmb` |
| `TAITO_F2SYSTEM` | `soundcpu`, `adpcma`, `adpcmb` |
| `DATAEAST_VAPORTRAIL` | `soundcpu`, `oki1`, `oki2` |
| `NAMCO_SYSTEM1` | `soundcpu0`, `soundcpu1`, `mcu`, `voice0` to `voice4` |
| `NINTENDO_NES` | `cart` (the whole `.nes` file) |
| `NINTENDO_FDS` | `disk` (the whole `.fds` file, with or without the 16-byte header) |

## 4a. Sound routines: `<driver>` (NES and Famicom Disk System)

A game for `NINTENDO_NES` (or `NINTENDO_FDS`, section 4b) has no separate sound CPU: its music is made by routines of the game's own
program. Chipestra does not run the game; it runs only the routines named here, from a few bytes of its
own start-up code, and starts a song or an effect by writing the song number to the game's request
variable. The game's program is never changed. `<driver>` goes between `<resources>` and `<tracks>`.

```xml
<resources>
  <rom name="cart" file="Star Soldier (Japan).nes" size="65552" crc32="7abe32dd"/>
</resources>
<driver ram_clear="0x0000-0x07FF" init="0xB666 0xB809" frame="0xB690 0xB82A"
        bgm="0x95" sfx="0x8C" prg_crc32="e6c4ec06" chr_crc32="67651e57"/>
```

| Attribute | Required | Meaning |
|---|---|---|
| `ram_clear` | no | The part of the console's 2 KB of RAM (`first-last`, inside `0x0000-0x1FFF`) the game clears to zero when it starts. The rest of the RAM starts as `0xFF`. |
| `init` | no | Addresses of the routines the game calls once when it starts (after the RAM is cleared), in order. |
| `frame` | no | Addresses of the routines the game calls once for every video frame (60 times a second), in order. |
| `bgm` | no | RAM address of the variable the game reads to start a song. Needed for ordinary tracks. |
| `sfx` | no | RAM address of the variable the game reads to start a sound effect. Needed for `type="sfx"` tracks. |
| `prg_crc32` | no | CRC-32 (hexadecimal) of the program data in the `.nes` file. If given, a cartridge with other data is rejected. |
| `chr_crc32` | no | The same for the graphics data. |
| `ram_set` | no | Bytes written to the console's RAM after `ram_clear` and before `init`, as `address=value` pairs separated by spaces (for example `0x0028=0x7C 0x0680=0x01`). The address must be below `0x2000`. |
| `warmup_frames` | no | Number of frames the `frame` routines run at start-up, before the first request (1 to 600; default 1). |
| `requests` | no | RAM addresses (below `0x2000`, at most 7) a track may write its value to, for a driver with several request variables. A track names one with `request` (section 5). See "Request variables" below. |
| `request_call` | no | Address of a routine the game calls with the request number in the A register (a sound driver that takes its requests as a call, not through RAM variables). See "Request routine" below. |
| `request_register` | no | `A` (default), `X` or `Y`: the register `request_call` (and `sfx_call`) takes the request number in. Needs `request_call`. |
| `sfx_call` | no | Address of a second routine, called the same way as `request_call`, that a `type="sfx"` track requests its sound effect from; without it effects use `request_call` too. Needs `request_call`. |
| `frame_irq` | no | `off`: the start-up code writes `0x40` to `$4017`, as the game's own reset code does, so that the APU's frame interrupt (enabled at power-on) never reaches the CPU. For a game whose sound routines do not write it themselves. |
| `mmc3_prg_mode` | no | `0` or `1` (default `1`): the PRG mode an MMC3 cartridge is switched in. In mode 1 the `R6` bank is mapped at `$C000` (and a fixed bank at `$8000`), in mode 0 at `$8000` (and a fixed bank at `$C000`). |
| `prg_banks_call`, `prg_banks_idle` | no | For a cartridge with banked program ROM: the banks the game has mapped while its sound routines run (`prg_banks_call`) and the rest of the time (`prg_banks_idle`), each as two numbers (three on a VRC7 or a Namco 163). Both are required together, with the same number of values. The two numbers mean `R6 R7` on an MMC3 (mapper 4), the values of the `$8000` and `$C000` bank registers on a VRC6 (mapper 24 or 26) and the banks of the commands 9 and A on an FME-7 (mapper 69); the three numbers are the banks at `$8000`, `$A000` and `$C000` on a VRC7 (mapper 85) and the values of the bank registers on a Namco 163 (mapper 19). See "MMC3 cartridges", "VRC6 cartridges", "VRC7 cartridges", "Namco 163 cartridges" and "FME-7 / Sunsoft 5B cartridges" below. |
| `vrc7_register_line` | VRC7 only | `A3` or `A4`: the address line that tells the registers of a VRC7 apart (the board's wiring; it is not in the iNES header). Required for a VRC7 cartridge and refused for any other. |
| `n163_channels`, `n163_volume` | Namco 163 only | The number of sound channels shown in the meters (1-8) and the volume number of the board (0-5). Both are required for a Namco 163 cartridge and refused for any other. See "Namco 163 cartridges" below. |
| `frame_counter` | no | RAM address (below `0x2000`) of a byte the generated frame code adds 1 to at the end of every frame, after the `frame` routines and the request. For a driver that reads a counter the game itself keeps in its own frame code. The byte is cleared by `ram_clear` like any other. |

Addresses are hexadecimal with a `0x` prefix or decimal, separated by spaces or commas; there can be at most
60 routines in a list. The `cart` resource is the whole `.nes` file (an iNES header, mapper 0, 3, 4, 19, 24, 26, 69 or 85; mapper 0
and 3 have 16 or 32 KB of program data, mapper 4 has 16 KB times a power of two, up to 512 KB, mapper 24 and 26 have 32, 64, 128 or 256 KB, mapper 85, mapper 69 and mapper 19 have 32, 64, 128, 256 or 512 KB); the resource name must be `cart`. The routines must not need the picture chip or the
controllers to finish; Chipestra answers reads of them with fixed values (no button pressed, and the vertical-blank flag set at the start of every frame).
**The `command` of a song track is the song number written to the `bgm` variable; the `command` of an
`sfx` track is the number written to the `sfx` variable.** Choosing another track starts the game's sound
from a freshly initialized state, so nothing of the previous track remains.

**Request variables.** A driver that reads several variables (one for songs, one for jingles, others for sound
effects of different groups) lists them in `requests`, and each track names the one it writes to with
`request="0x04F5"` (section 5; the same attribute as in section 4b). The `command` of such a track is the value
written to that address, for example one bit of a group of effects. A track without `request` writes to `bgm`.
A game with no `bgm` variable needs a `request` on every track other than the Music Stop (a `control` track, see "Control tracks" below).

**MMC3 cartridges.** The program ROM of an MMC3 game is 8 KB banks, and the game maps different banks at
different times. Chipestra models the bank select and bank data registers (`$8000-$9FFF`, even and odd
addresses; R6 and R7, the PRG mode bit) and the 8 KB of WRAM at `$6000-$7FFF`, which is always usable; the CHR
banks, mirroring, WRAM protect and the scanline IRQ are not modelled. The generated code does what the game's own
sound update does: it maps the `prg_banks_call` banks, calls the routines (with the X register set to 0), and maps
the `prg_banks_idle` banks again. The routines see the first pair; the DMC reads its samples through the second pair
in between, and through the first pair while the routines run. The APU is brought up to date before every write
to the mapper, so each DMC byte is read through the banks that were mapped at that cycle.

```xml
<driver ram_clear="0x0000-0x07FF" frame="0xA000" prg_banks_call="0x1D 0x1C" prg_banks_idle="0x0A 0x1A"
        requests="0x04F1 0x04F2 0x04F3 0x04F4 0x04F5 0x04F6" prg_crc32="bbac200c" chr_crc32="a0ae2b4b"/>
```

**Request routine.** Some drivers are started by a call, not by a RAM variable: the game loads the sound number into the A register and calls
a routine. `request_call="0xE249"` names that routine. The generated frame code calls the `frame` routines and then, in the
same frame, loads the track's `command` into A and calls the routine once, as the game's own code does. A track's
`command` is that number, for songs and for `type="sfx"` tracks alike, `0` included (a track with `command="0x00"` that is not a `control` track requests the number 0); `request` and `set` are not used. The routines are called with the X register set to 0 when the cartridge is an MMC3, a VRC6, a Namco 163 or an FME-7 (and the Y register too on a Namco 163 and an FME-7).

A driver that takes the number in another register says so with `request_register="X"` (or `"Y"`): the generated code then loads that register
from the request (and does not set it to 0 first) before the call. A driver with a separate routine for sound effects names it with
`sfx_call`: a `type="sfx"` track calls that routine, a song track calls `request_call`, both with the number in the register chosen. Without these
two attributes a request is made in A, with `request_call`, as before.

```xml
<driver ram_clear="0x0000-0x07FF" init="0x8000" frame="0x8006" request_call="0x8003" request_register="X" sfx_call="0x8009"
        frame_irq="off" mmc3_prg_mode="0" prg_banks_call="0x02 0x03" prg_banks_idle="0x02 0x03"/>
```

**Control tracks.** A track of `type="control"` (the Music Stop) makes no request, with a `request_call`, a `bgm` variable or a `request` alike: choosing it only starts the Machine again from the freshly initialized state, which silences everything. Every other track makes its request whatever its number.

**VRC6 cartridges.** Konami's VRC6 (mapper 24, or mapper 26 with the two low address lines exchanged) maps a 16 KB bank at
`$8000` (the register at `$8000-$8FFF`, 4 bits) and an 8 KB bank at `$C000` (the register at `$C000-$CFFF`, 5 bits); the
last 8 KB bank is fixed at `$E000`. Chipestra models these registers and the cartridge's three extra sound channels
(two pulse waves and a sawtooth, `$9000-$9003`, `$A000-$A002`, `$B000-$B002`; they are mixed with the console's own sound at the
same level as the original) and nothing else: the CHR banks, the mirroring and PRG RAM register (`$B003`) and the scanline IRQ
are not modelled. `prg_banks_call` and `prg_banks_idle` are the values written to the `$8000` and `$C000` registers:
`prg_banks_call="0x0C 0x1E"` maps the 16 KB bank 12 at `$8000` and the 8 KB bank 30 at `$C000`. A VRC6 game shows 8 channels in
the meters: the console's 5 and the cartridge's 3.

```xml
<driver ram_clear="0x0000-0x07FF" init="0xE151 0xE211" frame="0xE238" request_call="0xE249"
        prg_banks_call="0x0C 0x1E" prg_banks_idle="0x0C 0x1E" prg_crc32="ba6bdd6a" chr_crc32="bf15255c"/>
```

**VRC7 cartridges.** Konami's VRC7 (mapper 85) maps three 8 KB banks, at `$8000`, `$A000` and `$C000` (6 bits each), and fixes the
last 8 KB bank at `$E000`. The registers are told apart by one address line, `A4` on most boards and `A3` on others; the iNES header does
not say which, so the XML does: `vrc7_register_line="A4"` means the registers are at `$8000`, `$8010`, `$9000` and the sound address and data
registers at `$9010` and `$9030`; with `A3` they are at `$8000`, `$8008`, `$9000`, `$9008` and `$9028`. Chipestra models these registers, 8 KB
of WRAM at `$6000-$7FFF` (always usable, cleared at every reset; nothing is saved), and the cartridge's six FM channels (mixed with the
console's own sound at the same level as the original). The mirroring and WRAM register (`$E000`), the CHR banks and the scanline IRQ are not
modelled. `prg_banks_call` and `prg_banks_idle` are three bank numbers: `prg_banks_call="0 1 2"` maps the banks 0, 1 and 2 at `$8000`, `$A000`
and `$C000` while the routines run. A VRC7 game shows 11 channels in the meters: the console's 5 and the cartridge's 6.

The FM chip has 15 built-in instruments in a 144-byte table that is a separate ROM, not part of the cartridge. It is a second resource with
the logical name `instruments`, the file `ds1001_instruments.bin` and the archive `ds1001` (that is, `ds1001.zip` in the ROM Root); a VRC7 game
does not load without it. Unlike the cartridge it does not belong to the game's archive, so its `<rom>` has an `archive` of its own.
A write to the cartridge on the other register line than `vrc7_register_line` is counted, and the tests fail if a driver makes one, so a wrong
`vrc7_register_line` is found by the tests, not by listening.

A driver that keeps a counter in its frame code and reads it in a sound request (the byte is not updated by the sound routines themselves)
needs `frame_counter`: the generated code adds 1 to that byte once for every frame, as the game's own frame code does.

```xml
<resources>
  <rom name="cart" file="Lagrange Point (Japan).nes" size="524304" crc32="ead4dedc"/>
  <rom name="instruments" file="ds1001_instruments.bin" archive="ds1001" size="144" crc32="9d699efc"/>
</resources>
<driver ram_clear="0x0000-0x07FF" init="0x8066" frame="0x8304" request_call="0x80CB"
        prg_banks_call="0 1 2" prg_banks_idle="0 1 2" vrc7_register_line="A4" frame_counter="0x0022"
        prg_crc32="743387ff"/>
```

**Namco 163 cartridges.** Namco's 163 (mapper 19) maps three 8 KB banks, at `$8000`, `$A000` and `$C000` (6 bits each, written to `$E000`,
`$E800` and `$F000`), and fixes the last 8 KB bank at `$E000`. Chipestra models these registers, 8 KB of WRAM at `$6000-$7FFF` (always
usable, cleared at every reset), the chip's sound registers and its wavetable channels, mixed with the console's own sound at the same ratio as the
original: the sound address register (`$F800`, bit 7 = increase the address after every access, bits 6-0 = the chip's internal RAM address) and the sound
data port (`$4800-$4FFF`, which can also be read). Bit 6 of the value written to `$E000` stops the chip's sound. The CHR and nametable registers, the
scanline IRQ (`$5000/$5800`) and the WRAM protect bits are not modelled. `prg_banks_call` and `prg_banks_idle` are three register values:
`prg_banks_call="0x3C 0x3D 0x3E"` writes `0x3C`, `0x3D` and `0x3E` to `$E000`, `$E800` and `$F000` while the routines run. A value larger than the
ROM wraps around its size, as the unconnected address lines of the board do (a 128 KB game has 16 banks, so `0x3C` is bank 12). The routines are called with
both the X and the Y registers set to 0.

The chip makes sound with 1 to 8 channels that share its time, and the game chooses how many it uses; the iNES header does not say, so the XML does.
Two settings are required for a Namco 163 cartridge and refused for any other:

| Attribute | Meaning |
|---|---|
| `n163_channels` | `1` to `8`: the number of channels the meters show. They are the last ones (`4` shows the channels 5 to 8, named `Wave 5` to `Wave 8`). Use the number of channels the game sets up; the others are not shown. |
| `n163_volume` | `0` to `5`: how loud the chip is against the console's own sound, as the number of MAME's submapper for the board (the console's own sound is mixed at 0.90 and the chip at 0.5 times a gain that depends on the number: `0` and `1`: 1.0; `2`: 0, the chip makes no sound; `3`: 1.125; `4`: 1.17; `5`: 1.19). It is a property of the board, not of the file, and is not read from the iNES header. |

A Namco 163 game shows 5 + `n163_channels` channels in the meters.

```xml
<resources>
  <rom name="cart" file="Rolling Thunder (Japan).nes" size="393232" crc32="4837b489"/>
</resources>
<driver ram_clear="0x0000-0x07FF" ram_set="0x00B6=0xFF" init="0xB307" frame="0x8000" bgm="0x00B6" sfx="0x00B6"
        prg_banks_call="0x3C 0x3D 0x3E" prg_banks_idle="0x3C 0x3D 0x3E" n163_channels="4" n163_volume="4"
        prg_crc32="3deac303"/>
```

**FME-7 / Sunsoft 5B cartridges.** Sunsoft's FME-7 (mapper 69) maps three 8 KB banks, at `$8000`, `$A000` and `$C000`, and fixes the last 8 KB bank
at `$E000`. A write to `$8000-$9FFF` selects a command (its low four bits) and a write to `$A000-$BFFF` gives that command its data; the commands 9, A and B
set the three banks. The Sunsoft 5B is the same board with a sound chip: a write to `$C000-$DFFF` selects one of the chip's registers (the low four
bits) and a write to `$E000-$FFFF` writes the selected register. Chipestra models these registers, 8 KB of WRAM at `$6000-$7FFF` (always usable,
cleared at every reset) and the chip's three tone channels, mixed with the console's own sound at the same ratio as the original (the console at 0.90, the
chip at 0.50); the other commands (the CHR banks, the RAM/ROM switch at `$6000`, the mirroring and the scanline IRQ) are not modelled. A 5B game
shows 8 channels in the meters: the console's 5 and the chip's 3 (`Tone 1` to `Tone 3`).

`prg_banks_call` and `prg_banks_idle` are two numbers, the banks of the commands 9 and A: `prg_banks_call="0x07 0x00"` writes `0x07` as the data of
command 9 and `0x00` as the data of command A before every call. **Command B, the bank at `$C000` where the DMC reads its samples, is never written
by Chipestra**: the sound driver chooses it itself, and it starts as bank 0, the value the real game has in it when the sound update is entered. The routines are
called with both the X and the Y registers set to 0. The chip makes one sample for every 16 CPU cycles, stepped to the same sample count as the
original's stream (111860 samples a second); it is brought up to date before every write to the cartridge.

```xml
<driver ram_clear="0x0000-0x07FF" init="0x8000" frame="0x8009" request_call="0x8006"
        prg_banks_call="0x07 0x00" prg_banks_idle="0x07 0x00" prg_crc32="aad7bdc1" chr_crc32="9868acbe"/>
```

## 4b. Disk files: the Famicom Disk System (`NINTENDO_FDS`)

A Disk System game keeps its sound driver and its data in files on the disk. Chipestra does not run the
disk's BIOS or the game: it copies the files the sound driver needs into the RAM adapter's memory, at the
addresses the disk gives for each file, and then calls the driver's entry routine (`frame`, section 4a)
once for every video frame. The BIOS's start-up settings of the sound registers are applied by Chipestra.
The `disk` resource is the whole `.fds` file, with or without the 16-byte header; a plain image is a whole
number of 65,500-byte sides. The game's `<rom>` lists the CRC-32 of the image with and without the header in
`search_crc32` (`94e80fce|2477d0bc`) and has `crc_search="true"`, so the disk is also found when its `.zip` and
file have other names. The values are not in `crc32`: a disk whose save data differs is still found by its name.

The files are named inside `<driver>`, and checked by name and CRC-32 (not by the CRC of the whole image, so a disk
whose save data differs is still accepted):

```xml
<driver ram_clear="0x0000-0x07FF" ram_set="0x0680=0x01" frame="0xDFF3" warmup_frames="20"
        base="MET.HEX" requests="0x0680 0x0681 0x0682 0x0684 0x0685">
  <file name="MET.HEX" crc32="474edcec"/>
  <file name="MMROCK"  crc32="7287c42a"/>
  <file name="STG1PGM" crc32="fb9bf89b"/>
  <set id="rock_stg1" files="MMROCK STG1PGM"/>
  <set id="variant" ram_set="0x0686=0x01"/>
</driver>
```

| Element / attribute | Meaning |
|---|---|
| `<file name="..." crc32="..."/>` | A file of the disk (its name as stored on the disk, at most 8 characters). `crc32` is optional; if given, it is the CRC-32 (hexadecimal) of the file's data. Each file must be program data (not picture data), must be on the disk, and must lie inside the adapter RAM (`0x6000` to `0xDFFF`). |
| `base` | Names of the files that are always loaded, in order. |
| `<set id="..." files="..." ram_set="..."/>` | A combination of files loaded on top of the base files, in the order listed (a later file overwrites an earlier one where they overlap), and optionally bytes written to RAM for the tracks that use it (`ram_set`, the same `address=value` pairs as the `<driver>` attribute, applied after it). `files` may be empty, so a set can be only a few RAM values (a sound the driver plays differently depending on a variable). At most 15 sets; each `id` must be unique. |
| `requests` | The RAM addresses (below `0x2000`, at most 7) a track may write its value to. The sound driver reads its requests from these. |

A track chooses a set and a request address with two attributes (section 5): `set` (the `id` of a `<set>`;
omit it to use the base files alone; the files and the RAM values come with the set, because the track's
settings travel to the Machine as one byte) and `request` (one of the addresses of `requests`). **The `command` of such
a track is the value written to that address**, for example a single bit. Choosing a track starts again from a
freshly initialized state with the files of its set, so nothing of the previous track remains; a track with
no `request` only loads its files, which makes it a Music Stop when it is a `control` track.

A sound driver of this kind may start a request only in the right combination of files; a request in the
wrong combination can make the driver run data as code and stop, so list only the combinations that work.

## 4c. Sound programs: `<driver>` (Mega Drive)

In a Mega Drive game the music is made by a Z80 program stored in the cartridge. Chipestra does not run the
game's 68000: it does what the game's 68000 does for the sound program (copies the Z80 program to the Z80's RAM,
releases the Z80 from reset and writes a request number to the program's request byte) and runs the Z80 with the
YM2612 and the PSG. A game for `SEGA_MEGADRIVE` needs the cartridge image in `<resources>` (a plain image, or a
Super Magic Drive file with its 512-byte header; the resource must be named `rom`) and a `<driver>` between
`<resources>` and `<tracks>`. The layout of the file is recognised from its content (a header with `AA BB` at offsets 8
and 9 and interleaved 16 KB blocks is a Super Magic Drive copy; anything else, such as `.bin` or `.md`, is a plain
image), so the `<rom>` lists the names without a size or CRC-32 and the check is `cart_crc32` of `<driver>`, made on
the plain image. When no file has one of the names, the search by CRC-32 (section 4) finds a plain image by its file
CRC-32 (`search_crc32`, the CRC-32 of the plain image) and a Super Magic Drive file by its size (`search_size`, the
plain size plus 512 bytes: the contents of the header differ between tools, so the CRC-32 of such a file is not
listed); the layout is then recognised and `cart_crc32` decides whether it is the right cartridge:

```xml
<resources>
  <rom name="rom" file="SpaceHarrier2.smd|SpaceHarrier2.bin|SpaceHarrier2.md"
       crc_search="true" search_crc32="edc0fb28" search_size="524800"/>
</resources>
<driver music="0x16A6C:5366" request="0x1804" release_cycle="3365294" warmup_frames="104" region="japan" cart_crc32="edc0fb28">
  <set id="voice1" image="0x15904:4456"/>
  <set id="voice2" image="0x14724:4576"/>
</driver>
```

| Attribute | Required | Meaning |
|---|---|---|
| `music` | yes | `offset:size`: where the sound program is in the cartridge (a byte offset in the deinterleaved image) and how long it is (at most `0x2000`). It is copied to Z80 address 0. |
| `music` (compressed) | - | `offset:lzss` instead of `offset:size`: the program is stored compressed (an LZ77 stream with a 4 KB window: a big-endian 16-bit count, then groups of eight items led by a flag byte whose set bits mean a literal byte and whose clear bits a 16-bit pair of a 12-bit window position and a length of 3-18). Its length comes from the stream. |
| `music_data` | no | `offset:size@address`, several separated by spaces: bytes of the cartridge that the game's 68000 copies to the Z80's RAM besides the program (constants the program reads). |
| `song_table` | no | The offset of a table of songs in the cartridge for a game whose 68000 loads the data of each song into the Z80's RAM before it writes the request: big-endian 16-bit offsets from the start of the table, each to a compressed block as above; the first offset is twice the number of songs. A request from `song_first` on loads the block of its song; any other request loads the first block. |
| `song_first` | no | The request number of the first song of `song_table`. Default `0x81`. |
| `song_address` | no | The Z80 RAM address the songs are copied to. Default `0x1000`. |
| `queue` | no | `base:read:write:mask`: the program takes its requests from a ring of two-byte entries (a value, then a command code) in the Z80's RAM instead of from one request byte. `base` is the address of the ring, `read` and `write` the addresses of the bytes that hold the read position (moved by the program) and the write position (moved by whoever writes a request), `mask` wraps both after each entry of two. A request writes its value and `queue_code` at the write position and moves it on. |
| `queue_code` | no | The command code written with a request. Default `0`. |
| `queue_init` | no | Entries already in the ring when the Z80 starts, as `value:code` in hexadecimal separated by spaces (the game's 68000 writes them at once). |
| `stop_request` | no | A request number that means "silence everything": the Machine starts again and writes no request. For a program that has no request of its own for it, and none that is safe to send. |
| `request` | no | The address in the Z80's RAM (`0`-`0x1FFF`) of the request byte. Default `0x1804`. |
| `region` | no | The console the game is played on: `japan` (Mega Drive, NTSC; the default), `usa` (Genesis, NTSC) or `europe` (Mega Drive, PAL). It sets the master clock (53,693,175 Hz NTSC, 53,203,424 Hz PAL) and with it the clocks of the Z80 and the PSG (the master clock divided by 15: 3,579,545 or 3,546,894 Hz) and of the YM2612 (divided by 7: 7,670,453 or 7,600,489 Hz), and the length of a frame (262 or 313 scanlines of 228 Z80 cycles: 59,736 or 71,364 cycles, 60 or 50 frames a second), so the Z80's vertical-blank interrupt comes 60 or 50 times a second. The game list shows the system as `Mega Drive (Japan)`, `Genesis (North America)` or `Mega Drive (Europe)`. The region bits of the console's version register (`$A10001`: bit 7 set outside Japan, bit 6 set in a PAL console) are kept for a 68000 that may be run one day; the sound program does not read them. Any other value is an error. The times of `release_cycle` and `warmup_frames` are those of the region's console. The region is always given in the XML: the region field of the cartridge header is not used (many cartridges leave it blank or allow every region). A game that can be played on more than one console lists them separated by `|` (`region="usa|europe"`): see "Games for more than one region" below. |
| `region` (list) | - | `a|b`: see "Games for more than one region" below. |
| `frame_counter` | no | A Z80 RAM address (up to `0x1FFF`) of a byte that the game's 68000 adds one to once a frame (in its vertical-blank handler) and that the driver counts frames with. The Machine adds one to it at the Z80's vertical-blank interrupt. After Burner Complete needs it (`0x16FF`). |
| `frame_counter_extra` | no | With `frame_counter`: a fraction of a frame, above 0 and below 1. The game's 68000 handler also runs a second time that long after the vertical blank (the byte is added to, and the driver steps, twice a frame). After Burner Complete uses `0.575`. |
| `release_cycle` | yes | When the Z80 starts running after the game's 68000 has loaded the program, in Z80 cycles of the region's clock (3,579,545 per second in the NTSC consoles) since power-on. Only its position in the video frame (59,736 cycles NTSC, 71,364 PAL) matters: it decides where in a frame the Z80's vertical-blank interrupts fall. |
| `cart_crc32` | no | CRC-32 (hexadecimal) of the cartridge in plain 68000 order, whichever file layout was found. A file with another CRC-32 is refused, and the message gives both numbers. |
| `warmup_frames` | yes | How long the sound program runs before the game first writes a request, in frames: the request is written at the start of the frame that is this many frames after the frame the Z80 was released in (0-100000). |
| `<set id image>` | no | Another Z80 program of the cartridge that the game loads in place of the sound program (for example one that plays a spoken phrase). `image` is `offset:size` as for `music`. |

**Games for more than one region.** When the region of a game is not known, or the game was sold on both kinds of console, list the regions in `region` separated by `|`, for example `region="usa|europe"`. `warmup_frames` and `release_cycle` may then give one value for each region in the same order (`warmup_frames="784|782"`); a single value serves every region. The game list shows one game for each region, with the same tracks (the XML is written once): the id is `<id>@<region>` (`timetrax_proto@usa`), the title has `(60Hz)` added for a game of an NTSC region (`japan`, `usa`) and `(50Hz)` for `europe` (`Time Trax (prototype) (60Hz)`, `Time Trax (prototype) (50Hz)`), and the system is the region's (`Genesis (North America)`, `Mega Drive (Europe)`). Each of them is a Machine of its own with its own warm-up and saved state. A list whose number of values does not match the number of regions is an error of the whole file.

**Warm-up, saved state.** After the Z80 is released the sound program starts itself (it sets up both chips and
waits for a request). Chipestra runs it for `warmup_frames` once, when the game is loaded, and keeps the whole
state of that moment: the Z80's registers and RAM, the bank register, the state of both chips and the position of
the interrupt in the frame. Every track then starts from a copy of that state with its request written, which is
the same sound as running the warm-up again (the tests compare the two) but takes a few microseconds instead of
several milliseconds. A track with a `set` does not use it: its program is loaded and started at once.

A track names its program and request with `command` and `set` (section 5): `command` is the request number
(written to the request byte; a Music Stop that sends no request is a `control` track whose `command` is a number
the program ignores), and `set` is the `id` of a `<set>`. A track with a `set` takes no request; its `command` is
not used (write `0x00`). Choosing a track starts everything again from the saved state, so nothing of the previous
track remains. The sound program has no request that silences everything, which is why a switch starts again.
When a track with a `set` ends, the Z80 idles and the output is silent: nothing follows it.

**A program that starts afresh at every request.** In some games the 68000 loads the program, writes the request and
only then releases the Z80 (a program that clears its variables when it starts but keeps a request that is already
there). For such a game `warmup_frames` is `0` and `release_cycle` is the cycle of the last release of the Z80 before
the request is played; a switch starts again as above.

Find `release_cycle` and `warmup_frames` by recording the original: the cycle at which the 68000 releases the
Z80 from reset (the write to the Z80 reset register) and the frame in which it writes the first request. A wrong
`release_cycle` moves the sound by up to a frame; a wrong `warmup_frames` changes where the song's own timers stand
when the request arrives.

## 4d. Sound drivers on the 68000: `<driver>` (Mega Drive, variant `MEGADRIVE_68K`)

In some Mega Drive games the music is not made by a Z80 program: the game's sound driver is 68000 code that the game
calls once every frame from its vertical-blank interrupt, and it writes the YM2612 and the PSG itself (the Z80 only plays
sampled sounds such as drums). Such a game uses `variant="MEGADRIVE_68K"` (the machine is still `SEGA_MEGADRIVE`) and
the same `<resources>` as in section 4c. Chipestra runs the 68000, the Z80, the YM2612 and the PSG, and the bus between them
(the Z80's bus request and reset registers, its bank register and its window onto the 68000's bus); the 68000 only runs the
game's sound code: a few bytes of generated code (placed in an unused part of the bus, in the way the game's reset and
vertical-blank vectors are replaced) call the game's initialization routines after the reset and the game's sound routine at
every vertical-blank interrupt. The game's own main loop, its graphics and its controllers do not run; a request for a song or
an effect is written into the game's RAM by Chipestra, as the game's main loop would.

| Attribute | Meaning |
|---|---|
| `m68k_init` | The addresses of the game's subroutines that run once after the reset, in this order, separated by spaces (each ends with `RTS`): the game's routines that load the Z80's program and set up the sound driver. |
| `m68k_frame` | The address of the subroutine that runs the sound driver, called at every vertical-blank interrupt (it ends with `RTS`). A driver that has several routines to run every frame (one for the FM channels, one for the PSG) lists their addresses separated by spaces; they are called in this order. Not needed with `vblank_handler="game"`. |
| `vblank_handler` | `game`: the game's own vertical-blank handler (the level 6 vector of the cartridge) runs as it is, instead of a generated one that calls the `m68k_frame` routines. For a game whose sound code is part of its interrupt handlers. The handler does its other work too, with no video chip and a RAM that holds only what the sound code and `m68k_ram_words` put there; the controller ports read as ports with no button pressed. |
| `hblank_lines` | `1`-`256`: the horizontal-blank interrupt (level 4) is raised every this many scanlines, which is the value of the video chip's register 10 plus one, and runs the game's own handler (the level 4 vector of the cartridge). The first one comes after that many lines of the frame, and the last one before line 224 (with 53, on the lines 52, 105, 158 and 211 of every frame). Without it the interrupt is never raised. |
| `m68k_a6` | The address (`0xE00000`-`0xFFFFFF`) that register A6 holds from the start. For a game whose handlers and routines take it for granted that A6 is the base of the variables of the game. |
| `m68k_ram_words` | Words that Chipestra writes into the game's RAM before it calls the initialization routines, as `address=value` pairs separated by spaces (an even address in `0xE00000`-`0xFFFFFF`, a value up to `0xFFFF`): settings that the game's own start-up code leaves for the sound driver. |
| `m68k_ram_words_after_init` | The same, but the words are written after the initialization routines have run: a setting that the game's own start-up code makes after it has called the sound driver's initialization (which clears it). |
| `request` | The 68000 address (`0xFF0000`-`0xFFFFFF`) of the byte of the game's RAM in which the game puts the number of a song or an effect for the driver to take at its next frame. A track's `command` is written there. |
| `requests` | For a driver that the game does not hand its requests in a byte of RAM but by calling a subroutine with the number in a register: the addresses of these subroutines (1 to 7, separated by spaces; each ends with `RTS`). It replaces `request`. A track names the subroutine that takes its number with `request="0x..."` (the same address as in this list); the number (`command`) is given to it in both `D0` and `D1` (or, with `request_arg="pointer"`, in a word on the stack that `A0` points at), and the subroutine is called as soon as possible, as the game's main program would. An entry may also be the address of a byte of the game's RAM (`0xE00000`-`0xFFFFFF`) instead of a subroutine: the number is then written into that byte, for a request that the game makes through a variable of its own. |
| `m68k_ram_load` | For a game whose sound driver the game copies from the cartridge into its RAM before it runs: blocks to copy, as `cartridge_address:ram_address:size` separated by space (the RAM address in `0xFF0000`-`0xFFFFFF`, the block inside it). The copy is made when the Machine starts, before `m68k_ram_words` and the initialization routines. `m68k_init` and `m68k_frame` may then name addresses in the RAM (`0xE00000`-`0xFFFFFF`). |
| `request_d0` | `0`-`127`: the subroutines of `requests` get this number in `D0` (a function number of the driver) and the request number in `D1`, instead of the request number in both. With it, an entry of `requests` in the RAM is a subroutine there, not a byte to write to. |
| `request_arg` | `pointer`: the subroutines of `requests` get the number in a word that register `A0` points at (on the stack) and not in `D0` and `D1`. |
| `z80_bus` | `instruction_end` (the default): a change of the Z80's bus request takes effect at the end of the 68000 instruction that makes it. The Z80 runs on to that time before it stops, and takes up again from that time when the bus is given back; a driver that asks for the bus for every write it makes to the sound chip has its Z80 play the sampled sounds at the pace of the original only this way. `instruction_start`: the change takes effect at the start of that instruction. |
| `z80_reset` | `released`: the Z80 is already running (not held in reset) when the initialization begins, as the game's own start-up code leaves it; the initialization of such a game asks for the Z80's bus and waits for it, which a Z80 held in reset never grants. Without it the reset is held until the game releases it. |
| `cart_window` | `32x`: the cartridge is seen through the Super 32X's window as well: 0x880000-0x8FFFFF is the start of the cartridge and 0x900000-0x9FFFFF its second megabyte (the bank the 32X game leaves selected), as the 68000 reads it with the 32X adapter on. For a Super 32X game whose sound driver is on the Mega Drive side and keeps absolute addresses of its data in that window. The 32X's own processors and its PWM sound are not run. |
| `cart_window_bank` | `0` to `3` (with `cart_window`): which megabyte of the cartridge the second window (0x900000-0x9FFFFF) shows. Default `1`. A game that leaves another bank selected names it, so the absolute addresses the driver keeps there point at the data. |
| `cart_adapter` | `idle` (with `cart_window`): the 32X adapter registers (0xA15100-0xA1513F) read as zero, as if the master SH-2 had already answered every command the game's 68000 gave it. For a game whose sound driver calls routines that hand a command to the master processor and wait until it is done. |
| `warmup_frames` | How many frames the sound routine runs before the first request. The state after them is kept and restored at every switch. |
| `region`, `cart_crc32` | As in section 4c (a list of regions in `region` makes one game for each). |

```xml
<driver m68k_init="0x134C" m68k_frame="0x71B4C" request="0xFFF00B" warmup_frames="4" region="japan" cart_crc32="afe05eee"/>
```

A game that starts its sounds by calling subroutines, with two frame routines:

```xml
<driver m68k_init="0x61E4 0x6C000 0x6CBC2" m68k_frame="0x6C0AA 0x6CC16" requests="0x6C064 0x6C08E 0x6CBDA" warmup_frames="4" region="japan" cart_crc32="1ab9a5de"/>
...
<track id="BGM_16" title="BGM 16" command="0x16" request="0x6C064"/>
<track id="SFX_35" title="[SFX] 35" command="0x35" type="sfx" request="0x6C08E" loops="false"/>
```

A game whose sound setup is part of a larger routine (one that also loads the Z80's program), with a song started by a call and an
effect by a variable:

```xml
<driver m68k_init="0x1DBD8" m68k_frame="0x39E04 0x39E0C" requests="0x39E10 0xFFF012" warmup_frames="4" region="japan" cart_crc32="f9872055"/>
...
<track id="BGM_01" title="BGM 01" command="0x01" request="0x39E10"/>
<track id="SFX_06" title="[SFX] 06" command="0x06" type="sfx" request="0xFFF012" loops="false"/>
```

A game whose own start-up code releases the Z80 reset, with the request in one byte of the RAM (a Z80 program that waits a moment
after its start before it takes commands needs a longer `warmup_frames`):

```xml
<driver m68k_init="0xD0004" m68k_frame="0xD0000" request="0xFF500A" z80_reset="released" warmup_frames="24" region="japan" cart_crc32="f0bfad42"/>
```

A game whose sound driver is driven by both interrupts of its own (the horizontal one advances the music, the vertical one does the rest),
with the routines taking their number through a pointer and the game's variables addressed through A6:

```xml
<driver m68k_init="0x9592 0x9610" vblank_handler="game" hblank_lines="53" m68k_a6="0xFF0000" m68k_ram_words="0xFF0470=5" requests="0x9622 0x963C" request_arg="pointer" warmup_frames="4" region="japan" cart_crc32="2b75b52f"/>
...
<track id="BGM_12" title="BGM 12" command="0x12" request="0x9622"/>
<track id="SFX_1F" title="[SFX] 1F" command="0x1F" type="sfx" request="0x963C"/>
```

Time inside the Machine: the 68000 and the Z80 run side by side, the one that is behind running an instruction at a time. A change
of the Z80's bus request takes effect at the end of the 68000 instruction that makes it, or, with `z80_bus="instruction_start"`, at
the start of it.

A routine must work with only the CPU, the RAM, the cartridge, the Z80's bus, the YM2612 and the PSG: the Machine answers the
status register of the video chip (the vertical-blank flag and the scanline counter) and the controller ports (no button
pressed) but shows nothing else of the video chip. A routine that reads the video chip's data or waits for something the
game's main loop does is not suitable. Find the addresses by tracing the original: the interrupt handler (the vector at
`0x78`) calls the sound routine; the game's reset code calls the routine that loads the Z80's program.

Time is one counter of the master clock: a 68000 cycle is 7 ticks and a Z80 cycle 15. The CPU that is behind runs one
instruction at a time. A Z80 that the 68000 has stopped (bus requested, or held in reset) goes on from the time of the
68000's access to the Z80's bus registers, as in the original. A Z80 that reads the cartridge through its window is not made
to wait for the 68000's bus (the original delays it by a few cycles).

## 4e. Sampled sounds of a Super 32X game: `<driver>` (Mega Drive, variant `MEGADRIVE_32X_PWM`)

A Super 32X cartridge carries programs for the two SH-2 processors of the 32X adapter. For some games the SH-2 plays
sampled sounds (sound effects and voices) through the adapter's PWM sound unit (in the 315-5818 chip, the name that the channel meters show). This variant runs the cartridge's two
SH-2 programs (the 68000 and the video part of the adapter are not run) and plays what the PWM unit makes. The music
of the Mega Drive side (YM2612 and PSG) is a different set of tracks: see `cart_window` in 4d.

```xml
<game id="vf" machine="SEGA_MEGADRIVE" variant="MEGADRIVE_32X_PWM" ...>
  <resources><rom name="rom" file="..." crc32="b5de9626"/></resources>
  <driver sh2_queue="0x06008774" sh2_command_address="0x20004005" sh2_command="4" sh2_warmup_ms="300" sh2_halt_master="true" cart_crc32="b5de9626"/>
  <tracks> <track id="PWM_12" title="[SFX] 12" command="0x0C" type="sfx" loops="false"/> ... </tracks>
</game>
```

| Attribute | Meaning |
|---|---|
| `sh2_queue` | The SH-2 address of the game's queue of sound requests: a 16-bit count of the bytes that follow, then one 16-bit number for each sound (the game's own sample number). |
| `sh2_command_address` | The SH-2 address of the byte through which the game's master processor tells the slave what to do next. |
| `sh2_command` | The value that makes the slave start the sounds in the queue. |
| `sh2_warmup_ms` | Optional, 50 to 5000 (default 300): the time the two processors run after the start before the first request, so that they have set the PWM unit up and are idle. The state is rebuilt this way at every switch. |
| `sh2_comm_word` | Optional, an even offset from `0x00` to `0x2E`: instead of `sh2_queue`, `sh2_command_address` and `sh2_command`, the 68000 asks the master processor for a sound by writing the communication word at this offset (the word is `sh2_comm_base`, default 0, or-ed with the track's `command`). The master plays the sound through the PWM unit by itself. Virtua Racing Deluxe has two such start-up jingles (`sh2_comm_base="0x0100"`, commands 6 and 7). |
| `sh2_sample_table` | Optional, a file offset: instead of the attributes above, the sounds are the entries of a table in the cartridge, 8 bytes each (the SH-2 address of the sound's descriptor, then its priority), and the track's `command` is the entry's number. A request does what the game's 68000 does: the descriptor address goes into the communication words 0x24 and 0x26, the priority into 0x28, command `sh2_sample_command` (default `0x3C`) into the first word and the command interrupt is raised; then command 0x08 with the argument 12 tells the master to start the sound. `sh2_sample_stop` (default `0x40`) is the command that stops it. Star Wars Arcade. |
| `sh2_start_words` | Optional, up to four hexadecimal words separated by spaces (`0x5348 0x474F`): written into the communication words 0x20, 0x22, ... after the 68000's part of the start-up, for a game whose master program waits for a word of the game's own before it runs on. |
| `sh2_comm_base` | Optional, with `sh2_comm_word`: the value that is or-ed with the track's `command`. |
| `sh2_halt_master` | Optional, `true` or `false` (default `false`): `true` stops the master processor after that start-up, for a game whose master program only idles once the sounds are requested through the queue. It makes the sounds much cheaper to produce. |
| `sh2_script` | Optional: the start-up sound of the game (the SEGA logo of Space Harrier) as the messages that the game's 68000 sends to the processors while it plays. Steps are separated by spaces; a step is `<frame>[/<interrupt>]:<offset>=<value>[,<offset>=<value>...]`: `<frame>` counts video frames (59.92 Hz) from the request, the offsets are communication words (`0x20` to `0x2E`, 16-bit values), and `<interrupt>` is the command interrupt that follows the words (1 the master, 2 the slave, 3 both; default 2). A track of the PWM unit (`unit="pwm"`, any `command`) plays the script. Space Harrier: the slave is told the sounds `0x89`, `0x8A`, `0x8B` (in the word at `0x28`, both bytes), five times `0x80` and, at the end, `0xA2`. After Burner Complete: the slave is told `0x0204` (in the word at `0x22`, with the frame counter in the word at `0x2A`), then `0x0205` five times and `0x01FF`, followed by frame ends `0x0200`; while a PWM-unit track plays, the Machine does not tell the slave the frame ends of the Z80 driver (the game's 68000 is not in its frame loop during the logo). |
| `sh2_mailbox` | Optional, with `sh2_queue`, a 68000 RAM address (the combined variant `MEGADRIVE_32X_MUSIC`): two words in which the game's sound driver leaves the numbers of sampled sounds that belong to its music (the drums; the low byte of each word, 0 is none). The game's own code takes the two numbers once a frame, hands them to the master processor and clears the words; the Machine does the same, so the drums sound with the song. Virtua Fighter: `0xFF5D1A` (the driver's work area plus 4). |
| `cart_crc32` | The CRC-32 of the cartridge image. |

A track's `command` is the number of the sample (what the master puts into the queue). A track of `type="control"` is
"Music Stop": it only restarts the processors, so the output is silent afterwards. The output of the PWM unit is not passed
through the Mega Drive's analog low-pass stage (the Mega Drive analog filter setting does not apply to it).

## 4f. Both sound makers of a Super 32X game: `<driver>` (Mega Drive, variant `MEGADRIVE_32X_MUSIC`)

A Super 32X game may have the music and effects of the Mega Drive side (4d) and the sampled sounds of the SH-2 and the PWM unit (4e). One
`<driver>` element carries the attributes of both, and the Machine runs the two on the same cartridge. A track with `unit="pwm"` is played by the
PWM unit (its `command` is the game's own sample number, as in 4e); every other track is a request of the Mega Drive's sound driver. A request for
one unit silences the other. The Mega Drive's analog low-pass setting applies to the YM2612 and the PSG channels only; the PWM channels never pass it.
With the Mega Drive part, `requests` must name one subroutine (a track's request number then does not collide with the unit bit).

## 4g. A Super 32X game whose Z80 sound driver also drives the SH-2's synthesizer (Mega Drive, variant `MEGADRIVE_32X_Z80`)

In some Super 32X games (Space Harrier) the Z80 sound driver is the sequencer of the whole music. Besides the YM2612 and the PSG it writes
events for a synthesizer that runs on the slave SH-2 and plays through the PWM unit: a ring buffer in the Z80's RAM (the byte at
`sh2_event_ring` is the write index, the events follow from the next address). The game's 68000 takes the events out once a frame and hands each to
the slave through the communication words; the Machine does that. The `<driver>` element has the attributes of 4c (the Z80 program, `request`,
`release_cycle`, `warmup_frames`, `region`, `cart_crc32`) and of 4e (`sh2_warmup_ms`, `sh2_halt_master`), and:

| Attribute | Meaning |
|---|---|
| `cart_window` | `32x` (as in 4d): the Z80 reads the cartridge through the 32X windows; `cart_window_bank` is the megabyte of the second window (default `0`). |
| `sh2_event_ring` | The Z80 RAM address (up to `0x1FFE`) of the ring buffer's write index. An event is one to three bytes: the command, then its parameters (`0x7F` one parameter, `0x70` to `0x75` two). |

Every track is a request of the Z80 driver (`command` is the request byte). A request starts the slave afresh and then makes the request; "Music Stop"
(`type="control"`) restarts both.

In other games (After Burner Complete) the slave gets no events from the Z80. The game's 68000 tells it every sound request that it gives the Z80 driver
(in the communication word at `sh2_request_word`: `0x0100` plus the request number, with the slave's command interrupt), and in each vertical-blank
handler it looks at a byte that the Z80 driver sets when it takes a request: when the byte was set it clears it and tells the slave `0x0203`, then it
tells the slave `0x0200`. The slave stores the requests and plays the PWM sounds that belong to them when it has been told `0x0203`. The Machine does the same:

| Attribute | Meaning |
|---|---|
| `sh2_request_word` | Instead of `sh2_event_ring`: the offset (`0x20` to `0x2E`, from the adapter registers at `0xA15100`) of the communication word that the request goes into. After Burner Complete: `0x22`. |
| `sh2_request_flag` | The Z80 RAM address (up to `0x1FFF`) of the byte that the Z80 driver sets when it has taken a request. After Burner Complete: `0x16FD`. |

## 4h. Sound boards that take MIDI messages: `<driver>` (Model 1, `SEGA_MODEL1`)

The sound board of a Sega Model 1 game has its own 68000 (at 10 MHz), two YMW258-F (MultiPCM) sound chips (the first for the music, the second for the sound effects,
each with a sample ROM of up to 4 MB that is read through a bank register), a YM3438 that the driver uses as its timer, and a serial port. The game's main
processor does not play the music itself: it sends the sound board MIDI messages, a byte every 320 microseconds, and the board's driver does the rest.
The Machine runs the board's 68000 and sends the bytes of a track in the same way; the main processor is not emulated.

The ROMs of the game declare the board's program (`sndcpu0`, and `sndcpu1` for the second program ROM of a game that has one; the files are the 16-bit-word-swapped
dumps as they come from the game's own ROM set) and the sample ROMs as 2 MB halves: `pcm1_0`, `pcm1_1` (the first YMW258-F) and `pcm2_0`, `pcm2_1` (the second YMW258-F).
A game with less sample ROM leaves the halves it does not have out.

| Attribute of `<driver>` | Meaning |
|---|---|
| `midi` | The bytes (hexadecimal, separated by spaces) that start a track. `$S` stands for the track's `command`. Required. |
| `midi1` ... `midi7` | Other messages. A track names one with `request`: the n-th number of `requests` selects `midiN`. |
| `requests` | The numbers the tracks' `request` can name (any numbers; their position in the list gives the message number). |
| `warmup_ms` | How many milliseconds of the board's time the Machine lets the 68000 start up before it sends the first byte (default 400). |
| `$V`, `$K` (in a message) | The velocity and the status byte of the track's `set`. A track names a `set` with `set="..."`, the id of a `<set id="..." status="9D" velocity="4F"/>` child of `<driver>` (at most 15); a track without a `set`, and a `set` that gives none of them, has status `9E` and velocity `7F`. |

Example (the music is started by a three-byte message with the song number as the last byte, an effect by a note-on):

```xml
<driver midi="AE 10 $S" midi2="9E $S 7F" requests="1 2" warmup_ms="400"/>
<track id="1" title="BGM 01" command="0x01"/>
<track id="2" title="[SFX] 11" command="0x11" request="2" loops="false"/>
```

Every track starts the sound board from power-on (the driver has no command that silences every voice); "Music Stop" (`type="control"`) only does that.
The bytes of a track are the whole of the track's definition: which message starts a song or an effect is a property of the game's sound driver.

### Model 2 games with the Model 1 sound board (`SEGA_MODEL2`, variant `MODEL2_M1AUDIO`)

The first Model 2 games (Daytona USA) carry the Model 1 sound board, so their definition is the one above with `machine="SEGA_MODEL2"` and `variant="MODEL2_M1AUDIO"` (the game list then shows the system as `Model 2`). The board is the same; the 68000's jump instructions take their published times.

## 4i. Model 2 sound board with an SCSP: `<driver>` (`SEGA_MODEL2`, variant `MODEL2_SCSP`)

The sound board of a Sega Model 2A, 2B or 2C game has a 68000 (11.2896 MHz) with 512 KB of sound RAM that is shared with a YMF292-F (SCSP), a 512 KB program ROM, up to 8 MB of sample ROM that the 68000 reads and the program copies into the RAM, and a MIDI input that receives the same kind of messages as the Model 1 board takes. `<driver>` is the same as in 4h (`midi`, `midi1` ... `midi7`, `requests`, `warmup_ms`, `<set>`).  `warmup_ms` is the time the board's own start-up takes: a message that comes earlier waits for the end of it, so it has to be at least as long as that (the start-up is not played, so a longer value costs only the time the Machine needs to run it when a track is chosen).

| ROM name | Content |
|---|---|
| `audiocpu` | the 68000's program ROM (the 16-bit-word-swapped dump as it comes from the game's ROM set) |
| `smp0`, `smp1`, `smp2`, `smp3` | the sample ROMs of 2 MB at 0, 0x200000, 0x400000 and 0x600000 of the sample space (word-swapped); a game that has fewer leaves the others out |

## 5. Tracks: `<tracks>` and `<track>`

```xml
<tracks>
  <track id="BGM_00" command="0x00" title="Music Stop" type="control"/>
  <track id="BGM_92" command="0x92" title="Maximum Power"/>
</tracks>
```

| Attribute | Required | Meaning |
|---|---|---|
| `id` | yes | Identifier of the track. Any text, at most 63 bytes. Must be unique within the file. |
| `title` | yes | Name shown in the track list. |
| `command` | yes | The value sent to the game's sound program. |
| `type` | no | `control`, `wsg` or `sfx`. Omit it for an ordinary track. |
| `loops` | no | `false` for a track that ends by itself. |
| `unit` | no | `pwm`: the track is played by the 32X's PWM sound unit (4f). |
| `set` | no | Famicom Disk System and Mega Drive: the `id` of the `<driver><set>` used for this track (sections 4b and 4c). |
| `request` | no | NES and Famicom Disk System: the address, from `<driver requests>`, the `command` is written to (sections 4a and 4b). |

**`set` and `request`.** They are read for every game, but only the NES (`request`), the Famicom Disk System and the Mega Drive (`set`) use them. A `set` that no
`<driver><set>` declares, or a `request` that is not in `<driver requests>`, is an error and the whole file is not
loaded.

**`id`.** Duplicate ids inside one file are not detected. Selecting either of two tracks with the same
`id` plays the first one. Values longer than 63 bytes are silently cut off, which can turn two
different ids into the same one.

**`title`.** At most 127 bytes of UTF-8. ASCII uses 1 byte per character; Japanese characters use 3
bytes, so about 42 Japanese characters fit. Anything longer is cut off at the byte limit, and if the
cut falls inside a character, that last character is shown as a replacement character.

**`command`.** The value sent to the sound hardware for this track. Write it as hexadecimal with a
`0x` prefix (`0x92`), or as a decimal number (`146`). The value must be between 0 and 255.
Hexadecimal digits without the `0x` prefix (`ff`), values above 255, negative values, and text that is
not a number are errors. What a value means is decided by each game's sound program, so this document
does not list values; take them from the game's own sound test or from existing files.

**`type`.**

- Omitted: an ordinary track. It is sent to the sound hardware and played.
- `control`: a control command such as "stop". The command is sent, but playback is not started and
  the play time does not advance. Use it for a Music Stop entry. On an NES the Machine only starts again from
  the freshly initialized state for it and makes no request (section 4a, "Control tracks").
- `wsg`: a request for a **WSG sound effect**. `command` is the effect number from the game's own
  sound test (the game's test screen labels it "PSG NUMBER"). Only Dragon Spirit (`NAMCO_SYSTEM1`)
  supports it; the numbers are `0x00` to `0x24`. Numbers `0x02`, `0x06`, `0x10`, `0x11`, `0x12` and
  `0x13` currently produce no sound in Chipestra, so they are not listed in the shipped file.
- `sfx`: a request for a **sound effect of the game's own sound program** (the NES games and the Mega Drive). `command` is
  the effect number the game itself uses. It is played like a song (the game starts the effect through its
  own effect request), and only games that can start an effect that way can play it: the NES games that name an `sfx`
  variable in `<driver>` (section 4a) and the Mega Drive (sections 4c and 4d, where it is an ordinary request number).
- Any other value (`Control`, `psg`, an empty value, ...) is an error and the whole file is not loaded.

**`loops`.** Tracks are assumed to loop forever and are never stopped automatically. Write
`loops="false"` for a track that ends by itself (an ending, a jingle, a sound effect). Such a track
stops automatically when the sound has been silent for about 4 seconds after it was first heard;
silence at the beginning of the track is not counted, and a track that never makes a sound is not
stopped. Only the exact lower-case text `false` has this effect; any other value (`False`, `0`, `no`)
is treated as a looping track.

Examples from the shipped files:

```xml
<track id="30" title="Boss Destroyed (Boss Clear)" command="0x16" loops="false"/>
<track id="0"  title="Music Stop" command="0x00" type="control"/>
<track id="WSG_00" command="0x00" type="wsg" title="[SFX] Credit" loops="false"/>
```

## 6. Writing special characters

Inside an attribute value written with double quotes, these characters must be written as entities:

| Character | Write as |
|---|---|
| `"` | `&quot;` |
| `&` | `&amp;` |
| `<` | `&lt;` |
| `>` | `&gt;` |
| `'` | `&apos;` (optional inside double quotes) |

Numeric character references such as `&#x3042;` also work. Example: `title="Rock &amp; Roll"` is shown as
`Rock & Roll`.

## 7. Mistakes and what happens

A file with an error is **not loaded**, but all other files are. After Chipestra starts, one message
box titled "Chipestra - XML Load Errors" lists the files that failed and why (at most 10 files are
listed, followed by a count of the rest), and the other games remain usable:

```
2 game definition files could not be loaded:

broken1.xml
    FormatException: game definition xml: XML parse error: Error parsing start element tag
broken2.xml
    FormatException: game definition xml: <track> is missing required attribute 'id'

The other games are still available.
```

Typical causes and the text shown after the file name:

| Mistake | Text |
|---|---|
| Not well-formed XML | `game definition xml: XML parse error: ...` |
| Root element is not `<chipestra>`, or no `<game>` | `game definition xml: no <chipestra><game> element found` |
| `<!DOCTYPE` present | `game definition xml: DOCTYPE declarations are not accepted in definition XML` |
| File larger than 4 MiB | `game definition xml: input size exceeds the 4194304 byte limit` |
| Required attribute missing or empty | `game definition xml: <track> is missing required attribute 'id'` (also `<game>`, `<rom>`) |
| Unknown `type` | `game definition xml: <track id="a">: unknown type "psg" (expected "control", "wsg" or "sfx", or no type attribute)` |
| `command` not a valid number from 0 to 255 | `OverflowException` or `FormatException` with a short description of the value |
| Same game `id` as an earlier file | `game id "gprider" is already defined by Arcade/Sega/XBoard/gprider.xml (My/gprider.xml is ignored)` |

Mistakes that do **not** produce a message when Chipestra starts: a wrong `machine` or `variant`
(reported when you select a track, see section 3), wrong ROM file names, sizes or checksums (reported
when you select a track, see section 4), a wrong ROM `name` (not reported at all, see section 4),
duplicate track ids, and misspelled optional attributes.

## 8. Requests the game does not support

`type="wsg"` and `type="sfx"` are accepted by the XML reader for any game, but only some games can play them (`wsg`: Dragon Spirit; `sfx`: the NES games and the Mega Drive). In any
other game, selecting such a track shows the message `Cannot play "<title>": this game's sound driver
does not support this kind of track.` and nothing is played. The same message appears in Dragon Spirit
for a number above `0x24`.

## 9. A minimal complete example

```xml
<chipestra>
  <game id="AFTERBURNER2" title="After Burner II" machine="SEGA_XBOARD" variant="XBOARD_BASE"
        manufacturer="Sega" archive="aburner2">
    <resources>
      <rom name="soundcpu" file="epr-11112.17" size="65536"  crc32="d777fc6d"/>
      <rom name="pcm1"     file="mpr-10931.11" size="131072" crc32="9209068f"/>
      <rom name="pcm2"     file="mpr-10930.12" size="131072" crc32="6493368b"/>
      <rom name="pcm3"     file="epr-11102.13" size="131072" crc32="6c07c78d"/>
    </resources>
    <tracks>
      <track id="BGM_00" command="0x00" title="Music Stop" type="control"/>
      <track id="BGM_92" command="0x92" title="Maximum Power"/>
      <track id="BGM_91" command="0x91" title="Final Take Off"/>
    </tracks>
  </game>
</chipestra>
```

Save it as, for example, `xml/Arcade/Sega/XBoard/afterburn2.xml` (any folder below `xml` works), set the ROM Root in Settings to a folder that contains `aburner2.zip` (or a folder named `aburner2`), directly or in a sub-folder, and restart Chipestra.
