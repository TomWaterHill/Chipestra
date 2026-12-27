# Chipestra and Third-Party License Notices

## Chipestra

Copyright (C) 2026 Tom Water Hill

Chipestra is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later version.

Chipestra is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

Chipestra is licensed under GPL-2.0-or-later (the GNU General Public License version 2, or, at your option, any later version). The full text of the GPL-2.0 is in the bundled LICENSE file.

## External code and libraries

The following external code and libraries are used by Chipestra. The full texts of the BSD-3-Clause, MIT, LGPL-2.1 and FFTPACK licenses are in the bundled licenses/ folder (BSD-3-Clause.txt, MIT.txt, LGPL-2.1.txt, FFTPACK.txt). The full text of the GPL-2.0 is in LICENSE. The full texts are not repeated in this document.

### CPUs and sound chips derived from MAME

All of the following come from MAME (https://github.com/mamedev/mame), tag mame0289. "Original implementation" for each item gives the path inside that repository. Each item was ported and adapted for Chipestra from the original implementation. All are licensed under BSD-3-Clause (as stated in the license: line at the top of each file). The full text of BSD-3-Clause is in licenses/BSD-3-Clause.txt.

#### Z80
- Copyright holders (as listed in the original files): Juergen Buchmueller (z80.cpp, z80.h). Juergen Buchmueller, Andrei I. Holub (z80.lst)
- Original implementation (path in mame0289): src/devices/cpu/z80/z80.cpp, z80.h, z80.lst

#### 68000
- Copyright holders (as listed in the original files): Karl Stenerud (m68kcpu.cpp, m68kcpu.h, m68kmusashi.h; the text of these files contains "MUSASHI … Copyright Karl Stenerud"). Olivier Galibert (m68000.h)
- Original implementation (path in mame0289): src/devices/cpu/m68000/m68kcpu.cpp, m68kcpu.h, m68kmusashi.h, m68000.h

#### MC6809E
- Copyright holders (as listed in the original files): Nathan Woods (m6809.cpp, m6809.h, m6809inl.h, m6809.lst; the text of these files contains "Copyright John Butler"). Olivier Galibert (m6809make.py)
- Original implementation (path in mame0289): src/devices/cpu/m6809/m6809.cpp, m6809.h, m6809inl.h, m6809.lst, m6809make.py

#### M37702 (Mitsubishi M37700 family, the Namco C69, C70, C74, C75 and C76 sound CPUs)
- Copyright holders (as listed in the original files): R. Belmont, Karl Stenerud
- Original implementation (path in mame0289): src/devices/cpu/m37710/m37710.cpp, m37710.h, m37710cm.h, m37710il.h, m37710op.h, m37710o0.cpp, m37710o1.cpp, m37710o2.cpp, m37710o3.cpp

#### C352 (Namco PCM)
- Copyright holders (as listed in the original files): R. Belmont, superctr
- Original implementation (path in mame0289): src/devices/sound/c352.cpp, c352.h

#### HD63701 (m6800 family)
- Copyright holders (as listed in the original files): Aaron Giles
- Original implementation (path in mame0289): src/devices/cpu/m6800/m6800.cpp, m6800.h, m6801.cpp, m6801.h, 6800ops.hxx

#### SH-2 (SH7604)
- Copyright holders (as listed in the original files): David Haywood (sh.cpp, sh.h). Juergen Buchmueller, R. Belmont (sh2.cpp, sh2.h)
- Original implementation (path in mame0289): src/devices/cpu/sh/sh.cpp, sh.h, sh2.cpp, sh2.h

#### SH7604 on-chip peripherals (timers, divide unit, interrupt controller, DMA controller)
- Copyright holders (as listed in the original files): Juergen Buchmueller, R. Belmont (sh7604.cpp, sh7604.h). Angelo Salese (sh7604_wdt.cpp). Olivier Galibert (sh_dmac.cpp)
- Original implementation (path in mame0289): src/devices/cpu/sh/sh7604.cpp, sh7604.h, sh7604_wdt.cpp, sh_dmac.cpp

#### Sega 32X (register map, interrupts and PWM sound unit)
- Copyright holders (as listed in the original files): David Haywood (mega32x.cpp, mega32x.h)
- Original implementation (path in mame0289): src/mame/shared/mega32x.cpp, mega32x.h

#### H6280
- Copyright holders (as listed in the original files): Bryan McPhail (the text of the files contains "Copyright Bryan McPhail, mish@tendril.co.uk")
- Original implementation (path in mame0289): src/devices/cpu/h6280/h6280.cpp, h6280.h
- Note: the H6280 source states that it is based, with permission, on Juergen Buchmueller's 6502 emulator.

#### 6502 (Ricoh RP2A03 CPU core)
- Copyright holders (as listed in the original files): Olivier Galibert
- Original implementation (path in mame0289): src/devices/cpu/m6502/m6502.cpp, m6502.h, rp2a03.cpp, rp2a03.h, m6502make.py, om6502.lst, orp2a03.lst, drp2a03.lst

#### 65C02 (Rockwell R65C02 CPU core)
- Copyright holders (as listed in the original files): Olivier Galibert
- Original implementation (path in mame0289): src/devices/cpu/m6502/m6502.cpp, m6502.h, w65c02.cpp, w65c02.h, r65c02.cpp, r65c02.h, om6502.lst, ow65c02.lst, dr65c02.lst, m6502make.py

#### MMC3 (the program-ROM banking of the Nintendo TxROM boards)
- Copyright holders (as listed in the original files): Fabio Priuli
- Original implementation (path in mame0289): src/devices/bus/nes/mmc3.cpp, mmc3.h

#### VRC6 mapper (the program-ROM banking of the Konami VRC6 cartridge board)
- Copyright holders (as listed in the original files): Fabio Priuli
- Original implementation (path in mame0289): src/devices/bus/nes/konami.cpp, konami.h

#### VRC7 mapper (the program-ROM banking and the sound registers of the Konami VRC7 cartridge board)
- Copyright holders (as listed in the original files): Fabio Priuli
- Original implementation (path in mame0289): src/devices/bus/nes/konami.cpp, konami.h

#### Namco 163 mapper (the program-ROM banking and the sound registers of the Namco 163 cartridge board)
- Copyright holders (as listed in the original files): Fabio Priuli
- Original implementation (path in mame0289): src/devices/bus/nes/namcot.cpp, namcot.h

#### FME-7 mapper (the program-ROM banking and the sound register routing of the Sunsoft FME-7 and 5B cartridge boards)
- Copyright holders (as listed in the original files): Fabio Priuli
- Original implementation (path in mame0289): src/devices/bus/nes/sunsoft.cpp, sunsoft.h

#### i8039 (mcs48)
- Copyright holders (as listed in the original files): Dan Boris, Mirko Buffoni, Aaron Giles, Couriersud (the text of the files contains "Copyright Mirko Buffoni" and "Based on the original work Copyright Dan Boris")
- Original implementation (path in mame0289): src/devices/cpu/mcs48/mcs48.cpp, mcs48.h

#### AY-3-8910
- Copyright holders (as listed in the original files): Couriersud
- Original implementation (path in mame0289): src/devices/sound/ay8910.cpp, ay8910.h

#### K005289
- Copyright holders (as listed in the original files): Bryan McPhail
- Original implementation (path in mame0289): src/devices/sound/k005289.cpp, k005289.h

#### VLM5030
- Copyright holders (as listed in the original files): Tatsuyuki Satoh (vlm5030.cpp, vlm5030.h). Frank Palazzolo, Couriersud, Jonathan Gevaryahu (tms5110r.hxx)
- Original implementation (path in mame0289): src/devices/sound/vlm5030.cpp, vlm5030.h, tms5110r.hxx

#### 315-5218 (SegaPCM)
- Copyright holders (as listed in the original files): Hiromitsu Shioya, Olivier Galibert
- Original implementation (path in mame0289): src/devices/sound/segapcm.cpp, segapcm.h

#### SegaPCM (8-voice discrete version, used by the Space Harrier board)
- Copyright holders (as listed in the original files): Hiromitsu Shioya, Olivier Galibert
- Original implementation (path in mame0289): src/devices/sound/segapcm.cpp, segapcm.h (segapcm_discrete_device)

#### YMW258-F (MultiPCM, Sega 315-5560)
- Copyright holders (as listed in the original files): Miguel Angel Horna
- Original implementation (path in mame0289): src/devices/sound/multipcm.cpp, multipcm.h, gew.cpp, gew.h

#### YMF292-F (SCSP)
- Copyright holders (as listed in the original files): ElSemi, R. Belmont
- Original implementation (path in mame0289): src/devices/sound/scsp.cpp, scsp.h, scspdsp.cpp, scspdsp.h

#### MPEG audio layer 2 decoder
- Copyright holders (as listed in the original files): Olivier Galibert
- Original implementation (path in mame0289): src/devices/sound/mpeg_audio.cpp, mpeg_audio.h

#### i8251 (uPD71051 serial interface)
- Copyright holders (as listed in the original files): smf, Robbbert
- Original implementation (path in mame0289): src/devices/machine/i8251.cpp, i8251.h

#### MB88xx (Fujitsu MB8843/MB8844 microcontroller, used by the Namco 51XX, 52XX, 53XX and 54XX chips)
- Copyright holders (as listed in the original files): Ernesto Corvi
- Original implementation (path in mame0289): src/devices/cpu/mb88xx/mb88xx.cpp, mb88xx.h

#### Namco 06XX, 51XX, 52XX, 53XX and 54XX (the custom chips of the Pole Position board: the bus controller and the four microcontrollers that run their own mask ROMs)
- Copyright holders (as listed in the original files): Mike Harris, Aaron Giles
- Original implementation (path in mame0289): src/mame/namco/namco06.cpp, namco51.cpp, namco52.cpp, namco53.cpp, namco54.cpp

#### Pole Position sound circuits (the engine sound and the discrete filters behind the 54XX and 52XX)
- Copyright holders (as listed in the original files): Derrick Renaud (polepos_a.cpp), K.Wilkins, Derrick Renaud (the discrete nodes in disc_flt.hxx, disc_wav.hxx and disc_mth.hxx)
- Original implementation (path in mame0289): src/mame/namco/polepos_a.cpp, src/devices/sound/disc_flt.hxx, disc_wav.hxx, disc_mth.hxx

#### MSM5205
- Copyright holders (as listed in the original files): Aaron Giles
- Original implementation (path in mame0289): src/devices/sound/msm5205.cpp, msm5205.h

#### OKIM6295
- Copyright holders (as listed in the original files): Mirko Buffoni, Aaron Giles (okim6295.cpp). Andrew Gardner, Aaron Giles (okiadpcm.cpp)
- Original implementation (path in mame0289): src/devices/sound/okim6295.cpp, okiadpcm.cpp

#### CUS30 (Namco)
- Copyright holders (as listed in the original files): Nicola Salmoria, Aaron Giles
- Original implementation (path in mame0289): src/devices/sound/namco.cpp

#### C140 and C219 (Namco 24-voice and 16-voice PCM sound chips)
- Copyright holders (as listed in the original files): R. Belmont
- Original implementation (path in mame0289): src/devices/sound/c140.cpp, c140.h

#### WSG (TTL) (Namco 3-voice and 8-voice wavetable sound made of logic ICs and PROMs)
- Copyright holders (as listed in the original files): Nicola Salmoria, Aaron Giles
- Original implementation (path in mame0289): src/devices/sound/namco.cpp

#### 15XX (Namco)
- Copyright holders (as listed in the original files): Nicola Salmoria, Aaron Giles
- Original implementation (path in mame0289): src/devices/sound/namco.cpp

#### RP2C33 (Ricoh sound generator of the Famicom Disk System RAM adapter)
- Copyright holders (as listed in the original files): cam900, Brad Smith, Brezza (the files say the code is based on code by Brad Smith and Brezza and on information from the NESdev wiki)
- Original implementation (path in mame0289): src/devices/sound/rp2c33_snd.cpp, rp2c33_snd.h

#### VRC6 (Konami VRC VI sound channels of the cartridge)
- Copyright holders (as listed in the original files): R. Belmont
- Original implementation (path in mame0289): src/devices/sound/vrc6.cpp, vrc6.h

#### Namco 163 (wavetable sound channels of the Namco cartridge chip)
- Copyright holders (as listed in the original files): cam900
- Original implementation (path in mame0289): src/devices/sound/namco_163.cpp, namco_163.h

#### SN76489 (the programmable sound generator of the Sega VDP)
- Copyright holders (as listed in the original files): Nicola Salmoria
- Original implementation (path in mame0289): src/devices/sound/sn76496.cpp, sn76496.h

#### Sunsoft 5B (the sound chip of the Sunsoft 5B cartridge board)
- Copyright holders (as listed in the original files): Couriersud
- Original implementation (path in mame0289): src/devices/sound/ay8910.cpp, ay8910.h

#### PC060HA / TC0140SYT
- Copyright holders (as listed in the original files): Philip Bennett
- Original implementation (path in mame0289): src/mame/shared/taitosnd.cpp, taitosnd.h

### Sound chips derived from MAME under GPL-2.0-or-later

The following comes from MAME (https://github.com/mamedev/mame), tag mame0289, like the items above, but its files are licensed under GPL-2.0-or-later (the license: line at the top of each file reads GPL-2.0+), not BSD-3-Clause. It was ported and adapted for Chipestra, which is itself licensed under GPL-2.0-or-later. The full text of the GPL-2.0 is in LICENSE.

#### NES APU (the sound generator of the Ricoh RP2A03)
- Copyright holders (as listed in the original files): Matthew Conte (the text of the files says it is based on the Nofrendo/Nosefart core written by Matthew Conte and redesigned for MAME by "Who Wants to Know?", and that it is released under the GNU Public License)
- Original implementation (path in mame0289): src/devices/sound/nes_apu.cpp, nes_apu.h, nes_defs.h

### MAME drivers (referenced)

The sources of the following MAME drivers were read, and the ROM layout, memory map, clocks and chip connections were independently rewritten for Chipestra. This list gives the source of the facts that were referenced. Parts that were copied directly are described in the notes below.

#### src/mame/sega/segaxbd.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Aaron Giles
- Board referenced: X-Board

#### src/mame/sega/segahang.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Aaron Giles
- Board referenced: Space Harrier (the driver also covers Hang-On and Enduro Racer)

#### src/mame/sega/segaorun.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Aaron Giles
- Board referenced: Out Run

#### src/mame/sega/segaybd.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Aaron Giles
- Board referenced: Y-Board

#### src/mame/konami/nemesis.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Bryan McPhail
- Boards referenced: Gradius, Bubble System

#### src/mame/konami/gyruss.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria, Couriersud
- Board referenced: Gyruss

#### src/mame/namco/namcos1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Ernesto Corvi
- Board referenced: System 1 (Dragon Spirit, Youkai Douchuuki, Pac-Mania)

#### src/mame/namco/tceptor.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): BUT
- Board referenced: Thunder Ceptor
#### src/mame/namco/namcos2.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): K.Wilkins
- Board referenced: System 2 (Final Lap, Ordyne, Valkyrie no Densetsu, Dirt Fox, Metal Hawk)

#### src/mame/namco/namcos21.cpp, namcos21_c67.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Phil Stroffolino
- Board referenced: System 21 (Starblade, Winning Run, Winning Run Suzuka Grand Prix)

#### src/mame/namco/namcos86.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: System 86 (Genpei Toma Den, Rolling Thunder)

#### src/mame/namco/namconb1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Phil Stroffolino
- Board referenced: NB-1 (Nebulas Ray, The Outfoxies, Mach Breakers)

#### src/mame/namco/namcona1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Phil Stroffolino
- Board referenced: NA-1 (Numan Athletics, F/A)

#### src/mame/namco/namcos11.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): smf, Ryan Holtz, R. Belmont
- Board referenced: System 11 (Tekken, Soul Edge)

#### src/mame/namco/namcos22.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Phil Stroffolino, hap, R. Belmont
- Board referenced: System 22 (Ridge Racer, Ridge Racer 2, Rave Racer)

#### src/mame/pacman/pacman.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria, Stephane Humbert
- Board referenced: Pac-Man

#### src/mame/namco/rallyx.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: New Rally-X

#### src/mame/namco/polepos.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Ernesto Corvi, Juergen Buchmueller, Alex Pasadyn, Aaron Giles, Nicola Salmoria
- Board referenced: Pole Position and Pole Position II

#### src/mame/namco/pacland.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Ernesto Corvi
- Board referenced: Pac-Land

#### src/mame/namco/skykid.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Manuel Abadia
- Board referenced: Sky Kid hardware (Dragon Buster)

#### src/mame/namco/baraduke.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Manuel Abadia
- Board referenced: Baraduke hardware (Metro-Cross)

#### src/mame/namco/mappy.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Mappy hardware (Mappy, The Tower of Druaga) and Super Pac-Man hardware (Grobda)

#### src/mame/namco/toypop.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Angelo Salese
- Board referenced: Toypop and Libble Rabble

#### src/mame/namco/gaplus.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Manuel Abadia, Ernesto Corvi, Nicola Salmoria
- Board referenced: Gaplus

#### src/mame/namco/digdug.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Dig Dug

#### src/mame/namco/xevious.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Xevious

#### src/mame/namco/bosco.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Bosconian

#### src/mame/taito/darius.cpp
- License: GPL-2.0+
- Copyright holders (as listed in the original files): David Graves, Jarek Burczynski
- Board referenced: Darius

#### src/mame/taito/ninjaw.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): David Graves
- Board referenced: Ninja Warriors

#### src/mame/taito/taito_f2.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): David Graves, Bryan McPhail, Brad Oliver, Andrew Prime, Brian Troha, Nicola Salmoria
- Board referenced: Metal Black (F2 System)

#### src/mame/taito/taito_l.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Olivier Galibert
- Board referenced: Raimais (L System)

#### src/mame/snk/neogeo.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Bryan McPhail, Ernesto Corvi, Andrew Prime, Zsolt Vasvari
- Board referenced: Neo Geo (sound CPU memory and port maps, sound latch, speaker routes)

#### src/mame/psikyo/psikyo.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Luca Elia, Olivier Galibert, Paul Priest
- Board referenced: Gunbird hardware (Strikers 1945: sound CPU maps, speaker routes)

#### src/mame/vsystem/pspikes.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Sonic Wings hardware (sound CPU maps, sound latch)

#### src/mame/taito/taito_z.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): David Graves
- Board referenced: Chase H.Q., Continental Circus, Night Striker (Z System)

#### src/mame/taito/taitoair.cpp
- License: LGPL-2.1+
- Copyright holders (as listed in the original files): Angelo Salese, Olivier Galibert
- Board referenced: Air Inferno, Top Landing (Air System)

#### src/mame/taito/taito_b.cpp
- License: GPL-2.0+
- Copyright holders (as listed in the original files): Jarek Burczynski
- Board referenced: Nastar (B System)

#### src/mame/taito/taito_h.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Yochizo
- Board referenced: Syvalion (H System)

#### src/mame/taito/othunder.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): David Graves
- Board referenced: Operation Thunderbolt

#### src/mame/dataeast/vaportra.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Bryan McPhail
- Board referenced: Vapor Trail

#### src/mame/capcom/cps1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Paul Leaman
- Board referenced: Capcom CPS-1 (sound CPU memory map, clocks, sound latch, speaker routes)

#### src/mame/jaleco/megasys1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Luca Elia, David Haywood
- Board referenced: Jaleco Mega System 1 type A (sound CPU memory map, clocks, sound latch and interrupts, speaker routes)

#### src/mame/capcom/1943.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Paul Leaman
- Board referenced: Capcom 1943 (sound CPU memory map, clocks, sound latch, interrupts, speaker routes)

#### src/mame/capcom/gng.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Pierpaolo Prazzoli
- Board referenced: Capcom Ghosts'n Goblins (sound CPU memory map, clocks, sound latch, interrupts, speaker routes)

#### src/mame/capcom/lwings.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Paul Leaman
- Board referenced: Capcom Legendary Wings (sound CPU memory map, clocks, sound latch, interrupts, speaker routes)

#### src/mame/capcom/1942.cpp, src/mame/capcom/nl_1942.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Paul Leaman, Couriersud
- Board referenced: Capcom 1942 (sound CPU memory map, clocks, sound latches, interrupt timing, analog mixer)

#### src/mame/shared/timeplt_a.cpp, src/mame/konami/timeplt.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Nicola Salmoria
- Board referenced: Konami Time Pilot (sound CPU memory map, clocks, command latch and interrupt, filters, speaker routes)

#### src/mame/capcom/bionicc.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original file): Steven Frew, Phil Stroffolino, Paul Leaman
- Board referenced: Capcom Bionic Commando (sound CPU memory map, clocks, frame interrupt, speaker routes)

#### src/mame/capcom/sf.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Olivier Galibert
- Board referenced: Street Fighter (Capcom 68000 Based)

#### src/mame/sega/model1.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): Olivier Galibert
- Board referenced: Model 1

#### src/mame/sega/model2.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): R. Belmont, Olivier Galibert, ElSemi, Angelo Salese, Matthew Daniels
- Board referenced: Model 2 (the sound boards: the Model 1 sound board of Daytona USA, and the 68000 and SCSP board of the later games)

#### src/mame/sega/model3.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): R. Belmont, Ville Linde
- Board referenced: Model 3 (the sound board: a 68000 with two SCSPs)

#### src/mame/sega/dsbz80.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): R. Belmont, Olivier Galibert
- Board referenced: the Sega Z80 digital sound board (MPEG music) of Scud Race

#### src/mame/sega/dsb2.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): none listed
- Board referenced: the Sega 68000 digital sound board (MPEG music) of Sega Rally 2 and Daytona USA 2

#### src/mame/shared/segam1audio.cpp
- License: BSD-3-Clause
- Copyright holders (as listed in the original files): R. Belmont
- Board referenced: Model 1 (the sound board)

Parts copied directly (notes):

- The sound-side memory maps, the I/O ports, the clocks, the 8000 Hz interrupt of the second Z80 and the routing gain values (YM2151 0.60, MSM5205 1.0) of the Street Fighter board are ported as-is from sf.cpp.
- The routing gain values of the X-Board, Out Run and Y-Board devices are copied as-is from the values in segaxbd.cpp, segaorun.cpp and segaybd.cpp.
- The Gradius speech_w handling is ported as-is from the handling in nemesis.cpp.
- The explanatory comments about ld1_w/ld2_w of the K005289 reuse the wording of the comments in k005289.cpp.
- The memory map, the clocks and the routing gain values (YMW258-F 0.5, YM3438 0.30) of the Model 1 sound board are ported as-is from segam1audio.cpp.
- The memory map, the clocks and the SCSP output routing of the Model 2 sound board are ported as-is from model2.cpp.
- The memory map, the clocks, the sample-bank latch and the SCSP routing of the Model 3 sound board are ported as-is from model3.cpp; the Z80 board's I/O ports and the MPEG output stage from dsbz80.cpp; the 68000 board's memory map, command FIFO and timer interrupt from dsb2.cpp.

### ymfm, libsoxr, pffft, miniz, pugixml

#### ymfm
- Copyright notice: Copyright (c) 2021, Aaron Giles
- License: BSD-3-Clause
- Source: https://github.com/aaronsgiles/ymfm (3rdparty/ymfm bundled with MAME mame0289)
- How Chipestra uses it: the source, identical to the one bundled with MAME mame0289, is compiled into Chipestra (used for YM2151, YM2203, YM2610, YM2612 and, through the DS1001 class of ymfm_opl, the Konami VRC7). The files ymfm_opl.h, ymfm_opl.cpp, ymfm_pcm.h and ymfm_pcm.cpp are the same unmodified files; only the DS1001 class is used
- VRC7 instrument table: the 15 built-in instruments of the VRC7 are in a 144-byte table that the user supplies as a ROM (ds1001_instruments.bin, the MAME device ROM "ds1001", CRC-32 9d699efc). Chipestra does not include it, and does not use the table that ymfm contains

#### libsoxr (SoX Resampler Library)
- Copyright notice: SoX Resampler Library Copyright (c) 2007-18 robs@users.sourceforge.net
- License: LGPL-2.1-or-later
- Source: https://sourceforge.net/projects/soxr/ (soxr-0.1.3-Source.tar.xz). vcpkg soxr 0.1.3#9
- How Chipestra uses it: dynamically linked (soxr.dll is bundled)

#### pffft / FFTPACK (included in libsoxr)
- Copyright notice: Copyright (c) 2013 Julien Pommier (pommier@modartt.com). Copyright (c) 2004 the University Corporation for Atmospheric Research ("UCAR")
- License: FFTPACK license
- Source: the libsoxr source (src/pffft.c)
- How Chipestra uses it: included in libsoxr (inside soxr.dll)

#### miniz
- Copyright notice: Copyright 2013-2014 RAD Game Tools and Valve Software. Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC
- License: MIT
- Source: https://github.com/richgel999/miniz (tag 3.1.1)
- How Chipestra uses it: the unmodified source is compiled into Chipestra (used only to decompress data inside ZIP files; miniz_export.h is a header generated by CMake and is not part of the upstream tag)

#### pugixml
- Copyright notice: Copyright (C) 2006-2025, by Arseny Kapoulkine. The source also notes: "This work is based on the pugxml parser, which is: Copyright (C) 2003, by Kristen Wegner"
- License: MIT
- Source: https://github.com/zeux/pugixml (1.15)
- How Chipestra uses it: the unmodified source is compiled into Chipestra (used to read XML)

About libsoxr:

- Chipestra bundles a prebuilt soxr.dll in the application folder, next to Chipestra.exe, and uses it through dynamic linking.
- soxr.dll can be replaced with a compatible soxr.dll of the same name and version.
- The original source is the SourceForge distribution file listed above (vcpkg downloads the same file and builds it).
- soxr.dll is built from source that includes four minor patches applied by the vcpkg soxr port (0.1.3#9): variable initialization, suppression of a warning in pffft.c, ARM detection in pffft.c, and the installation settings of the pkg-config file.
- The four patches and the build files (portfile.cmake and vcpkg.json) are in the vcpkg soxr port: https://github.com/microsoft/vcpkg/tree/a1cae005c39be7b18ba319fced856b68d7276271/ports/soxr (vcpkg baseline a1cae005c39be7b18ba319fced856b68d7276271)
- The source that corresponds to the soxr.dll distributed with Chipestra (the original source, the four vcpkg patches, and the vcpkg portfile.cmake and vcpkg.json) is also provided as a separate attachment, libsoxr-source-for-Chipestra-<version>.zip, on the Chipestra GitHub Releases page. Each Release carries the attachment for its own version (<version> is the version of that Release, for example the one in the name of the Chipestra zip file).
- The full text of the LGPL-2.1 is in licenses/LGPL-2.1.txt.
- The full text of the FFTPACK license is in licenses/FFTPACK.txt.

## Chipestra data files

The game definition files in the xml/ folder were created by the author of Chipestra. They are distributed under the same license as Chipestra, GPL-2.0-or-later. The ROM file names and checksums in them are derived from MAME's ROM lists. No ROM data is included.
