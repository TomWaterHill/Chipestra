# Chipestra

[English](#english) | [日本語](#日本語)

## English

Chipestra (pronounced "chip-es-tra", from "chip" and "orchestra") plays the
music of classic arcade games on Windows. Instead of playing back recordings,
it runs each game's own sound program on emulated sound hardware (the sound
CPUs and sound chips of the original board), using ROMs you supply yourself.
It also plays the music of some Famicom / NES, Famicom Disk System and Mega Drive games.

Chipestra is not a music composition tool, and it does not play VGM or other
pre-recorded music files. No ROMs are included.

Version: Ver 1.021.00

### Support history

Chipestra is designed so that additional games on a supported board can be
added by writing an XML definition file (see [docs/xml-format.md](docs/xml-format.md), or the Japanese version [docs/xml-format.ja.md](docs/xml-format.ja.md)).
The titles listed below are the ones the author has checked, grouped by the
version that added them. Other titles are not verified, even if they run on
the same hardware family.

#### Ver 1.000.00

| System | Verified titles |
|---|---|
| Sega X-Board | After Burner II, GP Rider, Thunder Blade |
| Sega Out Run | Out Run |
| Sega Space Harrier | Space Harrier (スペースハリアー) |
| Konami Gyruss | Gyruss |
| Konami Bubble System | Bubble System BIOS |
| Konami GX400 | Gradius |
| Taito Ninja Warriors | The Ninja Warriors |
| Taito F2 System | Metal Black |
| Taito Darius | Darius |
| Data East Caveman Ninja Hardware | Vapor Trail |
| Namco System 1 | Dragon Spirit |

#### Ver 1.001.00

| System | Verified titles |
|---|---|
| Capcom 68000 Based | Street Fighter (US version only: the ROM set "sf"; music, sound effects and voices) |

#### Ver 1.002.00

| System | Verified titles |
|---|---|
| Nintendo Famicom (Japan) | Star Soldier, Super Mario Bros. 3, Akumajou Densetsu, Lagrange Point, Rolling Thunder, Gimmick! |
| Nintendo Famicom Disk System | Metroid |

#### Ver 1.002.01

| System | Verified titles |
|---|---|
| Nintendo NES (North America) | Silver Surfer (US version) |

#### Ver 1.003.00

| System | Verified titles |
|---|---|
| Mega Drive (Japan) | Space Harrier II (music, sound effects and voices), Sorcerian (music and sound effects) |
| Genesis (North America) / Mega Drive (Europe) | Time Trax (prototype; music, sound effects and sampled sounds; it can be played at 60 Hz (Genesis) or at 50 Hz (Mega Drive (Europe)), listed as two games) |

#### Ver 1.004.00

| System | Verified titles |
|---|---|
| Mega Drive (Japan) | Sonic the Hedgehog (music, sound effects and the SEGA voice; the first game whose music is made by the 68000 rather than by a Z80 program) |

For the NES and the Famicom Disk System, Chipestra runs the game's own sound
routines on an emulated CPU and sound hardware (including the cartridge chips
of the Konami VRC6 and VRC7, Namco 163 and Sunsoft 5B). The track titles of
these games are given by the XML files.

#### Ver 1.005.00

| System | Verified titles |
|---|---|
| Mega Drive (Japan) | Battle Mania, Battle Mania Daiginjou, Gauntlet IV, Phantasy Star IV, Star Cruiser (music and sound effects, including the sampled sounds) |

A new setting, Settings > Mega Drive / Genesis, selects the low-pass filter of the console's analog output stage for Mega Drive sound: Off (the default; the sound is unchanged), Model 1 (Mega Drive / Genesis; a first-order filter at 3.38 kHz) or Model 2 (Mega Drive 2 / Genesis Model 2; a second-order filter at 6.14 kHz on the FM sound plus a first-order filter at 3.3 kHz on everything). The Model 2 values are those of the circuit of the Model 2 (VA3) board; earlier Model 2 boards (VA0 to VA1.8) may have a different circuit. The change takes effect immediately, also during playback.

#### Ver 1.005.01

The Model 2 filter of the Mega Drive / Genesis setting now uses the values of the circuit of the Model 2 (VA3) board, replacing the approximate values of the earlier version: a second-order filter at 6.14 kHz (Q 1.08, a small peak near 4.6 kHz) on the FM sound plus a first-order filter at 3.3 kHz on everything. Off and Model 1 are unchanged.

The Z80 of the Mega Drive games that run a 68000 sound driver (Sonic the Hedgehog, Battle Mania, Battle Mania Daiginjou, Phantasy Star IV) now stops and starts at the end of the 68000 instruction that asks for or gives back its bus, as in the original; some tracks of these games sound slightly different (the pace of the sampled sounds and the timing of the notes).

#### Ver 1.006.00

| System | Verified titles |
|---|---|
| Super 32X (Japan) | Virtua Racing Deluxe and Stellar Assault (the music and sound effects made by the Mega Drive side of the cartridge; Virtua Racing Deluxe also has the two start-up jingles that its SH-2 processor plays through the 32X's PWM sound unit), Virtua Fighter (the music of the Mega Drive side, and the sampled sounds that the cartridge's SH-2 processors play through the PWM sound unit), Space Harrier (the music and effects of its Z80 sound driver, with the sounds of the SH-2 synthesizer that the driver asks for, and the SEGA logo sound), After Burner Complete (the music and effects of its Z80 sound driver, with the sounds that its SH-2 processors play through the PWM sound unit, and the SEGA logo sound), Star Wars Arcade (the music and effects of the sound driver that runs on the 68000, and the long sampled sounds of the demo, the effects and the voices that its SH-2 processors play through the PWM sound unit) |

The 32X's two SH-2 processors, their on-chip peripherals and the PWM sound unit (in the 32X's 315-5818 chip, the name that the channel meters show) are emulated. In a Super 32X game's track list, a track marked [PWM] is played by the PWM sound unit and the other tracks by the Mega Drive's sound chips. The SEGA logo of Space Harrier and After Burner Complete (the track "SEGA Logo") is a sampled voice that the SH-2 plays through the PWM sound unit while the game's start-up animation runs; Chipestra plays it by sending the slave SH-2 the same messages as the game's 68000. Apart from the start-up jingles of Virtua Racing Deluxe, Virtua Racing Deluxe and Stellar Assault use the PWM sound unit for nothing else that has been found.

#### Ver 1.007.00

| System | Verified titles |
|---|---|
| Model 1 | Virtua Fighter (バーチャファイター) and Virtua Racing (バーチャレーシング): the music and sound effects of the sound board |

The sound board of a Sega Model 1 game is a 68000 with two YMW258-F (MultiPCM) sound chips and a YM3438 that the game's sound driver uses as its timer; Chipestra runs the board's own program and gives it the MIDI messages that the game's main processor sends (one message per track), so the main processor is not needed. The ROM files of the board are the ones of the games' ROM sets (VF.zip and vr.zip in MAME's naming, found in the ROM Root by their file names and CRC-32); the program of the main processor, its video ROMs and the I/O board's ROM are not used. The track lists are made of the songs and sounds that the sound driver can start (many are short sound effects and voices); the names are numbers, as the games' sound drivers have no names for them.

#### Ver 1.008.00

A new setting, Settings > Loudness > Level matching, brings the songs of every game to about the same loudness. Each game's XML file carries a gain (the `level_gain_db` attribute of `<game>`, between -30 and +30 dB) that was worked out from the integrated loudness (ITU-R BS.1770-4) of the game's songs, with a target of -26 LUFS; with the setting on, the gain is applied to the channels and a light limiter (it only acts above -1 dBFS) guards against clipping. Off (the default) leaves the sound exactly as before. The change takes effect within about 40 ms, also during playback. Sound effects were not measured; the gain of a game is set from its songs.

The volume of The Ninja Warriors was corrected to match MAME (the distortion of sound effects such as "SE MISS" is gone). The volume and the left/right placement of Metal Black were also corrected to match MAME.

#### Ver 1.009.00

| System | Verified titles |
|---|---|
| Sega Space Harrier | Space Harrier (スペースハリアー), the arcade version: the music and sound effects of the sound board |
| Sega Model 2 | Daytona USA (デイトナUSA), Virtua Fighter 2 (バーチャファイター2) and Rail Chase 2 (レイルチェイス2): the music and sound effects of the sound board |

The sound board of the arcade Space Harrier (Sega) is a Z80 with a YM2203 and a SegaPCM sound chip of eight voices; Chipestra runs the board's own program and gives it the sound commands that the game's main processor sends (one command per track), so the main processor is not needed. The ROM files of the board are the ones of the game's ROM set (sharrier.zip in MAME's naming, found in the ROM Root by their file names and CRC-32); the programs of the main and sub processors, the video ROMs and the protection chip's code are not used. The track lists are made of the songs and sounds that the sound driver can start (many are short sound effects and voices); the names are numbers, as the sound driver has no names for them. The Space Harrier of the Super 32X is a different game in the list.

The sound board of Daytona USA (Model 2) is the Model 1 sound board (see Ver 1.007.00). The sound boards of Virtua Fighter 2 (Model 2A) and Rail Chase 2 (Model 2B) are a 68000 with a YMF292-F (SCSP, 32 voices and a DSP). As with Model 1, Chipestra runs the board's own program and gives it the MIDI messages that the game's main processor sends (one message per track), so the main processor is not needed. The ROM files are those of the games' ROM sets (daytona.zip, vf2.zip and rchase2.zip in MAME's naming), found in the ROM Root by their file names and CRC-32; the program of the main processor, the video ROMs and the I/O board's ROM are not used. The names of the tracks are numbers, as the games' sound drivers have no names for them.

- When the sound engine keeps failing during playback, Chipestra now stops the playback and shows a message instead of staying silent; the details are also written to the log file `%LOCALAPPDATA%\Chipestra\logs\native.log`.
- Fixed a bug on some boards where the sound could go silent after selecting a track again or resetting the machine.
- The channel names of the Super 32X PWM unit are now "PWM Left" and "PWM Right".
- Fixed the delay between selecting a track and hearing the sound (Virtua Fighter and Virtua Racing).
- Fixed a bug where the timing of the sound of some channels could be off by a very small amount (many titles).
- Fixed a bug where the sound of Gyruss was interrupted in places.

#### Ver 1.010.00

| System | Verified titles |
|---|---|
| Sega Model 3 | Virtua Fighter 3 (バーチャファイター3), Scud Race (スカッドレース), Sega Rally 2 (セガラリー2) and Daytona USA 2 (デイトナUSA2): the music and sound effects of the sound board |

The sound board of Model 3 is a 68000 with two YMF292-F (SCSP) chips. Scud Race, Sega Rally 2 and Daytona USA 2 also have a digital sound board that plays the music as MPEG audio (layer 2): a Z80 board for Scud Race and a 68000 board for the other two. As with Model 1 and Model 2, Chipestra runs the boards' own programs and gives them the MIDI messages that the game's main processor sends (one message per track), so the main processor is not needed. The ROM files are those of the games' ROM sets (vf3.zip, scud.zip, srally2.zip and daytona2.zip in MAME's naming), found in the ROM Root by their file names and CRC-32; the program of the main processor, the video ROMs and the other boards' ROMs are not used. The track lists of Virtua Fighter 3, Scud Race and Daytona USA 2 come from the sound test lists of the games' programs; Sega Rally 2 lists its 14 songs and the sound effects that were found by trying the codes (their names are numbers). The MPEG music of the digital sound boards is not compared with MAME's output.

- The channel strips are narrower, so that a board of up to 68 channels (Model 3 with its digital sound board) fits on one screen without scrolling (a maximized window 1920 dots wide, at a display scale of 100%). Strips that do not fit are reached by scrolling sideways with the mouse wheel, Shift + the mouse wheel or the tilt wheel.
- Added a Japanese version of the XML format manual ([docs/xml-format.ja.md](docs/xml-format.ja.md)).
- Playback is now less likely to break up when other programs make the computer busy.
- Fixed a bug where a little of the sound just before the loop point was lost in the MPEG music of Model 3 (Scud Race).

#### Ver 1.011.00

- Fixed a bug where the progress of a song drifted slightly away from the original (Model 1).
- The timing of the 68000 instructions now follows the official documentation, so the progress of a song is more accurate (Model 2 and Model 3).
- Fixed a bug where ALL RESET put the pan of the MPEG channels of the Sega digital sound boards and of the 32X PWM channels in the centre instead of left and right.
- Changed the `machine` name of the Gradius board to `KONAMI_GX400` (and its `variant` to `GX400_BASE`). An XML file that still uses the old name `KONAMI_GRADIUS_BUBBLESYSTEM` cannot be loaded, so it has to be rewritten.
- Audio devices whose shared-mode format is 16, 24 or 32-bit integer (including the extensible form) can now be used; before, only 32-bit float and plain 16-bit were accepted.
- `chipestra_native.dll` now carries file information (version, product name) in its file properties.
- Removed the SEARCH box of the library.

