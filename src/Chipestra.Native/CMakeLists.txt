# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Tom Water Hill
cmake_minimum_required(VERSION 3.24)
# Read by the vcpkg toolchain when project() loads it: the x64-windows triplet in triplets/ is the
# vcpkg one plus /PDBALTPATH, so the libraries it builds carry no build-directory path.
set(VCPKG_OVERLAY_TRIPLETS "${CMAKE_CURRENT_LIST_DIR}/triplets")
# C is needed for the vendored miniz tinfl module (thirdparty/miniz).
project(ChipestraNative LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CHIPESTRA_CORE_SOURCES
    src/test_machine.h
    src/test_machine.cpp
    src/clock.h
    src/clock.cpp
    src/scheduler.h
    src/scheduler.cpp
    src/address_space.h
    src/address_space.cpp
    src/memory_region.h
    src/memory_region.cpp
    src/device_manager.h
    src/device_manager.cpp
    src/logical_channel_sink.cpp
    src/sample_rate_converter.h
    src/sample_rate_converter.cpp
    src/soxr_sample_rate_converter.h
    src/soxr_sample_rate_converter.cpp
    src/analog_filter.h
    src/analog_filter.cpp
    src/resampling_mixer_feed.h
    src/resampling_mixer_feed.cpp
    src/mixer.h
    src/level_matching.h
    src/mixer.cpp
    src/level_matching.cpp
    src/audio_output.h
    src/null_audio_output.h
    src/null_audio_output.cpp
    src/bounded_frame_queue.h
    src/bounded_frame_queue.cpp
    src/wasapi_shared_output.h
    src/wasapi_shared_output.cpp
    src/endpoint_resampler.h
    src/endpoint_resampler.cpp
    src/playback_pump.h
    src/playback_pump.cpp
    src/native_log.h
    src/native_log.cpp
    src/machine_registry.h
    src/machine_registry.cpp
    src/default_machine_catalog.h
    src/default_machine_catalog.cpp
    src/loose_file_index.h
    src/loose_file_index.cpp
    src/resource_hash.h
    src/resource_hash.cpp
    src/zip_index.h
    src/zip_index.cpp
    src/resource_resolver.h
    src/resource_resolver.cpp
    src/game_definition.h
    src/game_definition.cpp
    src/xml_definition_parser.h
    src/xml_definition_parser.cpp
    src/devices/cpu/z80/iz80_core.h
    src/devices/cpu/z80/z80_registers.h
    src/devices/cpu/z80/mame_derived_z80_adapter.h
    src/devices/cpu/z80/mame_derived_z80_adapter.cpp
    src/devices/cpu/m68000/im68000_core.h
    src/devices/cpu/m68000/m68000_registers.h
    src/devices/cpu/m68000/mame_derived_m68000_adapter.h
    src/devices/cpu/m68000/mame_derived_m68000_adapter.cpp
    src/devices/cpu/i8039/i8039_core.h
    src/devices/cpu/i8039/mame_derived_i8039_adapter.h
    src/devices/cpu/i8039/mame_derived_i8039_adapter.cpp
    src/devices/cpu/mb88xx/mame_derived_mb88xx_adapter.h
    src/devices/cpu/mb88xx/mame_derived_mb88xx_adapter.cpp
    src/devices/cpu/h6280/ih6280_core.h
    src/devices/cpu/h6280/mame_derived_h6280_adapter.h
    src/devices/cpu/h6280/mame_derived_h6280_adapter.cpp
    src/devices/cpu/m6809/im6809_core.h
    src/devices/cpu/m6809/mame_derived_m6809_adapter.h
    src/devices/cpu/m6809/mame_derived_m6809_adapter.cpp
    src/devices/cpu/m6502/im6502_core.h
    src/devices/cpu/m6502/mame_derived_rp2a03_adapter.h
    src/devices/cpu/m6502/mame_derived_rp2a03_adapter.cpp
    src/devices/cpu/m6502/mame_derived_r65c02_adapter.h
    src/devices/cpu/sh2/ish2_core.h
    src/devices/cpu/sh2/mame_derived_sh2_adapter.h
    src/devices/cpu/sh2/mame_derived_sh2_adapter.cpp
    src/devices/cpu/sh2/sh7604_onchip.h
    src/devices/cpu/sh2/sh7604_onchip.cpp
    src/devices/cpu/m6502/mame_derived_rp2a03_op_decls.inc
    src/devices/cpu/m6502/mame_derived_rp2a03_ops.inc
    src/devices/sound/nes_apu/nes_apu_device_adapter.h
    src/devices/sound/nes_apu/nes_apu_device_adapter.cpp
    src/devices/sound/rp2c33/rp2c33_sound_device_adapter.h
    src/devices/sound/rp2c33/rp2c33_sound_device_adapter.cpp
    src/devices/sound/vrc6/vrc6_sound_device_adapter.h
    src/devices/sound/vrc6/vrc6_sound_device_adapter.cpp
    src/devices/sound/namco_163/namco_163_sound_device_adapter.h
    src/devices/sound/namco_163/namco_163_sound_device_adapter.cpp
    src/devices/sound/sunsoft_5b/sunsoft_5b_sound_device_adapter.h
    src/devices/sound/sunsoft_5b/sunsoft_5b_sound_device_adapter.cpp
    src/devices/sound/vrc7/vrc7_sound_device_adapter.h
    src/devices/sound/vrc7/vrc7_sound_device_adapter.cpp
    src/devices/nintendo/nes/nes_driver_code.h
    src/devices/nintendo/nes/nes_driver_config.h
    src/devices/nintendo/nes/nes_driver_config.cpp
    src/devices/nintendo/nes/nes_cartridge.h
    src/devices/nintendo/nes/nes_cartridge.cpp
    src/devices/nintendo/nes/nes_mmc3.h
    src/devices/nintendo/nes/nes_mmc3.cpp
    src/devices/nintendo/nes/nes_vrc6.h
    src/devices/nintendo/nes/nes_vrc6.cpp
    src/devices/nintendo/nes/nes_vrc7.h
    src/devices/nintendo/nes/nes_fme7.h
    src/devices/nintendo/nes/nes_fme7.cpp
    src/devices/nintendo/nes/nes_namco163.h
    src/devices/nintendo/nes/nes_namco163.cpp
    src/devices/nintendo/nes/nes_vrc7.cpp
    src/devices/nintendo/nes/nes_machine.h
    src/devices/nintendo/nes/nes_machine.cpp
    src/devices/nintendo/fds/fds_disk.h
    src/devices/nintendo/fds/fds_disk.cpp
    src/devices/sega/megadrive/megadrive_machine.h
    src/devices/sega/megadrive/megadrive_machine.cpp
    src/devices/sega/megadrive/megadrive68k_machine.h
    src/devices/sega/megadrive/megadrive68k_machine.cpp
    src/devices/sega/megadrive/sega32x_pwm.h
    src/devices/sega/megadrive/sega32x_pwm.cpp
    src/devices/sega/megadrive/sega32x_system.h
    src/devices/sega/megadrive/sega32x_system.cpp
    src/devices/sega/megadrive/sega32x_pwm_machine.h
    src/devices/sega/megadrive/sega32x_pwm_machine.cpp
    src/devices/sega/megadrive/sega32x_music_machine.h
    src/devices/sega/megadrive/sega32x_music_machine.cpp
    src/devices/nintendo/fds/fds_machine.h
    src/devices/nintendo/fds/fds_machine.cpp
    src/devices/cpu/hd63701/ihd63701_core.h
    src/devices/cpu/hd63701/mame_derived_hd63701_adapter.h
    src/devices/cpu/hd63701/mame_derived_hd63701_adapter.cpp
    src/devices/konami/gyruss/gyruss_sound_memory_map.h
    src/devices/konami/gyruss/gyruss_sound_memory_map.cpp
    src/devices/konami/gyruss/gyruss_command_interface.h
    src/devices/konami/gyruss/gyruss_command_interface.cpp
    src/devices/konami/gyruss/gyruss_machine.h
    src/devices/konami/gyruss/gyruss_machine.cpp
    src/devices/konami/gyruss/gyruss_rom_layout.h
    src/devices/konami/gyruss/gyruss_rom_layout.cpp
    src/devices/sega/xboard/xboard_memory_map.h
    src/devices/sega/xboard/xboard_memory_map.cpp
    src/devices/sega/xboard/xboard_command_interface.h
    src/devices/sega/xboard/xboard_command_interface.cpp
    src/devices/sega/xboard/xboard_machine.h
    src/devices/sega/xboard/xboard_machine.cpp
    src/devices/sega/xboard/xboard_rom_layout.h
    src/devices/sega/xboard/xboard_rom_layout.cpp
    src/devices/sega/outrun/outrun_memory_map.h
    src/devices/sega/outrun/outrun_memory_map.cpp
    src/devices/sega/outrun/outrun_command_interface.h
    src/devices/sega/outrun/outrun_command_interface.cpp
    src/devices/sega/outrun/outrun_machine.h
    src/devices/sega/outrun/outrun_machine.cpp
    src/devices/sega/outrun/outrun_rom_layout.h
    src/devices/sega/outrun/outrun_rom_layout.cpp
    src/devices/sega/pcmboard/segapcm_board_machine.h
    src/devices/sega/pcmboard/segapcm_board_machine.cpp
    src/devices/sega/spaceharrier/spaceharrier_machine.h
    src/devices/sega/spaceharrier/spaceharrier_machine.cpp
    src/devices/sega/spaceharrier/spaceharrier_rom_layout.h
    src/devices/sega/spaceharrier/spaceharrier_rom_layout.cpp
    src/devices/sound/segapcm/segapcm_discrete_device_adapter.h
    src/devices/sound/segapcm/segapcm_discrete_device_adapter.cpp
    src/devices/sound/ym2612/ym2612_device_adapter.h
    src/devices/sound/ym2612/ym2612_device_adapter.cpp
    src/devices/sound/sn76489/sn76489_sound_device_adapter.h
    src/devices/sound/sn76489/sn76489_sound_device_adapter.cpp
    src/devices/sound/ym2151/ym2151_device_adapter.h
    src/devices/sound/ym2151/ym2151_device_adapter.cpp
    src/devices/sound/ym2203/ym2203_device_adapter.h
    src/devices/sound/ym2203/ym2203_device_adapter.cpp
    src/devices/sound/msm5205/msm5205_device_adapter.h
    src/devices/sound/msm5205/msm5205_device_adapter.cpp
    src/devices/sound/segapcm/segapcm_device_adapter.h
    src/devices/sound/segapcm/segapcm_device_adapter.cpp
    src/devices/sound/multipcm/multipcm_device_adapter.h
    src/devices/sound/multipcm/multipcm_device_adapter.cpp
    src/devices/sound/c352/c352_device_adapter.h
    src/devices/sound/c352/c352_device_adapter.cpp
    src/devices/cpu/m37710/m37710_cm.h
    src/devices/cpu/m37710/m37710_il.h
    src/devices/cpu/m37710/m37710_op.h
    src/devices/cpu/m37710/m37710_ops_m0x0.cpp
    src/devices/cpu/m37710/m37710_ops_m0x1.cpp
    src/devices/cpu/m37710/m37710_ops_m1x0.cpp
    src/devices/cpu/m37710/m37710_ops_m1x1.cpp
    src/devices/cpu/m37710/mame_derived_m37702_adapter.h
    src/devices/cpu/m37710/mame_derived_m37702_adapter.cpp
    src/devices/namco/nb1/namco_nb1_machine.h
    src/devices/namco/na1/namco_na1_machine.h
    src/devices/namco/na1/namco_na1_machine.cpp
    src/devices/namco/nb1/namco_nb1_machine.cpp
    src/devices/sound/scsp/scsp_core.h
    src/devices/sound/scsp/scsp_core.cpp
    src/devices/sound/scsp/scsp_dsp.cpp
    src/devices/sega/model2/model2_scsp_machine.h
    src/devices/sega/model2/model2_scsp_machine.cpp
    src/devices/sound/mpeg_audio/mpeg_audio.h
    src/devices/sound/mpeg_audio/mpeg_audio.cpp
    src/devices/sound/i8251/i8251_uart.h
    src/devices/sega/model3/dsb_unit.h
    src/devices/sega/model3/dsb_unit.cpp
    src/devices/sega/model3/model3_machine.h
    src/devices/sega/model3/model3_machine.cpp
    src/devices/sound/ay8910/ay8910_device_adapter.h
    src/devices/sound/ay8910/ay8910_device_adapter.cpp
    src/devices/sound/k005289/k005289_device_adapter.h
    src/devices/sound/k005289/k005289_device_adapter.cpp
    src/devices/sound/vlm5030/vlm5030_device_adapter.h
    src/devices/sound/vlm5030/vlm5030_device_adapter.cpp
    src/devices/sound/ym2610/ym2610_device_adapter.h
    src/devices/sound/ym2610/ym2610_device_adapter.cpp
    src/devices/sound/okim6295/okim6295_device_adapter.h
    src/devices/sound/okim6295/okim6295_device_adapter.cpp
    src/devices/sound/cus30/cus30_device_adapter.h
    src/devices/sound/cus30/cus30_device_adapter.cpp
    src/devices/sound/namco_wsg/namco_wsg_device_adapter.h
    src/devices/sound/namco_wsg/namco_wsg_device_adapter.cpp
    src/devices/sound/dac8bitr2r/dac8bitr2r_device_adapter.h
    src/devices/sound/dac8bitr2r/dac8bitr2r_device_adapter.cpp
    src/devices/namco/dragonspirit/dragon_spirit_mcu_memory_map.h
    src/devices/namco/dragonspirit/dragon_spirit_mcu_memory_map.cpp
    src/devices/konami/gradius/gradius_memory_map.h
    src/devices/konami/gradius/gradius_memory_map.cpp
    src/devices/konami/gradius/gradius_main_memory_map.h
    src/devices/konami/gradius/gradius_main_memory_map.cpp
    src/devices/konami/gradius/gradius_command_interface.h
    src/devices/konami/gradius/gradius_command_interface.cpp
    src/devices/konami/gradius/gradius_machine.h
    src/devices/konami/gradius/gradius_machine.cpp
    src/devices/konami/gradius/gradius_rom_layout.h
    src/devices/konami/gradius/gradius_rom_layout.cpp
    src/devices/konami/bubblesystem/bubble_system_main_memory_map.h
    src/devices/konami/bubblesystem/bubble_system_main_memory_map.cpp
    src/devices/konami/bubblesystem/bubble_system_machine.h
    src/devices/konami/bubblesystem/bubble_system_machine.cpp
    src/devices/konami/bubblesystem/bubble_system_rom_layout.h
    src/devices/konami/bubblesystem/bubble_system_rom_layout.cpp
    src/devices/capcom/cps1/cps1_machine.h
    src/devices/capcom/cps1/cps1_machine.cpp
    src/devices/capcom/bionicc/bionic_commando_machine.h
    src/devices/capcom/bionicc/bionic_commando_machine.cpp
    src/devices/capcom/c1942/capcom_1942_machine.h
    src/devices/capcom/c1942/capcom_1942_machine.cpp
    src/devices/konami/timeplt/timeplt_machine.h
    src/devices/konami/timeplt/timeplt_machine.cpp
    src/devices/capcom/ym2203x2/capcom_2203_machine.h
    src/devices/capcom/ym2203x2/capcom_2203_machine.cpp
    src/devices/jaleco/megasys1/megasys1_machine.h
    src/devices/jaleco/megasys1/megasys1_machine.cpp
    src/devices/capcom/sf/sf_memory_map.h
    src/devices/capcom/sf/sf_memory_map.cpp
    src/devices/capcom/sf/sf_rom_layout.h
    src/devices/capcom/sf/sf_rom_layout.cpp
    src/devices/capcom/sf/sf_machine.h
    src/devices/capcom/sf/sf_machine.cpp
    src/devices/sega/model1/model1_machine.h
    src/devices/sega/model1/model1_machine.cpp
    src/devices/taito/darius/darius_command_interface.h
    src/devices/taito/darius/darius_command_interface.cpp
    src/devices/taito/darius/darius_sound_memory_map.h
    src/devices/taito/darius/darius_sound_memory_map.cpp
    src/devices/taito/darius/darius_adpcm_sound_map.h
    src/devices/taito/darius/darius_adpcm_sound_map.cpp
    src/devices/taito/darius/darius_rom_layout.h
    src/devices/taito/darius/darius_rom_layout.cpp
    src/devices/taito/darius/darius_machine.h
    src/devices/taito/darius/darius_machine.cpp
    src/devices/taito/ninjaw/ninja_warriors_command_interface.h
    src/devices/taito/ninjaw/ninja_warriors_command_interface.cpp
    src/devices/taito/ninjaw/ninja_warriors_sound_memory_map.h
    src/devices/taito/ninjaw/ninja_warriors_sound_memory_map.cpp
    src/devices/taito/ninjaw/ninja_warriors_rom_layout.h
    src/devices/taito/ninjaw/ninja_warriors_rom_layout.cpp
    src/devices/taito/ninjaw/ninja_warriors_machine.h
    src/devices/taito/ninjaw/ninja_warriors_machine.cpp
    src/devices/z80_ym2610/z80_ym2610_machine.h
    src/devices/z80_ym2610/z80_ym2610_machine.cpp
    src/devices/taito/metalblk/metalblack_rom_layout.h
    src/devices/taito/metalblk/metalblack_rom_layout.cpp
    src/devices/dataeast/vaportra/vapor_trail_memory_map.h
    src/devices/dataeast/vaportra/vapor_trail_memory_map.cpp
    src/devices/dataeast/vaportra/vapor_trail_command_interface.h
    src/devices/dataeast/vaportra/vapor_trail_command_interface.cpp
    src/devices/dataeast/vaportra/vapor_trail_machine.h
    src/devices/dataeast/vaportra/vapor_trail_machine.cpp
    src/devices/dataeast/vaportra/vapor_trail_rom_layout.h
    src/devices/dataeast/vaportra/vapor_trail_rom_layout.cpp
    src/devices/namco/dragonspirit/dragon_spirit_memory_map.h
    src/devices/namco/dragonspirit/dragon_spirit_memory_map.cpp
    src/devices/namco/dragonspirit/dragon_spirit_command_interface.h
    src/devices/namco/dragonspirit/dragon_spirit_command_interface.cpp
    src/devices/namco/dragonspirit/dragon_spirit_machine.h
    src/devices/namco/dragonspirit/dragon_spirit_machine.cpp
    src/devices/namco/tceptor/namco_tceptor_machine.h
    src/devices/namco/tceptor/namco_tceptor_machine.cpp
    src/devices/cpu/m6502/mame_derived_r65c02_adapter.cpp
    src/devices/namco/dragonspirit/dragon_spirit_rom_layout.h
    src/devices/namco/dragonspirit/dragon_spirit_rom_layout.cpp
    src/devices/namco/cus60/namco_cus60_machine.h
    src/devices/namco/cus60/namco_cus60_machine.cpp
    src/devices/namco/system86/namco_system86_machine.h
    src/devices/namco/system86/namco_system86_machine.cpp
    src/devices/namco/galaga/namco_galaga_machine.h
    src/devices/namco/galaga/namco_galaga_machine.cpp
    src/devices/namco/pacman/namco_pacman_machine.h
    src/devices/namco/pacman/namco_pacman_machine.cpp
    src/devices/namco/custom/namco_custom_mcus.h
    src/devices/namco/custom/namco_custom_mcus.cpp
    src/devices/namco/polepos/namco_polepos_machine.h
    src/devices/namco/polepos/namco_polepos_machine.cpp
    src/devices/sound/polepos/polepos_sound_circuits.h
    src/devices/sound/polepos/polepos_sound_circuits.cpp
    src/devices/namco/mappy/namco_mappy_machine.h
    src/devices/namco/mappy/namco_mappy_machine.cpp
    src/devices/namco/system2/namco_system2_machine.h
    src/devices/namco/system2/namco_system2_machine.cpp
    src/devices/sound/c140/c140_device_adapter.h
    src/devices/sound/c140/c140_device_adapter.cpp
)

