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

Version: Ver 1.011.00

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

1. Download Chipestra-1.004.00.zip from the Releases page of this repository.
2. Extract it. You get a folder named Chipestra-1.004.00.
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

バージョン: Ver 1.011.00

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

1. このリポジトリの Releases のページから、Chipestra-1.004.00.zip をダウンロードします。
2. 展開すると、Chipestra-1.004.00 というフォルダができます。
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