#### Ver 1.012.00

| System | Verified titles |
|---|---|
| Namco Pac-Land hardware | Pac-Land (パックランド) |
| Namco Sky Kid hardware | Dragon Buster (ドラゴンバスター) |
| Namco Baraduke hardware | Metro-Cross (メトロクロス) |
| Namco Mappy hardware | Mappy (マッピー), The Tower of Druaga (ドルアーガの塔), Grobda (グロブダー) |
| Namco Libble Rabble hardware | Libble Rabble (リブルラブル), Toypop (トイポップ) |
| Namco Gaplus hardware | Gaplus (ギャプラス) |
| Namco Dig Dug hardware | Dig Dug (ディグダグ) |
| Namco Xevious hardware | Xevious (ゼビウス) |
| Namco Bosconian hardware | Bosconian (ボスコニアン) |
| Namco Pac-Man hardware | Pac-Man (パックマン) |
| Namco Rally-X hardware | New Rally-X (ニューラリーX) |
| Namco Pole Position hardware | Pole Position (ポールポジション), Pole Position II (ポールポジションII) |

The Pac-Land, Sky Kid (Dragon Buster) and Baraduke (Metro-Cross) boards have a sound processor (an HD63701 with the CUS60 program and a CUS30 sound generator, mono) that plays the songs and sound effects by itself; the game's main processor only sets request flags. Chipestra runs the sound processor's own programs and sets the request flag for each track, so the main processor is not needed. The ROM files are those of the games' ROM sets (pacland.zip, drgnbstr.zip and metrocrs.zip in MAME's naming). The track lists are every request number that makes a sound (their names are numbers; those marked [SFX] are short sounds). The output was compared with MAME's output while replaying the main processor's writes of the games' demos: the levels agree within about 2% for Pac-Land and Dragon Buster and, for Metro-Cross, within about 4% in most seconds. The long songs that the game keeps requesting while they play are marked to repeat, so they start over when they have played through.

The Mappy board has a second 6809 as sound processor with a 15XX sound generator (eight voices, mono) that plays the songs by itself from request bytes in a shared RAM; Chipestra runs that program and writes the request byte for each track. The files are those of mappy.zip with mappyj.zip (Mappy, Japan version), todruaga.zip and grobda.zip. The track names are numbers (the request positions). Over the first 55 seconds of the demos, the sound processor's writes to the sound generator are identical to MAME's for both games and the levels agree within about 5%. Grobda (a Super Pac-Man board) plays its seven songs and thirteen sound effects, and its register writes over the first 40 seconds of its demo are identical to MAME's. Toypop, Libble Rabble and Gaplus use the same sound generator with their own sound programs (the files are those of toypop.zip, liblrabl.zip and gaplus.zip); their tracks are every request position that makes a sound, and the sound processor's writes to the sound generator are identical to MAME's over the first 44 seconds (Toypop), 70 seconds (Libble Rabble) and 13 seconds (Gaplus) of the games' demos. The sampled sound effects of Gaplus are not played, because they come from sample files that are not part of the ROM set. Dig Dug runs its sound program on the third Z80 of the board and plays the same requests the game makes; the sound processor's writes to the three-voice sound generator are identical to MAME's over the first 11 seconds of the game's demo. The board's only sound hardware is that sound generator, so everything the game makes is played. Xevious uses the same board design and plays 15 sounds (the files are those of xevious.zip; the track names are the numbers of the game's sound test); the sound processor's writes to the sound generator are identical to MAME's over the first 15 seconds of the game's demo and play. The noise of the 54XX chip (explosions) is played too: its mask ROM runs as the original chip does, and the three byte sequences the game sends it (recorded from the real game) are tracks; over the recording, the noise is about 1 dB louder than the original game's. Bosconian uses the same board design with two more custom chips: the 54XX noise and the 52XX speech chip (its voice ROMs hold five voices). It plays the 13 sounds of the sound program that make sound, 3 noises and the 5 voices; over a 62-second recording of the real game (sounds, noise and speech together), the output is as loud as the original's within about 1 dB (every second within 3 dB), the sound program's writes to the sound generator are identical, and the speech waveform of the first voice is the original's. The names of the tracks are numbers, because the game has no names for them.

The Pac-Man and New Rally-X boards have no sound processor: the game's own Z80 writes the three-voice sound generator, so Chipestra runs the game's program and writes the bytes that its sound routine looks for (the game's own sound variables in RAM) to make a track start. The games have no sound test, so the tracks are named by the byte and bit they set (the long tunes are "Music" or "Tune", the short sounds are [SFX]); they were found by setting each bit in turn and by recording the games in MAME. The sound generator's writes after a request were compared with MAME's: New Rally-X's agree with MAME's in whole stretches (one effect completely over 1500 writes), and Pac-Man's agree in 2500 of 2500 writes at a fixed 2.8 ms offset; the level of a Pac-Man effect agrees with MAME's within 1%. New Rally-X's sound passes through a power amplifier on the board; its gain and its 4.4 kHz low-pass are taken from the circuit that MAME models, and its level was not compared with MAME's recording. The explosion sound of New Rally-X (a noise circuit on the board, not the sound generator) is not played. The ROM files are those of puckman.zip and nrallyx.zip.

The Pole Position board has the same arrangement as the Pac-Man board, with much more around the game's Z80: the 06XX bus controller and four Fujitsu MB88xx microcontrollers (51XX, 52XX, 53XX, 54XX), each running its own mask ROM, an eight-voice waveform generator, the engine-sound circuit and the filters behind the 54XX (noise) and the 52XX (voice). Chipestra runs the game's Z80 program and the four microcontroller ROMs, and writes the game's own sound variables to start a track. The games have no sound test, so the tracks are named by the variable they set: 16 waveform-generator effects (W00 to W15), one 54XX one-shot sound (N1), 15 continuous 54XX sounds (C01 to C15, the level of the game's noise setting), 3 voices (V1 to V3) and 4 engine pitches (E0 to E3). The writes of the waveform generator, of the 06XX window and of the engine latches after a request were compared with MAME's: for one effect, the one-shot sound and one voice, the first 600 writes are identical in value and order and keep MAME's spacing to within 0.6 ms. The 54XX one-shot level and the 52XX voice level agree with MAME's; the 54XX is a statistical match only after about 11000 instructions of the microcontroller (an interrupt phase difference). The engine level was not compared with MAME's recording. Pole Position uses the files of polepos.zip and Pole Position II those of polepos2.zip; the microcontroller ROMs are those of the namco51 to namco54 sets.

- Fixed a bug where the output queue kept growing when games were switched quickly, so that the delay grew and the output could overflow.
- New Rally-X: added the tune of the challenging stage, the car-engine track (round tune with the engine) and a corrected start tune of the challenging stage; the sound generator writes match the original game.
- Grobda: added sound test number 0C (the speech sample).
- Namco games: every game now has a Music Stop track that silences the board; songs now loop by default and only the songs that end by themselves are marked as not looping (including the name entry tunes of Pole Position, which keep sounding until the game ends them).
- Added the XML attribute `hold_frames` to a request (the request ends after the given number of frames); the coffee-break tune of Pac-Man now plays two passes (640 frames) and stops at the end of the tune.
- The sound generators of Pac-Man, New Rally-X, Dig Dug, Xevious, Bosconian and Pole Position are shown as "WSG (TTL)" (they are built from logic ICs and a PROM and have no chip number); the Mappy-family generator remains "15XX".
- Fixed a bug where a little of the sound of the previous playback was mixed into the start of the next playback.
- Fixed the Z80 instruction RLCA, which set the carry flag from the wrong bit (a sound program of Darius that uses it changes), and the Z80 non-maskable interrupt, which also overwrote the saved interrupt-enable state (IFF2) as MAME does not.

#### Ver 1.013.00

| System | Verified titles |
|---|---|
| Namco NB-1 hardware | Nebulas Ray (ネビュラスレイ), The Outfoxies (アウトフォクシーズ), Mach Breakers (マッハブレイカーズ) |
| Namco System 11 hardware | Tekken (鉄拳), Soul Edge (ソウルエッジ) |
| Namco System 22 hardware | Ridge Racer (リッジレーサー), Ridge Racer 2 (リッジレーサー2), Rave Racer (レイブレーサー) |
| Namco NA-1 hardware | Numan Athletics (ニューマンアスレチックス), F/A |
| Namco System 86 | Genpei Toma Den (源平討魔伝), Rolling Thunder (ローリングサンダー) |
| Namco Thunder Ceptor hardware | Thunder Ceptor (サンダーセプター), Thunder Ceptor II (サンダーセプターII) |
| Namco System 2 hardware | Final Lap (ファイナルラップ), Ordyne (オーダイン), Valkyrie no Densetsu (ワルキューレの伝説), Dirt Fox (ダートフォックス), Metal Hawk (メタルホーク) |
| Namco System 21 hardware | Starblade (スターブレード), Winning Run (ウイニングラン), Winning Run Suzuka Grand Prix (ウイニングラン 鈴鹿グランプリ) |
| Namco System 1 | Youkai Douchuuki (妖怪道中記), Pac-Mania (パックマニア, Japan and US sets) |

The NB-1 board has a Mitsubishi M37702 sound processor (the Namco C75, with its own 16 KB program ROM) that plays a C352 (32 PCM voices) by itself; the game's main processor only writes request numbers into a shared RAM. Chipestra emulates the M37702 and the C352 (new) and writes the requests. The song titles are numbers because the games' names for them are not known; every request number that makes a sound is listed (a request that only repeats another request's sound is left out), so the lists include many short sound effects. The first C352 writes after a request were compared with the original's in MAME for Nebulas Ray. The C75's ROM is in namcoc75.zip, and the sound and sample ROMs are in the parent sets (nebulray.zip, outfxies.zip and machbrkr.zip in MAME's naming) besides the Japanese sets named nebulrayj, outfxiesj and machbrkrj.
Namco System 11 and System 22 use the same kind of sound board: an M37702 sound processor (the C76 on System 11, the C74 on System 22, each with its own 16 KB program ROM) that plays a C352 by itself and takes request numbers from the main processor through a shared RAM. The song titles are numbers because the games' names for them are not known; every request number that makes a sound is listed, so the lists include many short sound effects. The first C352 writes after a request were compared with the original's in MAME for Tekken, Soul Edge and Ridge Racer. System 22 needs about 3 seconds to start its sound program, so the first sound after loading a game comes a little late. The C76 and C74 ROMs are in namcoc76.zip and namcoc74.zip, and the sound and sample ROMs are in the parent sets (tekken.zip, souledge.zip, ridgerac.zip, ridgera2.zip and raverace.zip in MAME's naming) besides the Japanese sets named tekkenjb, souledgeja, ridgeracj, ridgera2j and raveracej.
The NA-1 board has a Mitsubishi M37702 sound processor (the Namco C69 or C70 internal program) that plays a C219 (16 PCM voices, reading its samples from the shared work RAM) by itself; the game's own 68000 program loads the sound program and sends the requests. Chipestra plays the songs the way the games' own sound tests do: it starts the game, opens the sound test with the service switch and scripted button presses, chooses the number and plays it. The titles are the sound test numbers (the games show no names); every number that makes a sound is listed, so the lists include short sound effects. The C219 writes were compared with the original's in MAME for Numan Athletics and F/A. The C69 and C70 programs are in namcoc69.zip and namcoc70.zip, and the game ROMs are in numanathj.zip and fa.zip.
The System 86 board has a sound processor (an HD63701 with the CUS60 program and a 32 KB sub-program ROM) that plays a YM2151 and a CUS30 by itself; the main processor only leaves a request in the CUS30's shared RAM (songs go through a mailbox, sound effects through request flags). The voices (spoken lines and effects) come from a second HD63701 programmed as an 8-bit sample player, which Chipestra plays directly: the track list has them as `[PCM]` samples. The song and sound effect titles are numbers because the games' names for them are not known. The ROM sets are `genpeitd` and `rthunder`; the arcade Rolling Thunder uses the XML file name `rthunder_arcade.xml` because the NES game has `rthunder.xml`.
The Thunder Ceptor board has a sound processor (an HD63701 with the CUS60 program and a 16 KB sub-program ROM) that plays a CUS30 itself and passes the main processor's requests, left in the CUS30's shared RAM, on to two R65C02 processors: the first plays the YM2151, the second plays samples (voices and effects) through an 8-bit DAC. Chipestra emulates all three processors (the R65C02 is new). The song and sound effect titles are numbers because the games' names for them are not known; the songs are listed in the order of the game's sound test first, then the other requests that sound. The ROM sets are `tceptor` and `tceptor2`. The tracks marked as effect requests use the second request port; the game's speech-sequence ports are not played yet.
The System 2 board has a 6809 sound processor that plays a YM2151 and a C140 (24 PCM voices) and receives its requests from the main processor through a dual-port RAM. Chipestra emulates the 6809, the YM2151 and the C140 (new) and writes the requests the main processor writes. The song titles are numbers because the games' names for them are not known; only the requests that sound are listed (the songs, which the YM2151 and the C140 play, and the sound effects, which the C140 plays; many songs are requested through the second request slot, which the XML calls `type="sfx"`) (a request that only repeats another request's sound is left out). The games' engine and other continuous sounds, which the main processor drives with parameters, are not played. The ROM sets are the Japanese sets named finallapjc, ordynej, valkyrie, dirtfoxj and metlhawkj in MAME; the sound ROMs of the parent sets (finallap, ordyne, metlhawk) are read.
The System 21 board has the same sound board as System 2 (a 6809, a YM2151 and a C140, with the sample ROMs wired differently). The song titles are numbers, and only requests that sound are listed; the volume controls of the board (MB87077) are not emulated. Winning Run Suzuka Grand Prix is played from its own sound ROMs; its race music needs a third request that the game's main processor sends every frame, which Chipestra repeats.
The new Namco System 1 titles use the same sound hardware as Dragon Spirit (a 6809 sound processor with a YM2151, a CUS30 and the HD63701 voice player). The songs and sound effects are listed by the sound program's own request numbers (the numbers that make a different sound; the titles are numbers because the games' names for them are not known). The ROM sets `youkaidk2` and `pacmaniaj` also need their parent sets (`shadowld`, `pacmania`) in the ROM Root.