# Vendored miniz tinfl module (thirdparty/miniz) - raw DEFLATE
# decompression only, used by ZipIndex::ReadEntry(). MIT license, recorded
# in THIRD-PARTY-NOTICES.md (full text: licenses/MIT.txt).
#
# miniz.h (the aggregator header) unconditionally pulls in miniz_tdef.h and
# miniz_zip.h too, so those are vendored alongside it for a complete,
# pristine copy - but only miniz_tinfl.c is compiled below. tdefl/zip
# functions are declared, never defined or called, so they add no linked
# code and no runtime attack surface.
set(CHIPESTRA_THIRDPARTY_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_common.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_export.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_tdef.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_tinfl.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_zip.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_tinfl.c
)

# Vendored pugixml (thirdparty/pugixml) - parsing only; DTD/external-
# entity handling and size limits are Chipestra's own code
# (xml_definition_parser.cpp), not delegated to the library. MIT license,
# recorded in THIRD-PARTY-NOTICES.md (full text: licenses/MIT.txt).
set(CHIPESTRA_PUGIXML_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/pugixml/pugiconfig.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/pugixml/pugixml.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/pugixml/pugixml.cpp
)
list(APPEND CHIPESTRA_THIRDPARTY_SOURCES ${CHIPESTRA_PUGIXML_SOURCES})

# Vendored ymfm OPM (YM2151) FM core (thirdparty/ymfm) - the FM synthesis
# math only. Timers, IRQ line, and audio routing are Chipestra's own code
# (devices/sound/ym2151/ym2151_device_adapter.cpp) behind ymfm::ymfm_interface,
# not delegated to the library. BSD-3-Clause, recorded in
# THIRD-PARTY-NOTICES.md.
#
# ymfm_opm.cpp is the only compiled translation unit; ymfm_fm.ipp is #included
# by it.
set(CHIPESTRA_YMFM_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_fm.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_fm.ipp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opm.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opm.cpp
)
list(APPEND CHIPESTRA_THIRDPARTY_SOURCES ${CHIPESTRA_YMFM_SOURCES})

# Vendored ymfm OPN (YM2203/YM2610) FM+SSG core (thirdparty/ymfm, see
# THIRD-PARTY-NOTICES.md). ymfm_opn.h/.cpp is a single upstream translation unit
# shared by the OPN family and is vendored unmodified; ymfm_adpcm.h/.cpp are needed
# because the YM2610 code in that file references the ADPCM-A/B engine types.
# ymfm_ssg.h/.cpp is the onboard SSG (AY-3-8910-compatible PSG) engine.
set(CHIPESTRA_YMFM_OPN_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_adpcm.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_adpcm.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_ssg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_ssg.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opn.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opn.cpp
)
list(APPEND CHIPESTRA_THIRDPARTY_SOURCES ${CHIPESTRA_YMFM_OPN_SOURCES})