- Added the sound boards of Namco System 86, Thunder Ceptor, System 2, System 21, NB-1, System 11, System 22 and NA-1, with the new CPU and sound cores they need (Mitsubishi M37702/M37710, Hitachi HD63701 variants, R65C02, MC6809E, and the C140, C219 and C352 PCM chips).
- Every Namco song track of these boards loops by default; only the tracks that end by themselves are marked as not looping. Each of these games has a Music Stop track that silences the board.
- Each of these Namco games has its own loudness setting for the Level matching option, measured on its songs.
- XML: `type="sfx"` also selects the second request slot of the Namco System 2, System 21, System 86 and Thunder Ceptor sound programs, and the machine `NAMCO_NA1` plays the game's own sound test (see docs/xml-format.md).
- Volume and pan changes are now applied at the position where the chip wrote them, in step with the sound (the pan and level used to change a little earlier than the sound). The sound of many games changes slightly, including games of earlier versions; the cracking of Starblade is fixed.
- In Gyruss, Pole Position, Bosconian and Xevious, the channels that were played ahead of the others by a few milliseconds (the DAC of Gyruss; the voices of Pole Position against its engine sound; the sound generators of Bosconian and Xevious) are now in time with the rest.
- Selecting a NA-1 song now takes about half as long to start sounding (the sound is unchanged). Nebulas Ray VOICE 42 to 54 and the COIN of Youkai Douchuuki are added. A `command` in a game definition XML can now be a number above 255 (Namco NB-1 only). The Thunder Ceptor second-port sounds (the DAC) were too loud and are fixed.
- Nebulas Ray played about 1.3 times too fast because of the order in which the sound processor's timer and the main processor's request were handled; the tempo now follows the original's (the other M37702 boards of this version are unchanged).
- In Thunder Ceptor and Thunder Ceptor II, the songs the game plays at its name entry (0x0C for the top ten ranks, 0x12 for the others) loop like the original's (about 47 s and 51 s); the first notes of the songs that set no tempo of their own are now at the original's tempo.
- XML: a `<track>` of `type="control"` (Music Stop) is now used by every Namco game of this version, and a `command` above 255 is passed on by a new C ABI function, `chipestra_send_command_wide` (the existing functions and structures are unchanged; the ABI number is still 4).
- Some song titles of the Namco games were taken from the XML files of another emulator (Hoot) and from a list of titles supplied by a user.

#### Ver 1.013.01

- F/A (Namco NA-1): while a song was playing, the game's own attract demo kept writing song and effect requests, so the sound broke up at about 16 to 18 seconds and the demo's music was mixed in after 47 seconds and at about 1 minute 45 seconds. The game's program is now stopped while a song plays (Numan Athletics never wrote requests).

- F/A (Namco NA-1): changing to another song or a voice (for example from 0x03 to 0x04 or 0x0A) played the new sound together with the rest of the old song, which sounded like noise, and stopping and playing again did not clear it. The old song is now stopped completely before the next request.

#### Ver 1.014.00