# Vendored ymfm OPL/OPLL (thirdparty/ymfm, see THIRD-PARTY-NOTICES.md): only the ds1001 (VRC7) class is used.
# ymfm_opl.cpp is one upstream translation unit for the whole OPL family and is vendored unmodified; it refers to the
# ADPCM-B engine (ymfm_adpcm, vendored above) and the PCM engine (ymfm_pcm).
set(CHIPESTRA_YMFM_OPL_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opl.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opl.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_pcm.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_pcm.cpp
)
list(APPEND CHIPESTRA_THIRDPARTY_SOURCES ${CHIPESTRA_YMFM_OPL_SOURCES})

if (MSVC)
    # Compile the source files of a target in parallel (cl.exe processes); applies to every target below.
    add_compile_options(/MP)
    # Vendored code: don't hold it to our own /W4 warning level.
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/miniz/miniz_tinfl.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/pugixml/pugixml.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opm.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opn.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_ssg.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_opl.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/ymfm/ymfm_pcm.cpp
        PROPERTIES COMPILE_OPTIONS "/W1")
endif()

# libsoxr (vcpkg manifest mode - vcpkg.json in this directory,
# THIRD-PARTY-NOTICES.md, LGPL-2.1-or-later, DYNAMIC linking). Every target that
# links CHIPESTRA_CORE_SOURCES needs it, so it is resolved once, globally,
# instead of per add_executable().
find_path(SOXR_INCLUDE_DIR soxr.h REQUIRED)
find_library(SOXR_LIBRARY NAMES soxr REQUIRED)
include_directories(${SOXR_INCLUDE_DIR})
link_libraries(${SOXR_LIBRARY})

set(CHIPESTRA_NATIVE_VERSION_RESOURCE "")
if (WIN32)
    # File information (VERSIONINFO) of the DLL: the numbers come from version.props, the one place
    # the application version is written.
    set(CHIPESTRA_VERSION_PROPS "${CMAKE_CURRENT_LIST_DIR}/../../version.props")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CHIPESTRA_VERSION_PROPS}")
    file(READ "${CHIPESTRA_VERSION_PROPS}" CHIPESTRA_VERSION_PROPS_TEXT)
    foreach (part Major Minor Patch)
        string(REGEX MATCH "<Chipestra${part}>[ \t]*([0-9]+)[ \t]*</Chipestra${part}>" _m "${CHIPESTRA_VERSION_PROPS_TEXT}")
        if (NOT _m)
            message(FATAL_ERROR "version.props has no <Chipestra${part}> number")
        endif()
        string(TOUPPER "${part}" part_upper)
        set(CHIPESTRA_VERSION_${part_upper} "${CMAKE_MATCH_1}")
    endforeach()
    configure_file(src/chipestra_native.rc.in "${CMAKE_CURRENT_BINARY_DIR}/chipestra_native.rc" @ONLY)
    set(CHIPESTRA_NATIVE_VERSION_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/chipestra_native.rc")
endif()

add_library(chipestra_native SHARED
    include/chipestra_abi.h
    src/chipestra_api.cpp
    ${CHIPESTRA_CORE_SOURCES}
    ${CHIPESTRA_THIRDPARTY_SOURCES}
    ${CHIPESTRA_NATIVE_VERSION_RESOURCE}
)

target_include_directories(chipestra_native PUBLIC include)
target_include_directories(chipestra_native PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty)
# PUGIXML_NO_XPATH: XPath is unused (attribute/child lookups only) - compile
# it out to shrink the vendored surface.
target_compile_definitions(chipestra_native PRIVATE CHIPESTRA_BUILD_DLL MINIZ_STATIC_DEFINE PUGIXML_NO_XPATH)

if (WIN32)
    # WasapiSharedOutput: CoCreateInstance/CoInitializeEx/CoTaskMemFree.
    # bcrypt: Sha1Hex via Windows CNG (resource_hash.cpp).
    target_link_libraries(chipestra_native PRIVATE ole32 bcrypt)
endif()

if (MSVC)
    # /utf-8: the sources are UTF-8; without it MSVC guesses the encoding from the
    # system code page, which is unreliable (C4819) on non-UTF-8 locales.
    target_compile_options(chipestra_native PRIVATE /W4 /EHsc /utf-8)
endif()

# soxr.dll has to sit next to any executable that runs chipestra_native's code,
# and vcpkg's "applocal" deployment does not trigger for this project. Every
# executable lands in the same build/native/<config>/ directory, so copying the DLL
# once, right after chipestra_native builds, is enough for all of them.
get_filename_component(SOXR_VCPKG_INSTALLED_DIR ${SOXR_INCLUDE_DIR} DIRECTORY)
add_custom_command(TARGET chipestra_native POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<IF:$<CONFIG:Debug>,${SOXR_VCPKG_INSTALLED_DIR}/debug/bin/soxr.dll,${SOXR_VCPKG_INSTALLED_DIR}/bin/soxr.dll>"
        "$<TARGET_FILE_DIR:chipestra_native>"
    COMMENT "Copying soxr.dll next to chipestra_native's output"
)

# The managed projects load the DLL from this one well-known location.
set(CHIPESTRA_ARTIFACTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../artifacts/native")

add_custom_command(TARGET chipestra_native POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CHIPESTRA_ARTIFACTS_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:chipestra_native>" "${CHIPESTRA_ARTIFACTS_DIR}/"
    # soxr.dll must sit next to chipestra_native.dll for the Managed test projects
    # (they stage both from here) - otherwise a fresh checkout fails to load
    # chipestra_native with DllNotFoundException.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<IF:$<CONFIG:Debug>,${SOXR_VCPKG_INSTALLED_DIR}/debug/bin/soxr.dll,${SOXR_VCPKG_INSTALLED_DIR}/bin/soxr.dll>"
        "${CHIPESTRA_ARTIFACTS_DIR}/"
)

# Native-only lifecycle/determinism tests. Compiles the implementation sources
# directly rather than linking chipestra_native.dll, so it is a self-contained
# executable. Run by the Build gate (tools/verify.ps1).
add_executable(chipestra_native_tests
    src/chipestra_api.cpp
    ${CHIPESTRA_CORE_SOURCES}
    ${CHIPESTRA_THIRDPARTY_SOURCES}
    tests/native_lifecycle_tests.cpp
    tests/resource_resolver_tests.cpp
    tests/rom_crc_search_tests.cpp
    tests/game_definition_tests.cpp
    tests/z80_adapter_tests.cpp
    tests/m68000_adapter_tests.cpp
    tests/i8039_adapter_tests.cpp
    tests/h6280_adapter_tests.cpp
    tests/m6809_adapter_tests.cpp
    tests/namco_nb1_machine_tests.cpp
    tests/namco_na1_machine_tests.cpp
    tests/rp2a03_adapter_tests.cpp
    tests/nes_apu_adapter_tests.cpp
    tests/rp2c33_adapter_tests.cpp
    tests/sh2_adapter_tests.cpp
    tests/sh7604_onchip_tests.cpp
    tests/sega32x_pwm_tests.cpp
    tests/sega32x_system_tests.cpp
    tests/sega32x_pwm_machine_tests.cpp
    tests/vrc6_adapter_tests.cpp
    tests/namco_163_adapter_tests.cpp
    tests/sunsoft_5b_adapter_tests.cpp
    tests/md_sound_adapter_tests.cpp
    tests/megadrive_machine_tests.cpp
    tests/megadrive68k_machine_tests.cpp
    tests/vrc7_adapter_tests.cpp
    tests/fds_machine_tests.cpp
    tests/nes_machine_tests.cpp
    tests/nes_mmc3_tests.cpp
    tests/nes_vrc6_tests.cpp
    tests/nes_namco163_tests.cpp
    tests/nes_vrc7_tests.cpp
    tests/nes_fme7_tests.cpp
    tests/nes_request_register_tests.cpp
    tests/hd63701_adapter_tests.cpp
    tests/gyruss_machine_tests.cpp
    tests/bubble_system_bios_tests.cpp
    tests/gyruss_reference_tests.cpp
    tests/xboard_machine_tests.cpp
    tests/outrun_machine_tests.cpp
    tests/spaceharrier_machine_tests.cpp
    tests/segapcm_board_tests.cpp
    tests/player_switch_tests.cpp
    tests/playback_fault_tests.cpp
    tests/model2_scsp_machine_tests.cpp
    tests/model3_machine_tests.cpp
    tests/outrun_reference_tests.cpp
    tests/ym2151_adapter_tests.cpp
    tests/segapcm_adapter_tests.cpp
    tests/ay8910_adapter_tests.cpp
    tests/gradius_machine_tests.cpp
    tests/k005289_adapter_tests.cpp
    tests/okim6295_adapter_tests.cpp
    tests/vapor_trail_machine_tests.cpp
    tests/vapor_trail_reference_tests.cpp
    tests/cus30_adapter_tests.cpp
    tests/dac8bitr2r_adapter_tests.cpp
    tests/dragon_spirit_machine_tests.cpp
    tests/namco_tceptor_machine_tests.cpp
    tests/cus60_machine_tests.cpp
    tests/system86_machine_tests.cpp
    tests/namco_galaga_machine_tests.cpp
    tests/namco_mappy_machine_tests.cpp
    tests/mame_route_tests.cpp
    tests/namco_pacman_machine_tests.cpp
    tests/namco_polepos_machine_tests.cpp
    tests/namco_system2_machine_tests.cpp
    tests/vlm5030_adapter_tests.cpp
    tests/gradius_reference_tests.cpp
    tests/sample_rate_converter_tests.cpp
    tests/analog_filter_tests.cpp
    tests/afterburner2_reference_tests.cpp
    tests/ym2203_adapter_tests.cpp
    tests/msm5205_adapter_tests.cpp
    tests/sf_machine_tests.cpp
    tests/cps1_machine_tests.cpp
    tests/capcom_2203_machine_tests.cpp
    tests/ay_boards_machine_tests.cpp
    tests/bionic_machine_tests.cpp
    tests/megasys1_machine_tests.cpp
    tests/model1_machine_tests.cpp
    tests/level_matching_tests.cpp
    tests/routing_timeline_tests.cpp
    tests/sf_memory_map_tests.cpp
    tests/darius_command_interface_tests.cpp
    tests/darius_machine_tests.cpp
    tests/darius_reference_tests.cpp
    tests/ym2610_adapter_tests.cpp
    tests/ninja_warriors_machine_tests.cpp
    tests/ninja_warriors_reference_tests.cpp
    tests/metalblack_machine_tests.cpp
    tests/metalblack_reference_tests.cpp
    tests/taito_ym2610_reference_tests.cpp
    tests/z80_ym2610_machine_tests.cpp
)

target_include_directories(chipestra_native_tests PRIVATE include src ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty)
target_compile_definitions(chipestra_native_tests PRIVATE CHIPESTRA_BUILD_DLL MINIZ_STATIC_DEFINE PUGIXML_NO_XPATH)

if (WIN32)
    target_link_libraries(chipestra_native_tests PRIVATE ole32 bcrypt)
endif()

if (MSVC)
    target_compile_options(chipestra_native_tests PRIVATE /W4 /EHsc /utf-8)
endif()

# Development-only diagnostic and stress tools live in tools/ with their own
# CMakeLists.txt; they are built only when that folder is present.
set(CHIPESTRA_NATIVE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(CHIPESTRA_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty")
set(CHIPESTRA_NATIVE_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}")
set(CHIPESTRA_CORE_SOURCES_ABS ${CHIPESTRA_CORE_SOURCES})
list(TRANSFORM CHIPESTRA_CORE_SOURCES_ABS PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/CMakeLists.txt")
    add_subdirectory(tools)
endif()