- You can now read edited XML files again without restarting Chipestra. Settings has a new "XML Folder" item (empty means the `xml` folder next to `Chipestra.exe`; you can choose another folder, which is remembered) and a "Reload XML" button. Pressing it stops playback, reads the XML in that folder (and the folders below it) again, and builds the game list again; the game you had selected stays selected if it still exists. A file with an error is left out and shown in the "XML Load Errors" message with the file name and the reason (also written to `xml.log` in the `logs` folder of `%LOCALAPPDATA%\Chipestra`), and the other games load normally. See `docs/xml-format.md`.
- Settings is now divided into tabs (Folders, Mega Drive, Loudness, Audio) and opens on Folders.
- The outer margin of the channel meter panel is narrower, so that 70 strips fit a window 1920 wide without scrolling.
- When you select a song while playback is paused, the new song now starts from a clean audio pipeline, with nothing left over from the previous song.
- Model 2 and Model 3: the output of the DSP of the SCSP is now a hard-panned left/right pair.
- The output levels of the Namco CUS30 and 15XX are now derived from MAME's route values.
- Soul Edge: the panning now matches MAME.
- New Rally-X: fixed the output low-pass coefficient.
- When the master gain is above 1, the output is now clamped to full scale.
- The level matching gains of 32 titles have changed since 1.013.01. The gains are measured on songs only; voices and sound effects are left out.
- Per-track level matching cuts: a `<track>` can have its own `level_gain_db` (a cut added to the game's gain while the track plays). It is used to lower the sound effects of Pole Position and Pole Position II (see `docs/xml-format.md`).
- The 32X PWM effects of Star Wars Arcade and Virtua Fighter are no longer counted as songs when measuring their gains.
- If the application and the DLL do not match, startup now stops with an error.
- Reproduced the left-only phase inversion of the C352 sound chip. The left and right phase of four Ridge Racer tracks (C40, C43, C10, C29) and one Ridge Racer 2 track (C53) now follows MAME more closely.

#### Ver 1.015.00

| System | Verified titles |
|---|---|
| Sega Model 2 | Sega Rally Championship (セガラリーチャンピオンシップ): the music and sound effects of the sound board |
| Tecmo (Sega Model 2) | Dead or Alive (デッドオアアライブ) |
| Psikyo (Sega Model 2) | Zero Gunner (ゼロガンナー) |
| Jaleco (Sega Model 2) | Super GT 24h (スーパーGT24H), Over Rev (オーバーレブ) |
| Namco System 2 hardware | Burning Force (バーニングフォース), Dragon Saber (ドラゴンセイバー) |

Sega Rally Championship (Model 2A), Dead or Alive (Model 2A), Zero Gunner (Model 2A), Super GT 24h (Model 2B) and Over Rev (Model 2C) have the same SCSP sound board as Virtua Fighter 2 (MAME's srallyc.zip, doaa.zip with doa.zip, zerogunaj.zip with zerogun.zip, sgt24h.zip and overrev.zip). The track names of Sega Rally Championship, Dead or Alive and Over Rev are the ones of the games' sound tests; the tracks of Zero Gunner and Super GT 24h are numbers.

Burning Force uses the set burnforc, and Dragon Saber the Japanese set dsaberj with the sound ROMs of its parent dsaber; their track titles are the songs' names. Dragon Saber also lists the arranged songs of Dragon Spirit ("Dragon Spirit II").

- Fixed two errors in the DSP of the SCSP (the sound chip of Sega Model 2 and Model 3). The reverb of Virtua Fighter 2, Virtua Fighter 3 and other games on these boards now sounds in its intended form.
- With Level matching off, Virtua Fighter 2 now sounds about 10 dB quieter than in the earlier version, because the error in its reverb is fixed.
- The level matching gains of Virtua Fighter 2, Virtua Fighter 3 and Rail Chase 2 have changed.
- The track list and the line of the playing track now show each track as "ID | TITLE".
- While Chipestra runs, each game keeps its selected track and the position of its track list.
- XML: new `<game>` attributes `trim_lead` and `dc_block` (see [docs/xml-format.md](docs/xml-format.md)).

#### Ver 1.016.00

| System | Verified titles |
|---|---|
| Taito The Ninja Warriors hardware | Darius II (ダライアスII) |
| Taito F2 System | Cameltry (キャメルトライ), Don Doko Don (ドンドコドン), PuLiRuLa (プリルラ), Gun Frontier (ガンフロンティア) |
| Sega Space Harrier hardware | Hang-On (ハングオン), Enduro Racer (YM2203 version) (エンデューロレーサー) |

Darius II has the same sound board as The Ninja Warriors (MAME's darius2.zip). The four F2 System games use the Japanese sets cameltryj, dondokodj, pulirulaj and gunfrontj, together with the zips of their parents (cameltry, dondokod, pulirula and gunfront), which hold the sound ROMs. Hang-On and Enduro Racer are the versions with a YM2203 sound chip, on the same sound board as Space Harrier (hangon.zip, and enduror1.zip with enduror.zip).

- Fixed the maker of Dead or Alive (Tecmo), Zero Gunner (Psikyo), Super GT 24h and Over Rev (Jaleco): the game list now shows them under these companies instead of Sega.
- The game list now groups an arcade game under its own maker (`<game manufacturer>` in XML), and under the maker of the board when the file names none.

#### Ver 1.017.00

| System | Verified titles |
|---|---|
| Sega Out Run hardware | Super Hang-On (スーパーハングオン), Turbo OutRun (ターボアウトラン) |
| Sega Y-Board | G-LOC, Galaxy Force II (ギャラクシーフォースII), Power Drift (パワードリフト), Rail Chase (レイルチェイス), Strike Fighter (ストライクファイター) |

These games have a Z80 with a YM2151 and a SegaPCM sound chip. Chipestra runs the sound board's own program and gives it the sound commands that the game's main processor sends. The ROM files are in MAME's shangon.zip, toutrun.zip, gloc.zip, gforce2.zip, pdrift.zip, rchase.zip and strkfgtr.zip (for the Japanese versions listed here, the sound ROMs are in these zips of the parent sets). The engine sounds of Super Hang-On and Turbo OutRun, which the main processor makes as the game runs, are not played.

#### Ver 1.021.00

| System | Verified titles |
|---|---|
| Sega X-Board | Super Monaco GP (スーパーモナコGP) |
| Sega Out Run hardware | Enduro Racer (YM2151 version) (エンデューロレーサー) |
| Taito Air System | Air Inferno (エアーインフェルノ), Top Landing (トップランディング) |
| Taito B System | Rastan Saga II (ラスタンサーガII) |
| Taito H System | Syvalion (サイバリオン) |
| Taito L System | Raimais (レイメイズ) |
| Taito Operation Thunderbolt hardware | Operation Thunderbolt (オペレーションサンダーボルト) |
| Taito Z System | Chase H.Q. (チェイスH.Q.), Continental Circus (コンチネンタルサーカス), Night Striker (ナイトストライカー) |
| SNK Neo Geo | Art of Fighting (龍虎の拳), Fatal Fury (餓狼伝説), The King of Fighters '94, Metal Slug (メタルスラッグ), Samurai Shodown (サムライスピリッツ), Twinkle Star Sprites (ティンクルスタースプライツ), Galaxy Fight (ギャラクシーファイト) |
| Psikyo Gunbird hardware | Strikers 1945 (ストライカーズ1945) |
| Video System Aero Fighters hardware | Sonic Wings (ソニックウイングス) |
| Capcom CPS-1 | Forgotten Worlds (フォゴットンワールド), Ghouls'n Ghosts (大魔界村), Street Fighter II (ストリートファイターII), Strider (ストライダー飛竜), Street Fighter Alpha (ストリートファイターZERO, CPS Changer) |
| Jaleco Mega System 1 | Plus Alpha (プラスアルファ), Rod-Land (ロッドランド) |
| Capcom 1942 hardware | 1942 |
| Capcom YM2203 hardware | 1943 (1943 ミッドウェイ海戦), 1943 Kai (1943改), Legendary Wings (アレスの翼), Section Z (セクションZ) |
| Capcom Bionic Commando hardware | Bionic Commando (トップシークレット) |
| Konami Time Pilot hardware | Time Pilot (タイムパイロット) |

The Taito boards have a Z80 and a YM2610, and Chipestra runs the sound board's own program. The ROM files are in MAME's ainferno.zip, topland.zip, nastar.zip, syvalion.zip, raimais.zip, othunder.zip, chasehqj.zip, contcirc.zip and nightstr.zip (for the Japanese versions listed here, the sound ROMs are in these zips of the parent sets, except Chase H.Q., whose Japanese set has its own sound ROMs in chasehqj.zip). The arcade boards of the Z System have front and rear speakers; Chipestra mixes them into the two outputs. Super Monaco GP (smgp.zip) includes the second sound board for its rear speakers, and Enduro Racer is now also available as the version with a YM2151 (enduror.zip). Raimais and Chase H.Q. also list their voices, marked [Voice].

These boards have a Z80 (or a compatible) and a YM2610, and Chipestra runs the sound board's own program. The Neo Geo games use MAME's aof.zip, fatfury1.zip, kof94.zip, mslug.zip, samsho.zip, twinspri.zip and galaxyfg.zip. Strikers 1945 uses the Japanese set s1945nj with the sound ROMs of its parent (s1945nj.zip and s1945.zip), and Sonic Wings uses sonicwi.zip with aerofgt.zip.

The CPS-1 boards have a Z80 with a YM2151 and an OKI M6295, and the Mega System 1 boards have a 68000 with a YM2151 and two OKI M6295. Chipestra runs the sound board's own program. The ROM files are in MAME's forgottn.zip, ghouls.zip, sf2.zip, striderjr.zip with strider.zip, sfzch.zip, plusalph.zip, and rodlandj.zip with rodland.zip.

1942 and Time Pilot have a Z80 with two AY-3-8910, the YM2203 boards have a Z80 with two YM2203, and Bionic Commando has a Z80 with a YM2151. Chipestra runs the sound board's own program. The ROM files are in MAME's 1942.zip, 1943j.zip with 1943.zip, 1943kai.zip, lwingsj.zip with lwings.zip, sectionza.zip with sectionz.zip, topsecrt2.zip with bionicc.zip, and timeplt.zip (the Japanese versions listed here may need the zips of their parent sets).

- XML: a new `<driver boot_commands>` attribute for Neo Geo games gives the commands the game's main program sends to the sound program before its first song (see [docs/xml-format.md](docs/xml-format.md)).
- [docs/xml-format.md](docs/xml-format.md) now also lists the boards that the last versions added.

### Features

- Per-channel level meters, pan, mute and solo
- Master volume and level meter
- Optional level matching: every game's songs are brought to about the same loudness (Off by default)
- Optional console analog-stage low-pass filter for Mega Drive sound (Off, Model 1, Model 2)
- Selectable output sample rate (automatic by default; in shared mode the
  Windows sound settings take priority)
- WASAPI shared-mode output
- Tracks that end by themselves stop automatically
- Games and track lists are defined in XML files, so you can add or correct
  them yourself (see [docs/xml-format.md](docs/xml-format.md), or the Japanese version [docs/xml-format.ja.md](docs/xml-format.ja.md))

### What you need

- Windows 11 (64-bit). Chipestra has only been tested on Windows 11.
- .NET 10 Desktop Runtime (x64), available from
  [Microsoft](https://dotnet.microsoft.com/download/dotnet/10.0). If it is not
  installed, Windows shows a message with a download link when you start
  Chipestra.
- ROM files of the games you want to play. Chipestra does NOT include any
  ROMs, BIOS images or other game data. You must supply your own, and
  point Chipestra at the folder that contains them (Settings > ROM Root).
  For the NES, a .nes image of the game is used; for the Famicom Disk System,
  a .fds disk image (no BIOS is needed); for the Mega Drive, the cartridge image
  (SpaceHarrier2.smd, SpaceHarrier2.bin or SpaceHarrier2.md; the layout is recognised) in SpaceHarrier2.zip, likewise Sorcerian.smd, Sorcerian.bin or Sorcerian.md in Sorcerian.zip, and TimeTrax.bin, TimeTrax.md or TimeTrax.smd for Time Trax, and SonicTheHedgehog.smd, SonicTheHedgehog.bin or SonicTheHedgehog.md in SonicTheHedgehog.zip for Sonic, and likewise a .smd, .bin or .md file in a .zip of the same name (BattleMania, battleManiaDaiginjyo, GauntletIV, "Phantasy Star The end of the millennium" and StarCruiser) for Battle Mania, Battle Mania Daiginjou, Gauntlet IV, Phantasy Star IV and Star Cruiser. The Super 32X cartridge images (the .32x, .bin or .md file) are found in the same way, by their CRC-32 under any name inside a .zip. Lagrange Point additionally needs
  the ROM set "ds1001" (ds1001.zip), which holds the instrument table of the
  VRC7 sound chip.
- The names of the NES, Famicom Disk System and Mega Drive files and of their
  .zip files need not match the ones above (for example
  "Space Harrier II (Japan, USA).md" in any .zip). When no file has the
  expected name, Chipestra looks inside the .zip files under the ROM Root for
  the file by its CRC-32 (a Mega Drive file in the Super Magic Drive layout, by
  its size). A file found this way is used only if it is the only match; the
  window shows which file was used. Files that are not in a .zip are found by
  name only.

### Download and run

1. Download Chipestra-<version>.zip from the Releases page of this repository (<version> is the version number of the release, for example 1.013.00).
2. Extract it. You get a folder named Chipestra-<version>.
3. Run Chipestra.exe in that folder.
4. Open Settings and set ROM Root to the folder that contains your ROM files.
   Sub-folders are searched too.

The executable is not code-signed, so Windows SmartScreen may show a warning
on first launch (More info > Run anyway).

Settings are saved in %LOCALAPPDATA%\Chipestra\settings.json. To remove
Chipestra, delete the extracted folder and the %LOCALAPPDATA%\Chipestra folder.

### Building from source

Tools (the project is built and tested with these):

- Windows 11 (64-bit) and PowerShell 7 or later
- Visual Studio 2026 (18.x) with the workloads "Desktop development with C++"
  and ".NET desktop development", and the "vcpkg package manager" component
- .NET SDK 10 (the projects target net10.0 / net10.0-windows; built with 10.0.401)
- CMake 3.24 or later, on PATH (CMakeLists.txt requires 3.24; built with 4.4.2)
- vcpkg: the Native build uses vcpkg manifest mode
  (src/Chipestra.Native/vcpkg.json lists libsoxr, pinned by a baseline). The
  build script uses the vcpkg bundled with Visual Studio, or the one that
  VCPKG_ROOT points to. libsoxr is downloaded and built the first time you
  configure, so an internet connection is needed then.

Build and test everything (Release, x64) from a PowerShell prompt in the
repository root:

    .\tools\verify.ps1

This builds the Native library with CMake, runs the Native tests, builds
Chipestra.slnx with dotnet, runs the managed tests and checks that the build
output is consistent. The last check fails if the working tree has
uncommitted or untracked files. The application ends up in
src\Chipestra.App\bin\Release\net10.0-windows\Chipestra.exe.

Build the release package (run verify.ps1 first):

    .\tools\package-release.ps1 -Zip

This creates dist\Chipestra-<version>\ and dist\Chipestra-<version>.zip
(the version comes from version.props).

Tests that need ROM files are optional. Set the environment variable
CHIPESTRA_ROM_ROOT to a folder that contains your ROM files before running
verify.ps1. If it is not set, those tests are skipped.

### Contributing and support

Bug reports are welcome. Code contributions are not accepted for now.

Please do not ask where to get ROMs. Chipestra does not provide ROMs, and
questions about obtaining them will not be answered.

### License

Chipestra is free software, licensed under the GNU General Public License,
version 2 or (at your option) any later version. See [LICENSE](LICENSE).

Third-party code and libraries are listed in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md); their license texts are in
the [licenses/](licenses/) folder. The source code of the bundled libsoxr
library (soxr.dll) is available as a separate download on the Releases page.

Copyright (C) 2026 Tom Water Hill

### Acknowledgments

Chipestra's CPU and sound-chip implementations are ported and adapted from
the work of many developers, especially the MAME project. See
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) for the full list of
copyright holders.

### Disclaimer

Chipestra is an independent project. It is not affiliated with or endorsed by
the MAME project or by any game publisher. All game titles and trademarks
belong to their respective owners.

## 日本語

Chipestra（チップエストラ。「チップ」と「オーケストラ」から）は、昔のアーケードゲームの音楽を Windows で再生するソフトです。録音した音を流すのではなく、ご自身で用意した ROM を使い、元の基板のサウンド CPU と音源チップをエミュレートして、ゲーム自身のサウンドプログラムを動かして鳴らします。ファミコン（NES）、ファミコン ディスクシステム、メガドライブの一部のゲームの音楽も再生できます。

Chipestra は作曲用のソフトではなく、VGM などの録音済みの音楽ファイルを再生するソフトでもありません。ROM は含まれていません。

バージョン: Ver 1.021.00

### 対応の履歴

Chipestra は、対応している基板上のゲームを、XML 定義ファイルを書くことで追加できるように設計されています（英語版は [docs/xml-format.md](docs/xml-format.md)、日本語版は [docs/xml-format.ja.md](docs/xml-format.ja.md) を参照）。ここに挙げたタイトルは、作者が確認したもので、追加した版ごとに分けています。同じハードウェア系列でも、載っていないタイトルは、確認していません。

#### Ver 1.000.00

| システム | 確認したタイトル |
|---|---|
| Sega X-Board | After Burner II（アフターバーナー II）、GP Rider、Thunder Blade（サンダーブレード） |
| Sega Out Run | Out Run（アウトラン） |
| Sega Space Harrier | Space Harrier（スペースハリアー） |
| Konami Gyruss | Gyruss（ジャイラス） |
| Konami Bubble System | Bubble System BIOS |
| Konami GX400 | Gradius（グラディウス） |
| Taito Ninja Warriors | The Ninja Warriors（ザ・ニンジャウォリアーズ） |
| Taito F2 System | Metal Black（メタルブラック） |
| Taito Darius | Darius（ダライアス） |
| Data East Caveman Ninja Hardware | Vapor Trail（空牙） |
| Namco System 1 | Dragon Spirit（ドラゴンスピリット） |

#### Ver 1.001.00

| システム | 確認したタイトル |
|---|---|
| Capcom 68000 Based | Street Fighter（ストリートファイター。US 版の ROM セット sf のみ対応。BGM、効果音、ボイスを再生できます） |

#### Ver 1.002.00

| システム | 確認したタイトル |
|---|---|
| Nintendo ファミコン（日本） | Star Soldier（スターソルジャー）、Super Mario Bros. 3（スーパーマリオブラザーズ 3）、Akumajou Densetsu（悪魔城伝説）、Lagrange Point（ラグランジュポイント）、Rolling Thunder（ローリングサンダー）、Gimmick!（ギミック！） |
| Nintendo Famicom Disk System（ファミコン ディスクシステム） | Metroid（メトロイド） |

#### Ver 1.002.01

| システム | 確認したタイトル |
|---|---|
| Nintendo NES（北米） | Silver Surfer（シルバーサーファー。US 版） |

#### Ver 1.003.00

| システム | 確認したタイトル |
|---|---|
| Mega Drive（日本） | Space Harrier II（スペースハリアー II。BGM、効果音、ボイスを再生できます）、Sorcerian（ソーサリアン。BGM、効果音を再生できます） |
| Genesis（北米）/ Mega Drive（欧州） | Time Trax（タイムトラックス。試作版。BGM、効果音、サンプル音を再生できます。60 Hz（Genesis）と 50 Hz（Mega Drive（欧州））の両方で再生でき、一覧には 2 つのゲームとして並びます） |

#### Ver 1.004.00

| システム | 確認したタイトル |
|---|---|
| Mega Drive（日本） | Sonic the Hedgehog（ソニック・ザ・ヘッジホッグ。BGM、効果音、SEGA の声を再生できます。音楽を Z80 のプログラムではなく 68000 で処理する最初のゲームです） |

NES とファミコン ディスクシステムでは、エミュレートした CPU と音源（Konami の VRC6・VRC7、Namco 163、Sunsoft 5B のカートリッジ内の音源を含む）の上で、ゲーム自身のサウンドのルーチンを動かします。これらのゲームの曲名は、XML ファイルで与えています。

#### Ver 1.005.00

| システム | 確認したタイトル |
|---|---|
| Mega Drive（日本） | Battle Mania（バトルマニア）、Battle Mania Daiginjou（バトルマニア大吟醸）、Gauntlet IV（ガントレット）、Phantasy Star IV（ファンタシースター 千年紀の終りに）、Star Cruiser（スタークルーザー）。BGM と効果音（サンプリング音を含む）を再生できます |

設定に「Mega Drive / Genesis」の項目を追加しました。メガドライブの音に、本体のアナログ出力段のローパスフィルタを掛けるかどうかを選べます: Off（既定。音は変わりません）、Model 1（Mega Drive / Genesis。3.38kHz の1次）、Model 2（Mega Drive 2 / Genesis Model 2。FM の音に 6.14kHz の2次、全体に 3.3kHz の1次）。Model 2 の値は、Model 2（VA3）の基板の回路の値です。それより前の Model 2 の基板（VA0〜VA1.8）は、回路が違う可能性があります。切り替えは、再生中でもすぐに反映されます。

#### Ver 1.005.01

設定の「Mega Drive / Genesis」の Model 2 のフィルタを、Model 2（VA3）の基板の回路の値に変えました（前の版の近似の値から変更）。FM の音に 6.14kHz の2次（Q 1.08。4.6kHz 付近にわずかな山があります）、全体に 3.3kHz の1次です。Off と Model 1 は変わりません。

68000 のサウンドドライバーを動かすメガドライブのゲーム（ソニック・ザ・ヘッジホッグ、バトルマニア、バトルマニア大吟醸、ファンタシースター IV）で、Z80 がバスを取られる・返されるタイミングを、実機と同じく 68000 の命令の終わりにしました。これらのゲームの一部の曲で、サンプル音の速さや音の出るタイミングがわずかに変わります。

#### Ver 1.006.00

| システム | 確認したタイトル |
|---|---|
| Super 32X（日本） | Virtua Racing Deluxe（バーチャレーシング デラックス）、Stellar Assault（ステラアサルト）（どちらもカートリッジのメガドライブ側が作る BGM と効果音。バーチャレーシング デラックスには、SH-2 が 32X の PWM 音源で鳴らす起動時のジングル2つも含みます）、Virtua Fighter（バーチャファイター）（メガドライブ側の BGM に加えて、カートリッジの SH-2 が PWM 音源で鳴らすサンプル音）、Space Harrier（スペースハリアー）（Z80 のサウンドドライバーの BGM と効果音。ドライバーが SH-2 のシンセサイザーに頼む音と、SEGA のロゴの音も鳴らします）、After Burner Complete（アフターバーナー コンプリート）（Z80 のサウンドドライバーの BGM と効果音に加えて、SH-2 が PWM 音源で鳴らす音と、SEGA のロゴの音）、Star Wars Arcade（スターウォーズ アーケード）（68000 で動くサウンドドライバーの BGM と効果音、およびデモの音楽、効果音、声など、SH-2 が PWM 音源で鳴らす長いサンプル音） |

32X の2つの SH-2、その内蔵周辺機能、PWM 音源（32X の 315-5818 に入っているもので、チャンネルメーターにはこの型番が出ます）をエミュレートしています。Super 32X のゲームのトラック一覧では、[PWM] の付いたトラックを PWM 音源が、それ以外のトラックをメガドライブの音源が鳴らします。スペースハリアーとアフターバーナー コンプリートの SEGA のロゴ（トラック「SEGA Logo」）は、ゲームの起動時のアニメーションの間に SH-2 が PWM 音源で鳴らすサンプル音の声です。Chipestra は、ゲームの 68000 と同じメッセージをスレーブの SH-2 に送って鳴らします。Virtua Racing Deluxe と Stellar Assault では、Virtua Racing Deluxe の起動時のジングルのほかに、PWM 音源を使う音は見つかっていません。

#### Ver 1.007.00

| システム | 確認したタイトル |
|---|---|
| Model 1 | Virtua Fighter（バーチャファイター）、Virtua Racing（バーチャレーシング）: サウンドボードの BGM と効果音 |

セガ Model 1 のサウンドボードは、68000 に YMW258-F（MultiPCM）音源2個と、ゲームのサウンドドライバーがタイマーとして使う YM3438 を載せたものです。Chipestra は、ボードのプログラムをそのまま動かし、ゲームのメインプロセッサーが送る MIDI メッセージ（1トラックにつき1メッセージ）を与えるので、メインプロセッサーは要りません。使う ROM は、ゲームの ROM セット（MAME の名前では VF.zip と vr.zip）のサウンドボードのファイルで、ROM Root の中から、ファイル名と CRC-32 で見つけます。メインプロセッサーのプログラム、映像の ROM、I/O ボードの ROM は使いません。トラックの一覧は、サウンドドライバーが鳴らせる曲と音（短い効果音や声が多数）で、ゲームのサウンドドライバーには名前が無いので、名前は番号です。

#### Ver 1.008.00

設定に「Loudness」の「Level matching」を追加しました。ゲームごとの音量の差をそろえる設定です。各ゲームの XML ファイルに、そのゲームの曲の統合ラウドネス（ITU-R BS.1770-4）から、目標 -26 LUFS として求めた補正値（`<game>` の `level_gain_db` 属性、-30〜+30 dB）が書かれていて、有効にすると、その値をチャンネルに掛け、割れを防ぐ軽いリミッター（-1 dBFS を超えるときだけ働きます）を通します。Off（既定）のときは、音は今までと完全に同じです。切り替えは約40ミリ秒で反映され、再生中でも使えます。効果音は測っておらず、補正値は曲から決めています。

ニンジャウォリアーズの音量を MAME に合わせて直しました（効果音「SE MISS」などの音割れがなくなりました）。メタルブラックの音量と左右の出し方も MAME に合わせて直しました。

#### Ver 1.009.00

| システム | 確認したタイトル |
|---|---|
| Sega Space Harrier | Space Harrier（スペースハリアー。アーケード版。サウンドボードの BGM と効果音） |
| Sega Model 2 | Daytona USA（デイトナUSA）、Virtua Fighter 2（バーチャファイター2）、Rail Chase 2（レイルチェイス2）: サウンドボードの BGM と効果音 |

アーケード版のスペースハリアー（セガ）のサウンドボードは、Z80 に YM2203 と、8ボイスの SegaPCM 音源を載せたものです。Chipestra は、ボードのプログラムをそのまま動かし、ゲームのメインプロセッサーが送るサウンドコマンド（1トラックにつき1コマンド）を与えるので、メインプロセッサーは要りません。使う ROM は、ゲームの ROM セット（MAME の名前では sharrier.zip）のサウンドボードのファイルで、ROM Root の中から、ファイル名と CRC-32 で見つけます。メインプロセッサーとサブプロセッサーのプログラム、映像の ROM、保護用チップのコードは使いません。トラックの一覧は、サウンドドライバーが鳴らせる曲と音（短い効果音や声が多数）で、サウンドドライバーには名前が無いので、名前は番号です。Super 32X のスペースハリアーは、一覧では別のゲームです。

Daytona USA（Model 2）のサウンドボードは、Model 1 のサウンドボードです（Ver 1.007.00 を参照）。Virtua Fighter 2（Model 2A）と Rail Chase 2（Model 2B）のサウンドボードは、68000 に YMF292-F（SCSP。32ボイスと DSP）を載せたものです。Model 1 と同じく、Chipestra は、ボードのプログラムをそのまま動かし、ゲームのメインプロセッサーが送る MIDI メッセージ（1トラックにつき1メッセージ）を与えるので、メインプロセッサーは要りません。使う ROM は、ゲームの ROM セット（MAME の名前では daytona.zip、vf2.zip、rchase2.zip）のファイルで、ROM Root の中から、ファイル名と CRC-32 で見つけます。メインプロセッサーのプログラム、映像の ROM、I/O ボードの ROM は使いません。ゲームのサウンドドライバーには名前が無いので、トラックの名前は番号です。

- 再生中にサウンドエンジンでエラーが続いたとき、無音のままにせず、再生を止めてメッセージを出すようにしました。エラーの内容は、ログファイル `%LOCALAPPDATA%\Chipestra\logs\native.log` にも残ります。
- 一部の基板で、曲を選び直したり、マシンをリセットしたりしたあとに無音になることがある不具合を直しました。
- Super 32X の PWM のチャンネル名を「PWM Left」「PWM Right」にしました。
- 曲を選んでから音が出るまでの遅れを直しました（バーチャファイター、バーチャレーシング）。
- チャンネルごとの音のタイミングが、ごくわずかにずれることがある不具合を直しました（多くの作品）。
- Gyruss の音が、ところどころ途切れる不具合を直しました。

#### Ver 1.010.00

| システム | 確認したタイトル |
|---|---|
| Sega Model 3 | Virtua Fighter 3（バーチャファイター3）、Scud Race（スカッドレース）、Sega Rally 2（セガラリー2）、Daytona USA 2（デイトナUSA2）: サウンドボードの BGM と効果音 |

Model 3 のサウンドボードは、68000 に YMF292-F（SCSP）を2つ載せたものです。Scud Race、Sega Rally 2、Daytona USA 2 には、BGM を MPEG オーディオ（レイヤー2）で鳴らすデジタルサウンドボードもあります（Scud Race は Z80 のボード、ほかの2つは 68000 のボード）。Model 1、Model 2 と同じく、Chipestra は、ボードのプログラムをそのまま動かし、ゲームのメインプロセッサーが送る MIDI メッセージ（1トラックにつき1メッセージ）を与えるので、メインプロセッサーは要りません。使う ROM は、ゲームの ROM セット（MAME の名前では vf3.zip、scud.zip、srally2.zip、daytona2.zip）のファイルで、ROM Root の中から、ファイル名と CRC-32 で見つけます。メインプロセッサーのプログラム、映像の ROM、ほかのボードの ROM は使いません。Virtua Fighter 3、Scud Race、Daytona USA 2 のトラックの一覧は、ゲームのプログラムにあるサウンドテストの一覧から作りました。Sega Rally 2 は、曲の14本と、コードを試して見つけた効果音です（名前は番号です）。デジタルサウンドボードの MPEG の音楽は、MAME の出力とは比べていません。

- チャンネルの欄を細くし、68ch の基板（デジタルサウンドボードのある Model 3）まで、スクロール無しで1画面（最大化した幅1920ドットのウィンドウ・倍率100%）に収まるようにしました。収まらない分は、ホイール・Shift＋ホイール・チルトで横にスクロールできます。
- XML の書式マニュアルの日本語版（[docs/xml-format.ja.md](docs/xml-format.ja.md)）を追加しました。
- ほかのプログラムでパソコンが忙しくなっても、再生中の音が途切れにくくなりました。
- Model 3（Scud Race）の MPEG の曲で、ループの直前の音がわずかに欠ける不具合を直しました。

#### Ver 1.011.00

- 曲の進み方が、元のゲームからわずかにずれていく不具合を直しました（Model 1）。
- 68000 の命令の時間を公式の資料に合わせ、曲の進み方がより正確になりました（Model 2、Model 3）。
- ALL RESET を押すと、セガのデジタルサウンドボード（Model 3）の MPEG のチャンネルと 32X の PWM のチャンネルの PAN が、左右ではなく中央になる不具合を直しました。
- Gradius の基板の `machine` の名前を `KONAMI_GX400`（`variant` は `GX400_BASE`）に変えました。古い名前（`KONAMI_GRADIUS_BUBBLESYSTEM`）を書いた XML は読み込めないので、書き直す必要があります。
- 共有モードの形式が 16・24・32bit 整数（拡張形式を含む）のオーディオ機器でも使えるようにしました。以前は、32bit 浮動小数点と、拡張でない16bit だけを受け付けていました。
- `chipestra_native.dll` のファイルのプロパティに、版の番号と製品名を入れました。
- ライブラリの SEARCH の欄を外しました。

#### Ver 1.012.00

| システム | 確認したタイトル |
|---|---|
| ナムコ パックランドのハードウェア | パックランド（Pac-Land） |
| ナムコ スカイキッドのハードウェア | ドラゴンバスター（Dragon Buster） |
| ナムコ バラデュークのハードウェア | メトロクロス（Metro-Cross） |
| ナムコ マッピーのハードウェア | マッピー（Mappy）、ドルアーガの塔（The Tower of Druaga）、グロブダー（Grobda） |
| ナムコ リブルラブルのハードウェア | リブルラブル（Libble Rabble）、トイポップ（Toypop） |
| ナムコ ギャプラスのハードウェア | ギャプラス（Gaplus） |
| ナムコ ディグダグのハードウェア | ディグダグ（Dig Dug） |
| ナムコ ゼビウスのハードウェア | ゼビウス（Xevious） |
| ナムコ ボスコニアンのハードウェア | ボスコニアン（Bosconian） |
| ナムコ パックマンのハードウェア | パックマン（Pac-Man） |
| ナムコ ラリーXのハードウェア | ニューラリーX（New Rally-X） |
| ナムコ ポールポジションのハードウェア | ポールポジション（Pole Position）、ポールポジションII（Pole Position II） |

パックランド、スカイキッド（ドラゴンバスター）、バラデューク（メトロクロス）の3つの基板は、BGM と効果音を自分で鳴らすサウンドプロセッサー（CUS60 のプログラムを持つ HD63701 と、モノラルの CUS30 音源）を持ち、ゲームのメインプロセッサーは要求のフラグを立てるだけです。Chipestra は、サウンドプロセッサーのプログラムをそのまま動かし、トラックごとに要求のフラグを立てるので、メインプロセッサーは要りません。使う ROM は、ゲームの ROM セット（MAME の名前では pacland.zip、drgnbstr.zip、metrocrs.zip）のファイルです。トラックの一覧は、音が出る要求番号のすべてです（名前は番号で、[SFX] が付いたものは短い音です）。ゲームのデモでメインプロセッサーが書き込む値を再現して MAME の出力と比べ、音量は、パックランドとドラゴンバスターが約2%以内、メトロクロスはほとんどの秒で約4%以内で合っています。ゲームが演奏中に要求し続ける長い曲は、鳴り終わると最初からやり直すようにしてあります。

マッピーの基板は、15XX 音源（8ボイス、モノラル）を鳴らす2つ目の6809をサウンドプロセッサーに持ち、共有 RAM の要求のバイトを見て BGM を自分で鳴らします。Chipestra はそのプログラムをそのまま動かし、トラックごとに要求のバイトを書きます。使う ROM は、mappy.zip と mappyj.zip（マッピー、日本版）、todruaga.zip、grobda.zip のファイルです。トラックの名前は番号（要求の位置）です。デモの最初の55秒で、サウンドプロセッサーが音源へ書き込む値は2作品とも MAME と完全に一致し、音量は約5%以内で合っています。グロブダー（スーパーパックマンの基板）は7曲と13個の効果音を鳴らし、デモの最初の40秒の書き込みは MAME と完全に一致します。トイポップ、リブルラブル、ギャプラスは、同じ音源を、それぞれのサウンドプログラムで鳴らします（使う ROM は toypop.zip、liblrabl.zip、gaplus.zip のファイル）。トラックは、音が出る要求の位置のすべてで、デモの最初の44秒（トイポップ）、70秒（リブルラブル）、13秒（ギャプラス）で、サウンドプロセッサーが音源へ書き込む値は MAME と完全に一致しています。ギャプラスのサンプリングの効果音は、ROM セットに無いサンプルのファイルを使うので、鳴らしません。ディグダグは、基板の3つ目の Z80 でサウンドプログラムを動かし、ゲームが出す要求をそのまま鳴らします。サウンドプロセッサーが3ボイスの音源へ書き込む値は、デモの最初の11秒で MAME と完全に一致しています。この基板の音のハードウェアはこの音源だけなので、ゲームが出す音はすべて鳴ります。ゼビウスは同じ基板の設計で、15個の音を鳴らします（使う ROM は xevious.zip のファイル、トラックの名前はゲームのサウンドテストの番号です）。サウンドプロセッサーが音源へ書き込む値は、ゲームのデモとプレイの最初の15秒で MAME と完全に一致しています。54XX チップのノイズ（爆発音）も鳴らします。チップのマスク ROM を本物と同じように動かし、ゲームがチップへ送る3つのバイト列（本物のゲームから記録したもの）をトラックにしています。録音との比較では、ノイズの音量は本物より約1 dB 大きくなっています。ボスコニアンは同じ基板の設計に、カスタムチップを2つ足したものです: 54XX（ノイズ）と 52XX（音声チップ。音声 ROM には5つの声があります）。サウンドプログラムの音のうち音が出る13個と、ノイズ3個、声5個を鳴らします。本物のゲームの62秒の録音（効果音、ノイズ、音声をあわせたもの）との比較で、音量は約1 dB 以内（どの1秒も3 dB 以内）で合い、サウンドプログラムが音源へ書き込む値は一致し、最初の声の波形は本物と同じです。トラックの名前は番号です（ゲームに名前が無いため）。

パックマンとニューラリーXの基板には、サウンドプロセッサーがありません。3ボイスの音源は、ゲーム自身の Z80 が直接鳴らします。そこで Chipestra はゲームのプログラムを動かし、ゲームのサウンドのルーチンが見る RAM のバイト（ゲーム自身の音の変数）を書いて、曲を始めます。この2作品にはサウンドテストがないので、トラックの名前は書くバイトとビットで付けています（長い曲は「Music」か「Tune」、短い音は [SFX]）。曲の一覧は、ビットを1つずつ立てて鳴らすことと、MAME でゲームを動かして記録することで求めました。要求のあとに音源へ書き込む値は、MAME と比べました。ニューラリーXは、長い区間で一致します（1つの効果音は1500回の書き込みがすべて一致）。パックマンは、4つの要求の最初の2500回の書き込みがすべて、2.8 ミリ秒の一定のずれで一致し、効果音1つの音量は MAME と1%以内で合います。ニューラリーXの音は、基板の上のパワーアンプを通ります。そのゲインと 4.4 kHz のローパスは、MAME が模擬する回路から求めたもので、音量は MAME の録音とは比べていません。ニューラリーXの爆発音（音源ではなく、基板の上のノイズの回路）は鳴らしません。使う ROM は puckman.zip と nrallyx.zip のファイルです。

ポールポジションの基板は、パックマンの基板と同じ構成ですが、ゲームの Z80 の周りに多くの部品があります。06XX（バスのコントローラー）、それぞれ自分のマスク ROM を動かす4つの富士通 MB88xx マイクロコントローラー（51XX、52XX、53XX、54XX）、8ボイスの波形音源、エンジン音の回路、54XX（ノイズ）と 52XX（声）の後ろのフィルターです。Chipestra は、ゲームの Z80 のプログラムと4つのマイクロコントローラーの ROM を動かし、ゲーム自身の音の変数を書いて曲を始めます。このゲームにサウンドテストはないので、トラックの名前は書く変数で付けています: 波形音源の効果音16個（W00〜W15）、54XX のワンショット音1個（N1）、54XX の連続音15個（C01〜C15。ゲームのノイズの設定の段階）、声3個（V1〜V3）、エンジンの高さ4つ（E0〜E3）です。要求のあとの波形音源・06XX の窓・エンジンのラッチへの書き込みは、MAME と比べました。効果音1つ、ワンショット音、声1つについて、最初の600回の書き込みが値も順序も一致し、間隔は MAME と 0.6 ミリ秒以内で合います。54XX のワンショット音と 52XX の声の音量は MAME と合います。54XX は、マイクロコントローラーの約11000命令のあとで割り込みの位相がずれるため、統計的な一致です。エンジン音の音量は MAME の録音とは比べていません。ポールポジションは polepos.zip、ポールポジションIIは polepos2.zip のファイルを使い、マイクロコントローラーの ROM は namco51〜namco54 のセットのものです。

- ゲームを素早く切り替えると、出力の待ち行列が増え続けて遅れが大きくなり、あふれることがある不具合を直しました。
- ニューラリーX: チャレンジングステージの曲、車のエンジン音入りのトラック（ラウンドの曲とエンジン）を足し、チャレンジングステージ開始の曲を直しました。音源への書き込みは元のゲームと一致します。
- グロブダー: サウンドテストの 0C（しゃべる音）を足しました。
- ナムコの全作品に、基板を無音にする Music Stop のトラックを足し、曲は既定でループするようにして、自分で鳴り終わる曲だけをループしない曲にしました（ポールポジションの名前入力の曲は、ゲームが止めるまで鳴り続けます）。
- 要求に XML の属性 `hold_frames`（指定したフレーム数のあとで要求を終える）を足しました。パックマンのコーヒーブレイクの曲は、2回分（640 フレーム）鳴らして、曲の切れ目で止まります。
- パックマン、ニューラリーX、ディグダグ、ゼビウス、ボスコニアン、ポールポジションの音源の表示を「WSG (TTL)」にしました（標準ロジックと PROM でできていて型番がありません）。マッピー系の音源は「15XX」のままです。
- 前の再生の音が、次の再生の始まりに少し混ざる不具合を直しました。
- Z80 の命令 RLCA がキャリーフラグを違うビットから作っていた不具合（これを使うダライアスのサウンドプログラムの音が変わります）と、ノンマスカブル割り込みが保存してある割り込み許可の状態（IFF2）まで上書きしていた不具合（MAME は上書きしません）を直しました。

#### Ver 1.013.00

| システム | 確認したタイトル |
|---|---|
| ナムコ NB-1 のハードウェア | ネビュラスレイ（Nebulas Ray）、アウトフォクシーズ（The Outfoxies）、マッハブレイカーズ（Mach Breakers） |
| ナムコ System 11 のハードウェア | 鉄拳（Tekken）、ソウルエッジ（Soul Edge） |
| ナムコ System 22 のハードウェア | リッジレーサー（Ridge Racer）、リッジレーサー2（Ridge Racer 2）、レイブレーサー（Rave Racer） |
| ナムコ NA-1 のハードウェア | ニューマンアスレチックス（Numan Athletics）、F/A |
| ナムコ システム86 | 源平討魔伝（Genpei Toma Den）、ローリングサンダー（Rolling Thunder） |
| ナムコ サンダーセプターのハードウェア | サンダーセプター（Thunder Ceptor）、サンダーセプターII（Thunder Ceptor II） |
| ナムコ システム2のハードウェア | ファイナルラップ（Final Lap）、オーダイン（Ordyne）、ワルキューレの伝説（Valkyrie no Densetsu）、ダートフォックス（Dirt Fox）、メタルホーク（Metal Hawk） |
| ナムコ システム21のハードウェア | スターブレード（Starblade）、ウイニングラン（Winning Run）、ウイニングラン 鈴鹿グランプリ（Winning Run Suzuka Grand Prix） |
| ナムコ システム1のハードウェア | 妖怪道中記（Youkai Douchuuki）、パックマニア（Pac-Mania、日本版と US 版） |

NB-1 の基板には、C352（32 ボイスの PCM）を自分で鳴らす三菱 M37702 のサウンドプロセッサー（ナムコの C75、16 KB の専用プログラム ROM を持つ）があり、ゲームのメインプロセッサーは共有 RAM に要求番号を書くだけです。Chipestra は M37702 と C352（新規）をエミュレートし、要求を書きます。曲名はゲーム自身の名前が分からないため番号で、音が出る要求番号をすべて載せています（ほかの要求と同じ音になるだけの要求は載せていません）。そのため短い効果音も多く含まれます。ネビュラスレイでは、要求のあとの最初の C352 への書き込みを、MAME で動かした元のゲームの書き込みと比べて確かめました。C75 の ROM は namcoc75.zip、音とサンプルの ROM は日本版のセット（MAME の名前では nebulrayj、outfxiesj、machbrkrj）に加えて親のセット（nebulray.zip、outfxies.zip、machbrkr.zip）にあります。
ナムコ System 11 と System 22 も同じ種類のサウンド基板です。C352 を自分で鳴らす M37702 のサウンドプロセッサー（System 11 は C76、System 22 は C74。どちらも 16 KB の専用プログラム ROM を持つ）が、メインプロセッサーから共有 RAM を通して要求番号を受け取ります。曲名はゲーム自身の名前が分からないため番号で、音が出る要求番号をすべて載せています。そのため短い効果音も多く含まれます。鉄拳、ソウルエッジ、リッジレーサーでは、要求のあとの最初の C352 への書き込みを、MAME で動かした元のゲームの書き込みと比べて確かめました。System 22 はサウンドプログラムの起動に約 3 秒かかるため、ゲームを読み込んで最初に鳴るまで少し遅れます。C76 と C74 の ROM は namcoc76.zip と namcoc74.zip、音とサンプルの ROM は日本版のセット（MAME の名前では tekkenjb、souledgeja、ridgeracj、ridgera2j、raveracej）に加えて親のセット（tekken.zip、souledge.zip、ridgerac.zip、ridgera2.zip、raverace.zip）にあります。
NA-1 の基板には、C219（16 ボイスの PCM、サンプルを共有の作業 RAM から読む）を自分で鳴らす三菱 M37702 のサウンドプロセッサー（ナムコの C69 または C70 の内蔵プログラム）があり、サウンドのプログラムを読み込んで要求を送るのはゲーム自身の 68000 のプログラムです。Chipestra はゲーム自身のサウンドテストと同じ手順で曲を鳴らします。ゲームを起動し、サービススイッチと決まったボタンの操作でサウンドテストを開き、番号を選んで再生します。曲名はサウンドテストの番号です（ゲームは曲名を表示しません）。音が出る番号をすべて載せているので、短い効果音も含まれます。C219 への書き込みは、ニューマンアスレチックスと F/A について、MAME で動かした元のゲームの書き込みと比べて確かめました。C69 と C70 のプログラムは namcoc69.zip と namcoc70.zip、ゲームの ROM は numanathj.zip と fa.zip にあります。
システム86の基板には、HD63701（CUS60 のプログラムと 32 KB の補助プログラム ROM）が YM2151 と CUS30 を自分で鳴らすサウンドプロセッサーがあります。メインプロセッサーは CUS30 の共有 RAM に要求を置くだけです（曲はメールボックス、効果音は要求フラグ）。声と効果音は、8 ビットのサンプルプレーヤーとして使われる 2 つ目の HD63701 が鳴らします。Chipestra はこれを直接再生し、トラック一覧では `[PCM]` のサンプルです。曲と効果音の題名は、ゲーム自身の名前が分からないため番号です。ROM セットは `genpeitd` と `rthunder` です。アーケード版のローリングサンダーの XML のファイル名は、NES 版に `rthunder.xml` があるため `rthunder_arcade.xml` です。
サンダーセプターの基板には、HD63701（CUS60 のプログラムと 16 KB の補助プログラム ROM）が CUS30 を自分で鳴らし、メインプロセッサーが CUS30 の共有 RAM に置く要求を 2 つの R65C02 プロセッサーに渡すサウンドプロセッサーがあります。1 つ目が YM2151 を、2 つ目が 8 ビットの DAC でサンプル（声と効果音）を鳴らします。Chipestra は 3 つのプロセッサーをすべてエミュレートします（R65C02 は新規です）。曲と効果音の題名は、ゲーム自身の名前が分からないため番号です。曲はゲームのサウンドテストの順に並べ、そのあとに、鳴るそのほかの要求を並べています。ROM セットは `tceptor` と `tceptor2` です。2 つ目の要求のポートを使うトラックもあります。ゲームの音声シーケンスのポートは、まだ鳴らしていません。
システム2の基板には、YM2151 と C140（24 ボイスの PCM）を鳴らす 6809 のサウンドプロセッサーがあり、メインプロセッサーからの要求をデュアルポート RAM で受け取ります。Chipestra は 6809、YM2151、C140（新規）をエミュレートし、メインプロセッサーが書く要求を書きます。曲名はゲーム自身の名前が分からないため番号で、音が出る要求だけを載せています（YM2151 と C140 が鳴らす曲と、C140 が鳴らす効果音。曲の多くは、XML で `type="sfx"` と書く 2 つ目の要求の枠で要求します。ほかの要求と同じ音になるだけの要求は載せていません）。メインプロセッサーがパラメーターで駆動するエンジン音などの連続する音は鳴らしません。ROM は MAME の finallapjc、ordynej、valkyrie、dirtfoxj、metlhawkj（日本版）で、親セット（finallap、ordyne、metlhawk）のサウンド ROM を読みます。
システム21の基板のサウンド基板はシステム2と同じです（6809、YM2151、C140。サンプル ROM の配線だけが違います）。曲名は番号で、音が出る要求だけを載せています。基板の音量調整（MB87077）はエミュレートしません。ウイニングラン 鈴鹿グランプリは自分のサウンド ROM で鳴らします。レースの曲には、ゲームのメインプロセッサーが毎フレーム送る 3 つ目の要求が要るので、Chipestra が同じ書き込みをくり返します。
追加したナムコ システム1のタイトルは、ドラゴンスピリットと同じサウンドのハードウェア（YM2151、CUS30、声を鳴らす HD63701 を持つ6809のサウンドプロセッサー）です。BGM と効果音は、サウンドプログラム自身の要求番号（違う音が鳴る番号）で並べています。ゲーム自身の曲名が分からないので、題名は番号です。ROM セット `youkaidk2` と `pacmaniaj` は、親のセット（`shadowld`、`pacmania`）も ROM Root に必要です。

- ナムコのシステム86、サンダーセプター、システム2、システム21、NB-1、System 11、System 22、NA-1 のサウンド基板を足し、それに必要な CPU と音源の部品（三菱 M37702・M37710、日立 HD63701 の各版、R65C02、MC6809E、PCM チップの C140・C219・C352）を新しく作りました。
- これらの基板のナムコの曲は、既定でループします。自分で鳴り終わる曲だけをループしない曲にしました。どの作品にも、基板を無音にする Music Stop のトラックがあります。
- これらのナムコの作品には、Level matching 用の音量の補正値を、曲を測って作品ごとに付けました。
- XML: `type="sfx"` は、ナムコのシステム2、システム21、システム86、サンダーセプターのサウンドプログラムの 2 つ目の要求の枠も選びます。また、`NAMCO_NA1` はゲーム自身のサウンドテストを使って曲を鳴らします（docs/xml-format.ja.md を参照）。
- 音量とパンの変化を、チップが書いた位置で、音に合わせて反映するようにしました（これまでは音より少し早く効いていました）。これまでの版の作品も含めて、多くの作品の音がわずかに変わります。スターブレードの音の割れが直りました。
- Gyruss、Pole Position、Bosconian、Xevious で、ほかのチャンネルより数ミリ秒早く鳴っていたチャンネル（Gyruss の DAC、Pole Position の効果音のボイスとエンジン音、Bosconian と Xevious の音源）の時刻をそろえました。
- NA-1 の曲を選んでから鳴るまでの時間を、およそ半分にしました（音は変わりません）。Nebulas Ray の VOICE 42〜54、妖怪道中記の COIN を足しました。ゲーム定義 XML の `command` に 255 を超える番号（ナムコ NB-1 のみ）を書けるようになりました。Thunder Ceptor の第2ポートの曲（DAC の音）が大きすぎたのを直しました。
- ネビュラスレイが約 1.3 倍の速さで鳴っていた不具合を直しました（サウンドプロセッサーのタイマーと、メインプロセッサーの要求を処理する順番が原因です）。テンポは元のゲームと同じになります（この版のほかの M37702 の基板は変わりません）。
- サンダーセプターとサンダーセプターIIで、ゲームがネームレジストで鳴らす曲（上位10位までは 0x0C、それ以外は 0x12）が、元のゲームと同じようにループします（約 47 秒と約 51 秒）。自分でテンポを決めない曲の最初の音も、元のゲームのテンポになりました。
- XML: Music Stop の `<track>` は、この版のナムコの全作品で `type="control"` にしました。255 を超える `command` は、新しい C ABI の関数 `chipestra_send_command_wide` で渡します（既存の関数と構造体は変わらず、ABI の番号は 4 のままです）。
- ナムコの作品の曲名の一部は、別のエミュレーター（Hoot）の XML と、利用者が用意した曲名の一覧を参考にしました。

#### Ver 1.013.01

- F/A（Namco NA-1）で、曲を鳴らしている間にゲーム自身のアトラクトデモが曲や効果音の要求を書き、16〜18 秒付近で音が乱れたり、47 秒すぎや 1 分 45 秒前後でデモの音が混ざったりする不具合を直しました。曲を鳴らしている間は、ゲームのプログラムを止めるようにしました（ニューマンアスレチックスは、もともと要求を書いていませんでした）。

- F/A（Namco NA-1）で、別の曲や声へ切り替えたとき（たとえば 0x03 から 0x04 や 0x0A）、前の曲が止まりきらず、新しい音に混ざってノイズのように聞こえ、Stop してもう一度再生しても直らない不具合を直しました。次の要求の前に、前の曲を完全に止めるようにしました。

#### Ver 1.014.00

- 編集した XML ファイルを、Chipestra を再起動しないで読み直せるようにしました。設定に「XML Folder」の項目（空のときは `Chipestra.exe` の隣の `xml` フォルダ。ほかのフォルダを選ぶこともでき、選んだフォルダは覚えています）と「Reload XML」ボタンを足しました。押すと、再生を止めて、そのフォルダ（とその下のフォルダ）の XML を読み直し、ゲームの一覧を作り直します。選んでいたゲームが残っていれば、選んだままになります。エラーのあるファイルは一覧から外れ、「XML Load Errors」のメッセージにファイル名と理由が表示され（`%LOCALAPPDATA%\Chipestra` の `logs` フォルダの `xml.log` にも書かれます）、ほかのゲームは普通に読み込まれます。`docs/xml-format.ja.md` を見てください。
- 設定ウィンドウをタブ式にしました（Folders、Mega Drive、Loudness、Audio）。開いたときは Folders が表示されます。
- チャンネルメーターの外側の余白を縮め、70本のストリップが 1920 幅のウィンドウにスクロールなしで収まるようにしました。
- 一時停止中に曲を選び直したとき、前の曲の終わりが混ざらないようにしました。
- Model 2 と Model 3 の SCSP の DSP を、左右に振り分けた2本の組で出すようにしました。
- ナムコの CUS30 と 15XX の音量を、MAME の値から導いた係数にしました。
- Soul Edge の左右の定位を MAME に合わせました。
- ニューラリーX の出力ローパスの係数を直しました。
- マスター音量が 1 を超えたときは、出力を最大値でクリップするようにしました。
- 1.013.01 から32作品の補正値が変わりました。補正値は曲だけで測り、声と効果音は除きました。
- トラックごとに Level matching の補正を足せるようにしました（`<track>` の `level_gain_db`。曲を鳴らしている間、ゲームの補正値に足される減衰です）。ポールポジションとポールポジション II の効果音を下げています（`docs/xml-format.ja.md` を参照）。
- スーパー32X のスターウォーズ アーケードとバーチャファイターの PWM 効果音を、補正値の測定から除きました。
- exe と DLL の組み合わせが合わないときは、起動時にエラーで止まるようにしました。
- C352 の左チャンネルだけの位相反転を再現しました。リッジレーサーの4トラック（C40、C43、C10、C29）と、リッジレーサー2 の C53 の左右の位相が MAME に近づきます。

#### Ver 1.015.00

| システム | 確認したタイトル |
|---|---|
| Sega Model 2 | Sega Rally Championship（セガラリーチャンピオンシップ）: サウンドボードの BGM と効果音 |
| Tecmo（Sega Model 2） | Dead or Alive（デッドオアアライブ） |
| Psikyo（Sega Model 2） | Zero Gunner（ゼロガンナー） |
| Jaleco（Sega Model 2） | Super GT 24h（スーパーGT24H）、Over Rev（オーバーレブ） |
| ナムコ システム2のハードウェア | バーニングフォース（Burning Force）、ドラゴンセイバー（Dragon Saber） |

Sega Rally Championship（Model 2A）、Dead or Alive（Model 2A）、Zero Gunner（Model 2A）、Super GT 24h（Model 2B）、Over Rev（Model 2C）は、Virtua Fighter 2 と同じ SCSP のサウンドボードです（MAME の srallyc.zip、doaa.zip と doa.zip、zerogunaj.zip と zerogun.zip、sgt24h.zip、overrev.zip）。Sega Rally Championship、Dead or Alive、Over Rev の曲名は、ゲームのサウンドテストの表記です。Zero Gunner と Super GT 24h は番号です。

バーニングフォースは burnforc、ドラゴンセイバーは日本版の dsaberj を使い、サウンド ROM は親の dsaber のものを読みます。この2作品の曲名は曲の名前です。ドラゴンセイバーには、「ドラゴンスピリット II」のアレンジ曲も載せています。

- SCSP（セガ Model 2・Model 3 の音源）の DSP の誤りを2つ直しました。バーチャファイター2、バーチャファイター3 などで、残響が本来の形で鳴るようになりました。
- バーチャファイター2は、残響の誤りを直したため、Level matching を無効にすると以前の版より約10 dB 小さく聞こえます。
- バーチャファイター2、バーチャファイター3、レイルチェイス2の補正値が変わりました。
- 曲の一覧と再生中の曲の表示を「ID | TITLE」の形にしました。
- Chipestra の起動中は、ゲームごとに、選んでいた曲と曲の一覧の位置を覚えています。
- XML: `<game>` に `trim_lead` と `dc_block` の属性を足しました（[docs/xml-format.ja.md](docs/xml-format.ja.md) を参照）。

#### Ver 1.016.00

| システム | 確認したタイトル |
|---|---|
| タイトー ニンジャウォリアーズのハードウェア | ダライアスII（Darius II） |
| Taito F2 System | キャメルトライ（Cameltry）、ドンドコドン（Don Doko Don）、プリルラ（PuLiRuLa）、ガンフロンティア（Gun Frontier） |
| セガ スペースハリアーのハードウェア | ハングオン（Hang-On）、エンデューロレーサー（Enduro Racer、YM2203版） |

ダライアスII は、ニンジャウォリアーズと同じサウンドボードです（MAME の darius2.zip）。F2 System の4作品は、日本版の cameltryj、dondokodj、pulirulaj、gunfrontj を使い、サウンド ROM が入っている親の zip（cameltry、dondokod、pulirula、gunfront）も必要です。ハングオンとエンデューロレーサーは、音源に YM2203 を使う版で、サウンドボードはスペースハリアーと同じです（hangon.zip、および enduror1.zip と enduror.zip）。

- Dead or Alive（Tecmo）、Zero Gunner（Psikyo）、Super GT 24h と Over Rev（Jaleco）のメーカーの表記を直しました。ゲーム一覧では、Sega ではなく、それぞれの会社の下に表示されます。
- ゲーム一覧のアーケードのゲームは、そのゲームのメーカー（XML の `<game manufacturer>`）の下に並びます。書かれていなければ、基板のメーカーの下です。

#### Ver 1.017.00

| システム | 確認したタイトル |
|---|---|
| セガ アウトランのハードウェア | スーパーハングオン（Super Hang-On）、ターボアウトラン（Turbo OutRun） |
| セガ Y-Board | G-LOC、ギャラクシーフォースII（Galaxy Force II）、パワードリフト（Power Drift）、レイルチェイス（Rail Chase）、ストライクファイター（Strike Fighter） |

これらのゲームのサウンドボードは、Z80 に YM2151 と SegaPCM の音源を載せたものです。Chipestra は、ボードのプログラムをそのまま動かし、ゲームのメインプロセッサーが送るサウンドコマンドを与えます。ROM のファイルは、MAME の shangon.zip、toutrun.zip、gloc.zip、gforce2.zip、pdrift.zip、rchase.zip、strkfgtr.zip に入っているものを使います（日本版として一覧に出る作品も、サウンド ROM はこれらの親セットの zip にあります）。スーパーハングオンとターボアウトランのエンジン音は、メインプロセッサーがゲームの進行に合わせて作る音なので、鳴らしません。

#### Ver 1.021.00

| システム | 確認したタイトル |
|---|---|
| セガ X-Board | スーパーモナコGP（Super Monaco GP） |
| セガ アウトランのハードウェア | エンデューロレーサー（Enduro Racer、YM2151版） |
| タイトー Air System | エアーインフェルノ（Air Inferno）、トップランディング（Top Landing） |
| タイトー B System | ラスタンサーガII（Rastan Saga II） |
| タイトー H System | サイバリオン（Syvalion） |
| タイトー L System | レイメイズ（Raimais） |
| タイトー オペレーションサンダーボルトのハードウェア | オペレーションサンダーボルト（Operation Thunderbolt） |
| タイトー Z System | チェイスH.Q.（Chase H.Q.）、コンチネンタルサーカス（Continental Circus）、ナイトストライカー（Night Striker） |
| SNK ネオジオ | 龍虎の拳（Art of Fighting）、餓狼伝説（Fatal Fury）、ザ・キング・オブ・ファイターズ'94、メタルスラッグ（Metal Slug）、サムライスピリッツ（Samurai Shodown）、ティンクルスタースプライツ（Twinkle Star Sprites）、ギャラクシーファイト（Galaxy Fight） |
| Psikyo ガンバードのハードウェア | ストライカーズ1945（Strikers 1945） |
| Video System エアロファイターズのハードウェア | ソニックウイングス（Sonic Wings） |
| Capcom CPS-1 | フォゴットンワールド（Forgotten Worlds）、大魔界村（Ghouls'n Ghosts）、ストリートファイターII（Street Fighter II）、ストライダー飛竜（Strider）、ストリートファイターZERO（Street Fighter Alpha、CPS チェンジャー版） |
| ジャレコ メガシステム1 | プラスアルファ（Plus Alpha）、ロッドランド（Rod-Land） |
| Capcom 1942 の基板 | 1942 |
| Capcom YM2203 の基板 | 1943 ミッドウェイ海戦（1943）、1943改 ミッドウェイ海戦（1943 Kai）、アレスの翼（Legendary Wings）、セクションZ（Section Z） |
| Capcom Bionic Commando の基板 | トップシークレット（Bionic Commando） |
| Konami Time Pilot の基板 | タイムパイロット（Time Pilot） |

タイトーの各ボードは Z80 と YM2610 を載せていて、Chipestra はサウンドボードのプログラムをそのまま動かします。ROM のファイルは、MAME の ainferno.zip、topland.zip、nastar.zip、syvalion.zip、raimais.zip、othunder.zip、chasehqj.zip、contcirc.zip、nightstr.zip に入っているものを使います（日本版として一覧に出る作品も、サウンド ROM はこれらの親セットの zip にあります。チェイスH.Q. だけは、日本版のサウンド ROM が chasehqj.zip に入っています）。Z System の実機には前と後ろのスピーカーがありますが、Chipestra は左右の2つの出力にまとめて鳴らします。スーパーモナコGP（smgp.zip）は、後ろのスピーカー用の2枚目のサウンドボードも鳴らします。エンデューロレーサーは、音源に YM2151 を使う版（enduror.zip）も選べるようになりました。レイメイズとチェイスH.Q. は、声（[Voice]）も一覧にあります。

これらのボードは Z80（または互換の CPU）と YM2610 を載せていて、Chipestra はサウンドボードのプログラムをそのまま動かします。ネオジオのゲームは、MAME の aof.zip、fatfury1.zip、kof94.zip、mslug.zip、samsho.zip、twinspri.zip、galaxyfg.zip を使います。ストライカーズ1945は日本版の s1945nj を使い、サウンド ROM は親のものを読みます（s1945nj.zip と s1945.zip）。ソニックウイングスは sonicwi.zip と aerofgt.zip を使います。

CPS-1 は Z80 と YM2151、OKI M6295 を、メガシステム1は 68000 と YM2151、OKI M6295 を2個載せていて、Chipestra はサウンドボードのプログラムをそのまま動かします。ROM のファイルは、MAME の forgottn.zip、ghouls.zip、sf2.zip、striderjr.zip と strider.zip、sfzch.zip、plusalph.zip、rodlandj.zip と rodland.zip に入っているものを使います。

1942 とタイムパイロットは Z80 と AY-3-8910 を2個、YM2203 の基板は Z80 と YM2203 を2個、トップシークレットは Z80 と YM2151 を載せていて、Chipestra はサウンドボードのプログラムをそのまま動かします。ROM のファイルは、MAME の 1942.zip、1943j.zip と 1943.zip、1943kai.zip、lwingsj.zip と lwings.zip、sectionza.zip と sectionz.zip、topsecrt2.zip と bionicc.zip、timeplt.zip に入っているものを使います（ここに挙げた日本版は、親のセットの zip が要る場合があります）。

- XML: ネオジオのゲーム向けに `<driver boot_commands>` の属性を足しました。ゲームのメインプログラムが最初の曲の前にサウンドプログラムへ送るコマンドを書きます（[docs/xml-format.ja.md](docs/xml-format.ja.md) を参照）。
- [docs/xml-format.ja.md](docs/xml-format.ja.md) に、これまでの版で足したボードも載せました。

### 機能

- チャンネルごとのレベルメーター、パン、ミュート、ソロ
- マスター音量とレベルメーター
- ゲームごとの音量をそろえる設定（Level matching。既定は Off）
- メガドライブの音に、本体のアナログ出力段のローパスフィルタを掛ける設定（Off、Model 1、Model 2）
- 出力サンプルレートの選択（既定は自動。共有モードでは、Windows のサウンド設定が優先されます）
- WASAPI 共有モードでの出力
- 自然に終わる曲は、終わると自動で停止
- ゲームと曲の一覧は XML ファイルで定義されているため、ご自身で追加や修正ができます（英語版は [docs/xml-format.md](docs/xml-format.md)、日本語版は [docs/xml-format.ja.md](docs/xml-format.ja.md) を参照）

### 必要なもの

- Windows 11（64bit）。Windows 11 でのみ動作を確認しています。
- .NET 10 Desktop Runtime（x64）。[Microsoft のサイト](https://dotnet.microsoft.com/download/dotnet/10.0) から入手できます。入っていない場合は、Chipestra の起動時に、Windows がダウンロード先の案内を表示します。
- 再生したいゲームの ROM ファイル。Chipestra には、ROM、BIOS イメージ、その他のゲームデータは一切含まれていません。ご自身で用意し、そのフォルダを Chipestra に指定してください（Settings > ROM Root）。NES は .nes のイメージ、ファミコン ディスクシステムは .fds のディスクイメージ（BIOS は要りません）、メガドライブはカートリッジのイメージ（SpaceHarrier2.smd、SpaceHarrier2.bin、SpaceHarrier2.md のいずれか。並びは中身から判定します）を SpaceHarrier2.zip に入れたものを使います（Sorcerian も同様に、Sorcerian.smd、Sorcerian.bin、Sorcerian.md のいずれかを Sorcerian.zip に入れます。Time Trax は TimeTrax.bin、TimeTrax.md、TimeTrax.smd のいずれかです。Sonic は SonicTheHedgehog.smd、SonicTheHedgehog.bin、SonicTheHedgehog.md のいずれかを SonicTheHedgehog.zip に入れます。Battle Mania、Battle Mania Daiginjou、Gauntlet IV、Phantasy Star IV、Star Cruiser も同様に、.smd、.bin、.md のいずれかを、同じ名前の .zip（BattleMania、battleManiaDaiginjyo、GauntletIV、"Phantasy Star The end of the millennium"、StarCruiser）に入れます）。Super 32X のカートリッジのイメージ（.32x、.bin、.md）も同じ方法で、.zip の中から CRC-32 で、どんな名前でも見つけます。Lagrange Point だけは、VRC7 音源の音色の表を収めた ROM セット ds1001（ds1001.zip）も必要です。
- NES、ファミコン ディスクシステム、メガドライブのファイル名や、それを入れた .zip の名前は、上の名前と同じでなくても構いません（たとえば「Space Harrier II (Japan, USA).md」をどんな名前の .zip に入れてもよい）。期待する名前のファイルが無いときは、ROM Root の下の .zip の中から CRC-32 でファイルを探します（Super Magic Drive 形式のメガドライブのファイルは、サイズで探します）。この方法で見つかったファイルは、候補が 1 つだけのときにだけ使い、どのファイルを使ったかをウィンドウに表示します。.zip に入っていないファイルは、名前だけで探します。

### ダウンロードと起動

1. このリポジトリの Releases のページから、Chipestra-<バージョン>.zip をダウンロードします（<バージョン> はリリースのバージョン番号で、たとえば 1.013.00 です）。
2. 展開すると、Chipestra-<バージョン> というフォルダができます。
3. そのフォルダの Chipestra.exe を起動します。
4. Settings を開き、ROM Root に、ROM ファイルのあるフォルダを指定します。サブフォルダの中も探します。

実行ファイルにはコード署名がないため、初回の起動で、Windows SmartScreen の警告が出ることがあります（「詳細情報」→「実行」）。

設定は %LOCALAPPDATA%\Chipestra\settings.json に保存されます。Chipestra を削除するときは、展開したフォルダと、%LOCALAPPDATA%\Chipestra フォルダを削除してください。

### ソースからのビルド

ツール（このプロジェクトは、次の環境でビルドと動作確認をしています）:

- Windows 11（64bit）と PowerShell 7 以降
- Visual Studio 2026（18.x）。ワークロード「C++ によるデスクトップ開発」と「.NET デスクトップ開発」、およびコンポーネント「vcpkg パッケージ マネージャー」
- .NET SDK 10（プロジェクトは net10.0 / net10.0-windows が対象。10.0.401 でビルド）
- CMake 3.24 以降（PATH に通す。CMakeLists.txt の要求は 3.24。4.4.2 でビルド）
- vcpkg: Native のビルドは vcpkg のマニフェストモードを使います（src/Chipestra.Native/vcpkg.json に libsoxr が書かれ、ベースラインで版が固定されています）。ビルド用のスクリプトは、Visual Studio に同梱の vcpkg、または VCPKG_ROOT が指す vcpkg を使います。libsoxr は、最初の構成（configure）のときにダウンロードしてビルドされるため、そのときはインターネット接続が必要です。

すべてのビルドとテスト（Release、x64）は、リポジトリの直下で、PowerShell から次のコマンドを実行します:

    .\tools\verify.ps1

Native ライブラリを CMake でビルドし、Native のテストを実行し、Chipestra.slnx を dotnet でビルドし、マネージドのテストを実行し、ビルド出力の整合を確認します。最後の確認は、作業ツリーにコミットされていないファイルや未追跡のファイルがあると失敗します。アプリケーションは src\Chipestra.App\bin\Release\net10.0-windows\Chipestra.exe にできます。

配布用のパッケージを作るには（先に verify.ps1 を実行します）:

    .\tools\package-release.ps1 -Zip

dist\Chipestra-<バージョン>\ と dist\Chipestra-<バージョン>.zip ができます（バージョンは version.props から決まります）。

ROM を使うテストは任意です。ROM ファイルのあるフォルダを、verify.ps1 を実行する前に、環境変数 CHIPESTRA_ROM_ROOT に設定してください。設定しない場合、それらのテストはスキップされます。

### 貢献とサポート

不具合の報告は、歓迎します。コードの貢献は、当面、受け付けていません。

ROM の入手方法は、質問しないでください。Chipestra は ROM を提供せず、入手方法の質問にも、お答えしません。

### ライセンス

Chipestra はフリーソフトウェアで、GNU General Public License バージョン 2、または（お好みで）それ以降のバージョンのもとで公開されています。[LICENSE](LICENSE) をご覧ください。

サードパーティのコードとライブラリは [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) に、ライセンス全文は [licenses/](licenses/) フォルダにあります。同梱している libsoxr ライブラリ（soxr.dll）のソースコードは、Releases のページで、別のファイルとして提供しています。

Copyright (C) 2026 Tom Water Hill

### 謝辞

Chipestra の CPU とサウンドチップの実装は、多くの開発者の仕事、特に MAME プロジェクトを参考に、移植・適応したものです。著作権者の一覧は [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) をご覧ください。

### 免責

Chipestra は独立したプロジェクトで、MAME プロジェクトやゲームの発売元とは関係がなく、承認も受けていません。ゲームのタイトルと商標は、それぞれの所有者に帰属します。
