// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "default_machine_catalog.h"

#include "devices/dataeast/vaportra/vapor_trail_machine.h"
#include "devices/dataeast/vaportra/vapor_trail_rom_layout.h"
#include "devices/konami/bubblesystem/bubble_system_machine.h"
#include "devices/konami/bubblesystem/bubble_system_rom_layout.h"
#include "devices/konami/gradius/gradius_machine.h"
#include "devices/konami/gradius/gradius_rom_layout.h"
#include "devices/konami/gyruss/gyruss_machine.h"
#include "devices/konami/gyruss/gyruss_rom_layout.h"
#include "devices/namco/cus60/namco_cus60_machine.h"
#include "devices/namco/system86/namco_system86_machine.h"
#include "devices/namco/dragonspirit/dragon_spirit_machine.h"
#include "devices/namco/galaga/namco_galaga_machine.h"
#include "devices/namco/tceptor/namco_tceptor_machine.h"
#include "devices/namco/pacman/namco_pacman_machine.h"
#include "devices/namco/polepos/namco_polepos_machine.h"
#include "devices/namco/mappy/namco_mappy_machine.h"
#include "devices/namco/system2/namco_system2_machine.h"
#include "devices/namco/nb1/namco_nb1_machine.h"
#include "devices/namco/na1/namco_na1_machine.h"
#include "devices/nintendo/fds/fds_machine.h"
#include "devices/sega/megadrive/megadrive_machine.h"
#include "devices/sega/megadrive/megadrive68k_machine.h"
#include "devices/sega/megadrive/sega32x_pwm_machine.h"
#include "devices/sega/megadrive/sega32x_music_machine.h"
#include "devices/nintendo/nes/nes_cartridge.h"
#include "devices/nintendo/nes/nes_machine.h"
#include "devices/namco/dragonspirit/dragon_spirit_rom_layout.h"
#include "devices/sega/spaceharrier/spaceharrier_machine.h"
#include "devices/sega/spaceharrier/spaceharrier_rom_layout.h"
#include "devices/sega/outrun/outrun_machine.h"
#include "devices/sega/outrun/outrun_rom_layout.h"
#include "devices/sega/pcmboard/segapcm_board_machine.h"
#include "devices/sega/xboard/xboard_machine.h"
#include "devices/sega/xboard/xboard_rom_layout.h"
#include "devices/capcom/bionicc/bionic_commando_machine.h"
#include "devices/capcom/c1942/capcom_1942_machine.h"
#include "devices/capcom/cps1/cps1_machine.h"
#include "devices/konami/timeplt/timeplt_machine.h"
#include "devices/capcom/ym2203x2/capcom_2203_machine.h"
#include "devices/jaleco/megasys1/megasys1_machine.h"
#include "devices/capcom/sf/sf_machine.h"
#include "devices/capcom/sf/sf_rom_layout.h"
#include "devices/sega/model1/model1_machine.h"
#include "devices/sega/model2/model2_scsp_machine.h"
#include "devices/sega/model3/model3_machine.h"
#include "devices/taito/darius/darius_machine.h"
#include "devices/taito/darius/darius_rom_layout.h"
#include "devices/taito/metalblk/metalblack_rom_layout.h"
#include "devices/taito/ninjaw/ninja_warriors_machine.h"
#include "devices/taito/ninjaw/ninja_warriors_rom_layout.h"
#include "devices/z80_ym2610/z80_ym2610_machine.h"
#include "test_machine.h"

#include <array>
#include <tuple>

namespace {

MachineRegistry BuildDefaultRegistry() {
    MachineRegistry registry;

    MachineDefinition test_machine_def;
    test_machine_def.Id = MachineId("TEST_MACHINE");
    test_machine_def.DisplayName = "Test Machine (synthetic, no ROM)";
    test_machine_def.Category = MachineCategory::Arcade;
    test_machine_def.Manufacturer = "Chipestra (synthetic)";
    test_machine_def.Variants.push_back(MachineVariant{VariantId("STANDARD"), "Standard"});
    // Many-channel fixtures for the Channel Meter UI (the real boards have at most 33 channels today).
    test_machine_def.Variants.push_back(MachineVariant{VariantId("CH66"), "66 channels"});
    test_machine_def.Variants.push_back(MachineVariant{VariantId("CH130"), "130 channels"});
    // No RequiredResources: TestMachine needs no ROM by design.
    test_machine_def.Factory = [](const VariantId& variant, const MachineResources&) -> std::unique_ptr<IMachine> {
        if (variant.Value() == "CH66") {
            return std::make_unique<TestMachine>(66);
        }
        if (variant.Value() == "CH130") {
            return std::make_unique<TestMachine>(130);
        }
        return std::make_unique<TestMachine>();
    };
    registry.Register(std::move(test_machine_def));

    MachineDefinition xboard_def;
    xboard_def.Id = MachineId("SEGA_XBOARD");
    xboard_def.DisplayName = "X-Board";
    xboard_def.Category = MachineCategory::Arcade;
    xboard_def.Manufacturer = "Sega";
    xboard_def.Variants.push_back(MachineVariant{VariantId("XBOARD_BASE"), "Base"});
    // Sound ROMs are declared by the game XML, not the Machine; the resolved resources
    // arrive through `resources`. With an empty `resources` this still constructs a
    // not-yet-playable XBoardMachine (ROM buffers left empty).
    xboard_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        XBoardSoundRoms roms = AssembleXBoardSoundRoms(resources);
        return std::make_unique<XBoardMachine>(std::move(roms.Z80Program), std::move(roms.SegaPcmSamples),
                                               std::move(roms.RearZ80Program), std::move(roms.RearSegaPcmSamples));
    };
    registry.Register(std::move(xboard_def));

    MachineDefinition outrun_def;
    outrun_def.Id = MachineId("SEGA_OUTRUN");
    outrun_def.DisplayName = "Out Run";
    outrun_def.Category = MachineCategory::Arcade;
    outrun_def.Manufacturer = "Sega";
    outrun_def.Variants.push_back(MachineVariant{VariantId("OUTRUN_BASE"), "Base"});
    // The same board in the games that run on it after Out Run (Super Hang-On, Turbo OutRun).
    outrun_def.Variants.push_back(MachineVariant{VariantId("SHANGON_BOARD"), "Super Hang-On"});
    outrun_def.Variants.push_back(MachineVariant{VariantId("TOUTRUN_BOARD"), "Turbo OutRun"});
    // Enduro Racer's version with a YM2151: a Z80, a YM2151 and a SegaPCM (in MAME, segahang.cpp
    // sound_board_2151, with the routes 0.30 and 0.70).
    outrun_def.Variants.push_back(MachineVariant{VariantId("ENDUROR_YM2151"), "Enduro Racer (YM2151)"});
    // Same pattern as SEGA_XBOARD: the game XML declares the resources
    // ("soundcpu"/"pcm1".."pcm6"); an empty `resources` constructs a
    // not-yet-playable OutRunMachine.
    outrun_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        // Super Hang-On's main processor writes eight bytes at each frame (the request or 0x80, then the engine's
        // values); Turbo OutRun's writes one value about every 7.9 ms. The sound programs rely on that rhythm.
        static constexpr SegaPcmBoardConfig kSuperHangOn{4'000'000, false, SegaPcmDeviceAdapter::kBank512, 0x10000,
                                                         192000, 66'611, 8, 184, 0x80};
        static constexpr SegaPcmBoardConfig kTurboOutRun{4'000'000, false, SegaPcmDeviceAdapter::kBank512, 0x10000,
                                                         192000 / 4, 31'740, 1, 0, 0x00};
        // Enduro Racer's main processor writes eight bytes at each frame, the request or 0x80 first, 97 Z80 cycles
        // apart (measured in a recording of the original board; the engine's values, the other seven, are left at 0).
        static constexpr SegaPcmBoardConfig kEnduroRacer{4'000'000, true, SegaPcmDeviceAdapter::kBank512, 0x10000,
                                                         192000 / 4, 66'705, 8, 97, 0x80};
        if (variant == VariantId("ENDUROR_YM2151")) return SegaPcmBoardMachine::Create(kEnduroRacer, resources);
        if (variant == VariantId("SHANGON_BOARD")) return SegaPcmBoardMachine::Create(kSuperHangOn, resources);
        if (variant == VariantId("TOUTRUN_BOARD")) return SegaPcmBoardMachine::Create(kTurboOutRun, resources);
        OutRunSoundRoms roms = AssembleOutRunSoundRoms(resources);
        return std::make_unique<OutRunMachine>(std::move(roms.Z80Program), std::move(roms.SegaPcmSamples));
    };
    registry.Register(std::move(outrun_def));

    MachineDefinition yboard_def;
    yboard_def.Id = MachineId("SEGA_YBOARD");
    yboard_def.DisplayName = "Y-Board";
    yboard_def.Category = MachineCategory::Arcade;
    yboard_def.Manufacturer = "Sega";
    yboard_def.Variants.push_back(MachineVariant{VariantId("YBOARD_BASE"), "Base"});
    yboard_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        // 32.2159 MHz / 8; the YM2151's interrupt is wired; 12M banks with the mask 0xF8.
        static constexpr SegaPcmBoardConfig kYBoard{4'026'988, true, SegaPcmDeviceAdapter::kBank12M | (0xF8 << 16), 0x80000,
                                                    192000 / 4};
        return SegaPcmBoardMachine::Create(kYBoard, resources);
    };
    registry.Register(std::move(yboard_def));

    MachineDefinition spaceharrier_def;
    spaceharrier_def.Id = MachineId("SEGA_SPACEHARRIER");
    spaceharrier_def.DisplayName = "Space Harrier";
    spaceharrier_def.Category = MachineCategory::Arcade;
    spaceharrier_def.Manufacturer = "Sega";
    spaceharrier_def.Variants.push_back(MachineVariant{VariantId("SPACEHARRIER_BASE"), "Base"});
    // The same sound board for drivers that restart a YM2203 timer in its interrupt handler
    // (Hang-On): the chips are brought up to the Z80 every few cycles, so the interrupt is not late.
    spaceharrier_def.Variants.push_back(MachineVariant{VariantId("HANGON_BASE"), "Hang-On"});
    // The game XML declares "soundcpu0"/"soundcpu1" and "pcm1"/"pcm2"; an empty `resources`
    // constructs a not-yet-playable SpaceHarrierMachine.
    spaceharrier_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        SpaceHarrierSoundRoms roms = AssembleSpaceHarrierSoundRoms(resources);
        auto machine = std::make_unique<SpaceHarrierMachine>(std::move(roms.Z80Program), std::move(roms.SegaPcmSamples));
        if (variant.Value() == "HANGON_BASE") {
            machine->SetRunSliceCycles(SpaceHarrierMachine::kTimerRunSliceCycles);
        }
        return machine;
    };
    registry.Register(std::move(spaceharrier_def));

    MachineDefinition gradius_def;
    gradius_def.Id = MachineId("KONAMI_GX400");
    // "GX400" names the Mask ROM/GX400 revision this Machine targets, as opposed to the
    // original Bubble System revision. The MachineId is kept as is.
    gradius_def.DisplayName = "GX400";
    gradius_def.Category = MachineCategory::Arcade;
    gradius_def.Manufacturer = "Konami";
    gradius_def.Variants.push_back(MachineVariant{VariantId("GX400_BASE"), "Base"});
    // The game XML declares "soundcpu"/"wave0"/"wave1" and the main 68000 ROMs
    // ("maincpu_hi"/"maincpu_lo"/"maindata_hi"/"maindata_lo"). An entirely empty
    // `resources` constructs a not-yet-playable GradiusMachine. A non-empty `resources`
    // missing the main-CPU names makes AssembleGradiusMainCpuRoms() throw
    // std::runtime_error (an incomplete game XML must fail loudly), which
    // chipestra_load_machine turns into CHIPESTRA_E_INTERNAL.
    gradius_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        GradiusSoundRoms roms = AssembleGradiusSoundRoms(resources);
        GradiusMainCpuRoms mainRoms = AssembleGradiusMainCpuRoms(resources);
        return std::make_unique<GradiusMachine>(std::move(roms.Z80Program), std::move(roms.K005289WaveformProm),
                                                  std::move(mainRoms.MainProgram), std::move(mainRoms.MainData));
    };
    registry.Register(std::move(gradius_def));

    MachineDefinition bubblesystem_def;
    bubblesystem_def.Id = MachineId("KONAMI_BUBBLESYSTEM_GRADIUS");
    // Distinct from KONAMI_GX400 (the GX400/Mask ROM revision): this is the
    // real Bubble System mainboard (BubbleSystemMachine). The display name is the board
    // itself (K005297 bubble memory controller; many game cartridges share it), not a game.
    bubblesystem_def.DisplayName = "Bubble System";
    bubblesystem_def.Category = MachineCategory::Arcade;
    bubblesystem_def.Manufacturer = "Konami";
    bubblesystem_def.Variants.push_back(MachineVariant{VariantId("BUBBLESYSTEM_GRADIUS_BASE"), "Base"});
    // BIOS-only: the bare mainboard in its bubble-memory warm-up phase - no cartridge,
    // no 68000 execution; the BIOS sound Z80 alone plays the countdown and morning music.
    // A variant of the same Machine, not a new MachineId.
    bubblesystem_def.Variants.push_back(MachineVariant{VariantId("BUBBLESYSTEM_BIOS_BASE"), "BIOS only (no cartridge)"});
    // The game XML declares "soundcpu"/"wave0"/"wave1" plus "bootcode"/"bubblememory"
    // (main-CPU side). AssembleBubbleSystemMainCpuRoms() throws std::runtime_error if
    // `resources` is non-empty but missing "bootcode"/"bubblememory".
    bubblesystem_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        BubbleSystemSoundRoms soundRoms = AssembleBubbleSystemSoundRoms(resources);
        if (variant.Value() == "BUBBLESYSTEM_BIOS_BASE") {
            // No boot program / cartridge: the main 68000 never runs in this configuration
            // (BubbleSystemBoardMode::BiosOnly), so those resources are neither needed
            // nor validated.
            return std::make_unique<BubbleSystemMachine>(std::move(soundRoms.Z80Program),
                                                           std::move(soundRoms.K005289WaveformProm),
                                                           std::vector<std::uint8_t>{}, std::vector<std::uint8_t>{},
                                                           BubbleSystemBoardMode::BiosOnly);
        }
        BubbleSystemMainCpuRoms mainRoms = AssembleBubbleSystemMainCpuRoms(resources);
        return std::make_unique<BubbleSystemMachine>(std::move(soundRoms.Z80Program),
                                                       std::move(soundRoms.K005289WaveformProm),
                                                       std::move(mainRoms.BootCode), std::move(mainRoms.BubbleMemory));
    };
    registry.Register(std::move(bubblesystem_def));

    MachineDefinition gyruss_def;
    gyruss_def.Id = MachineId("KONAMI_GYRUSS");
    gyruss_def.DisplayName = "Gyruss";
    gyruss_def.Category = MachineCategory::Arcade;
    gyruss_def.Manufacturer = "Konami";
    gyruss_def.Variants.push_back(MachineVariant{VariantId("GYRUSS_BASE"), "Base"});
    // The game XML declares "soundcpu"/"audio2"; an entirely empty `resources`
    // constructs a not-yet-playable GyrussMachine.
    gyruss_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        GyrussSoundRoms roms = AssembleGyrussSoundRoms(resources);
        return std::make_unique<GyrussMachine>(std::move(roms.Z80Program), std::move(roms.I8039Program));
    };
    registry.Register(std::move(gyruss_def));

    MachineDefinition darius_def;
    darius_def.Id = MachineId("TAITO_DARIUS");
    darius_def.DisplayName = "Darius";
    darius_def.Category = MachineCategory::Arcade;
    darius_def.Manufacturer = "Taito";
    darius_def.Variants.push_back(MachineVariant{VariantId("DARIUS_BASE"), "Base"});
    // The game XML declares "soundcpu"/"adpcm"; an empty `resources` constructs a
    // not-yet-playable DariusMachine.
    darius_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        DariusSoundRoms roms = AssembleDariusSoundRoms(resources);
        return std::make_unique<DariusMachine>(std::move(roms.AudioCpuProgram), std::move(roms.AdpcmProgram));
    };
    registry.Register(std::move(darius_def));

    MachineDefinition sf_def;
    sf_def.Id = MachineId("CAPCOM_68000");
    sf_def.DisplayName = "68000 Based";
    sf_def.Category = MachineCategory::Arcade;
    sf_def.Manufacturer = "Capcom";
    sf_def.Variants.push_back(MachineVariant{VariantId("SF_BASE"), "Base"});
    // The game XML declares "soundcpu"/"samples0"/"samples1"; an empty `resources` constructs a
    // not-yet-playable SfMachine.
    sf_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        SfSoundRoms roms = AssembleSfSoundRoms(resources);
        return std::make_unique<SfMachine>(std::move(roms.AudioCpuProgram), std::move(roms.SamplesProgram));
    };
    registry.Register(std::move(sf_def));

    MachineDefinition cps1_def;
    cps1_def.Id = MachineId("CAPCOM_CPS1");
    cps1_def.DisplayName = "CPS-1";
    cps1_def.Category = MachineCategory::Arcade;
    cps1_def.Manufacturer = "Capcom";
    cps1_def.Variants.push_back(MachineVariant{VariantId("CPS1_BASE"), "Base"});
    cps1_def.Variants.push_back(MachineVariant{VariantId("CPS_CHANGER"), "CPS Changer"});
    // The game XML declares "soundcpu" (the Z80's 64KB program) and the sample ROMs "oki0" and "oki1" (128KB each;
    // a board may have none).
    cps1_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        std::vector<std::uint8_t> program;
        std::vector<std::uint8_t> samples;
        if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
            program.assign(soundcpu->Data(), soundcpu->Data() + soundcpu->Size());
        }
        for (const char* name : {"oki0", "oki1"}) {
            if (const ResolvedResource* rom = resources.Find(name)) {
                samples.insert(samples.end(), rom->Data(), rom->Data() + rom->Size());
            }
        }
        const Cps1Machine::Latches latches =
            variant == VariantId("CPS_CHANGER") ? Cps1Machine::Latches::Changer : Cps1Machine::Latches::Arcade;
        return std::make_unique<Cps1Machine>(std::move(program), std::move(samples), latches);
    };
    registry.Register(std::move(cps1_def));

    // The boards with a Z80 and two YM2203. The game XML declares "soundcpu" (the Z80's 32KB program).
    struct Capcom2203Board {
        const char* id;
        const char* name;
        const char* variant;
        const Capcom2203Machine::Board* board;
    };
    for (const Capcom2203Board& entry :
         {Capcom2203Board{"CAPCOM_1943", "1943", "1943_BASE", &Capcom2203Machine::kBoard1943},
          Capcom2203Board{"CAPCOM_GNG", "Ghosts'n Goblins", "GNG_BASE", &Capcom2203Machine::kBoardGng},
          Capcom2203Board{"CAPCOM_LWINGS", "Legendary Wings", "LWINGS_BASE", &Capcom2203Machine::kBoardLwings}}) {
        MachineDefinition def;
        def.Id = MachineId(entry.id);
        def.DisplayName = entry.name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Capcom";
        def.Variants.push_back(MachineVariant{VariantId(entry.variant), "Base"});
        const Capcom2203Machine::Board* board = entry.board;
        def.Factory = [board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> program;
            if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
                program.assign(soundcpu->Data(), soundcpu->Data() + soundcpu->Size());
            }
            return std::make_unique<Capcom2203Machine>(*board, std::move(program));
        };
        registry.Register(std::move(def));
    }

    // The game XML declares "soundcpu" (the Z80's program).
    MachineDefinition timeplt_def;
    timeplt_def.Id = MachineId("KONAMI_TIMEPILOT");
    timeplt_def.DisplayName = "Time Pilot";
    timeplt_def.Category = MachineCategory::Arcade;
    timeplt_def.Manufacturer = "Konami";
    timeplt_def.Variants.push_back(MachineVariant{VariantId("TIMEPILOT_BASE"), "Base"});
    timeplt_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        std::vector<std::uint8_t> program;
        if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
            program.assign(soundcpu->Data(), soundcpu->Data() + soundcpu->Size());
        }
        return std::make_unique<TimePilotMachine>(std::move(program));
    };
    registry.Register(std::move(timeplt_def));

    // "soundcpu" (the Z80's program) and "irqprom" (the interrupt timing PROM).
    MachineDefinition c1942_def;
    c1942_def.Id = MachineId("CAPCOM_1942");
    c1942_def.DisplayName = "1942";
    c1942_def.Category = MachineCategory::Arcade;
    c1942_def.Manufacturer = "Capcom";
    c1942_def.Variants.push_back(MachineVariant{VariantId("1942_BASE"), "Base"});
    c1942_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        std::vector<std::uint8_t> program;
        std::vector<std::uint8_t> prom;
        if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
            program.assign(soundcpu->Data(), soundcpu->Data() + soundcpu->Size());
        }
        if (const ResolvedResource* irq = resources.Find("irqprom")) {
            prom.assign(irq->Data(), irq->Data() + irq->Size());
        }
        return std::make_unique<Capcom1942Machine>(std::move(program), std::move(prom));
    };
    registry.Register(std::move(c1942_def));

    MachineDefinition bionic_def;
    bionic_def.Id = MachineId("CAPCOM_BIONICC");
    bionic_def.DisplayName = "Bionic Commando";
    bionic_def.Category = MachineCategory::Arcade;
    bionic_def.Manufacturer = "Capcom";
    bionic_def.Variants.push_back(MachineVariant{VariantId("BIONICC_BASE"), "Base"});
    bionic_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        std::vector<std::uint8_t> program;
        if (const ResolvedResource* soundcpu = resources.Find("soundcpu")) {
            program.assign(soundcpu->Data(), soundcpu->Data() + soundcpu->Size());
        }
        return std::make_unique<BionicCommandoMachine>(std::move(program));
    };
    registry.Register(std::move(bionic_def));

    MachineDefinition ms1_def;
    ms1_def.Id = MachineId("JALECO_MEGASYS1");
    ms1_def.DisplayName = "Mega System 1";
    ms1_def.Category = MachineCategory::Arcade;
    ms1_def.Manufacturer = "Jaleco";
    ms1_def.Variants.push_back(MachineVariant{VariantId("MEGASYS1A_BASE"), "Type A"});
    // The game XML declares the sound CPU's program as two byte lanes ("sndcpu_even", "sndcpu_odd") and the samples of
    // the two M6295 as "oki1a"/"oki1b" and "oki2a"/"oki2b" (the "b" files are optional).
    ms1_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        std::vector<std::uint8_t> program(Megasys1Machine::kProgramSize, 0);
        const ResolvedResource* even = resources.Find("sndcpu_even");
        const ResolvedResource* odd = resources.Find("sndcpu_odd");
        for (std::size_t i = 0; i < program.size() / 2; ++i) {
            if (even != nullptr && i < even->Size()) program[2 * i] = even->Data()[i];
            if (odd != nullptr && i < odd->Size()) program[2 * i + 1] = odd->Data()[i];
        }
        const auto samples = [&resources](const char* first, const char* second) {
            std::vector<std::uint8_t> rom;
            for (const char* name : {first, second}) {
                if (const ResolvedResource* part = resources.Find(name)) {
                    rom.insert(rom.end(), part->Data(), part->Data() + part->Size());
                }
            }
            return rom;
        };
        return std::make_unique<Megasys1Machine>(std::move(program), samples("oki1a", "oki1b"),
                                                 samples("oki2a", "oki2b"));
    };
    registry.Register(std::move(ms1_def));

    MachineDefinition model1_def;
    model1_def.Id = MachineId("SEGA_MODEL1");
    model1_def.DisplayName = "Model 1";
    model1_def.Category = MachineCategory::Arcade;
    model1_def.Manufacturer = "Sega";
    model1_def.Variants.push_back(MachineVariant{VariantId("MODEL1_BASE"), "Base"});
    // The game XML declares "sndcpu0" (and "sndcpu1"), the sample ROM halves and the <driver> element; an empty `resources`
    // constructs a not-yet-playable Model1Machine.
    model1_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        Model1MachineInputs inputs = AssembleModel1MachineInputs(resources);
        auto machine = std::make_unique<Model1Machine>(std::move(inputs.program), std::move(inputs.pcm1), std::move(inputs.pcm2),
                                                       std::move(inputs.driver));
        machine->SetAlignTimeAfterWarmup(true);
        return machine;
    };
    registry.Register(std::move(model1_def));

    // The Model 2 games that carry the Model 1 sound board (68000, two MultiPCM, YM3438): the same Machine under the
    // name of the main board.
    MachineDefinition model2_def;
    model2_def.Id = MachineId("SEGA_MODEL2");
    model2_def.DisplayName = "Model 2";
    model2_def.Category = MachineCategory::Arcade;
    model2_def.Manufacturer = "Sega";
    model2_def.Variants.push_back(MachineVariant{VariantId("MODEL2_M1AUDIO"), "Model 1 sound board"});
    model2_def.Variants.push_back(MachineVariant{VariantId("MODEL2_SCSP"), "SCSP sound board"});
    model2_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        if (variant.Value() == "MODEL2_SCSP") {
            Model2ScspMachineInputs scspInputs = AssembleModel2ScspMachineInputs(resources);
            return std::make_unique<Model2ScspMachine>(std::move(scspInputs.program), std::move(scspInputs.samples), std::move(scspInputs.driver));
        }
        Model1MachineInputs inputs = AssembleModel1MachineInputs(resources);
        auto machine = std::make_unique<Model1Machine>(std::move(inputs.program), std::move(inputs.pcm1), std::move(inputs.pcm2),
                                                       std::move(inputs.driver));
        machine->SetAlignTimeAfterWarmup(true);
        return machine;
    };
    registry.Register(std::move(model2_def));

    // The Model 3 sound board (68000, two SCSP) and, for some games, a digital sound board with MPEG music.
    MachineDefinition model3_def;
    model3_def.Id = MachineId("SEGA_MODEL3");
    model3_def.DisplayName = "Model 3";
    model3_def.Category = MachineCategory::Arcade;
    model3_def.Manufacturer = "Sega";
    model3_def.Variants.push_back(MachineVariant{VariantId("MODEL3_SCSP"), "SCSP sound board"});
    model3_def.Variants.push_back(MachineVariant{VariantId("MODEL3_DSB1"), "SCSP sound board with the Z80 digital sound board"});
    model3_def.Variants.push_back(MachineVariant{VariantId("MODEL3_DSB2"), "SCSP sound board with the 68000 digital sound board"});
    model3_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        Model3Dsb dsb = Model3Dsb::None;
        if (variant.Value() == "MODEL3_DSB1") dsb = Model3Dsb::Z80;
        else if (variant.Value() == "MODEL3_DSB2") dsb = Model3Dsb::M68k;
        Model3MachineInputs inputs = AssembleModel3MachineInputs(resources, dsb);
        return std::make_unique<Model3Machine>(std::move(inputs.program), std::move(inputs.samples), std::move(inputs.driver), dsb,
                                               std::move(inputs.dsbProgram), std::move(inputs.mpegRom));
    };
    registry.Register(std::move(model3_def));

    MachineDefinition ninjaw_def;
    ninjaw_def.Id = MachineId("TAITO_NINJAWARRIORS");
    ninjaw_def.DisplayName = "The Ninja Warriors";
    ninjaw_def.Category = MachineCategory::Arcade;
    ninjaw_def.Manufacturer = "Taito";
    ninjaw_def.Variants.push_back(MachineVariant{VariantId("NINJAWARRIORS_BASE"), "Base"});
    // The game XML declares "soundcpu"/"adpcma1"/"adpcma2"/"adpcma3"/"adpcmb"; an empty
    // `resources` constructs a not-yet-playable NinjaWarriorsMachine.
    ninjaw_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        NinjaWarriorsSoundRoms roms = AssembleNinjaWarriorsSoundRoms(resources);
        return std::make_unique<NinjaWarriorsMachine>(std::move(roms.AudioCpuProgram), std::move(roms.AdpcmASamples),
                                                       std::move(roms.AdpcmBSamples));
    };
    registry.Register(std::move(ninjaw_def));

    MachineDefinition metalblack_def;
    // "TAITO_F2SYSTEM" names the shared board family (Taito F2 System), not one game:
    // several games' <game machine="..."> XML can point at it, and the Library groups
    // them by DisplayName.
    metalblack_def.Id = MachineId("TAITO_F2SYSTEM");
    metalblack_def.DisplayName = "F2 System";
    metalblack_def.Category = MachineCategory::Arcade;
    metalblack_def.Manufacturer = "Taito";
    metalblack_def.Variants.push_back(MachineVariant{VariantId("METALBLACK_BASE"), "Base"});
    // Metal Black (Taito F2 System) is played through NinjaWarriorsMachine with the F2 System
    // mix (chip left to the left speaker, chip right to the right speaker). The ROM assembly differs (ADPCM-A is one
    // 1MB file, not three 512KB files).
    metalblack_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        NinjaWarriorsSoundRoms roms = AssembleMetalBlackSoundRoms(resources);
        return std::make_unique<NinjaWarriorsMachine>(std::move(roms.AudioCpuProgram),
                                                       std::move(roms.AdpcmASamples), std::move(roms.AdpcmBSamples),
                                                       NinjaWarriorsMachine::Mix::TaitoF2);
    };
    registry.Register(std::move(metalblack_def));

    // The other Taito boards with a Z80, a YM2610 and a TC0140SYT. The route gains are those of the MAME machine
    // configurations; the bank mask is the size of the sound program.
    const auto addTaito = [&registry](const char* id, const char* variant, const char* name,
                                      NinjaWarriorsMachine::Board board) {
        MachineDefinition def;
        def.Id = MachineId(id);
        def.DisplayName = name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Taito";
        def.Variants.push_back(MachineVariant{VariantId(variant), "Base"});
        def.Factory = [board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            NinjaWarriorsSoundRoms roms = AssembleTaitoYm2610SoundRoms(resources);
            NinjaWarriorsMachine::Board built = board;
            if (roms.AudioCpuProgram.size() == 0x20000) built.bankMask = 0x07;
            return std::make_unique<NinjaWarriorsMachine>(std::move(roms.AudioCpuProgram),
                                                           std::move(roms.AdpcmASamples),
                                                           std::move(roms.AdpcmBSamples), built);
        };
        registry.Register(std::move(def));
    };
    using TaitoMix = NinjaWarriorsMachine::Mix;
    addTaito("TAITO_AIRSYSTEM", "AIRSYSTEM_BASE", "Air System", {TaitoMix::Mono, 0.60f, 0.90f, false, 0x03, -1, 0xEF});
    addTaito("TAITO_BSYSTEM", "BSYSTEM_BASE", "B System", {TaitoMix::Mono, 1.0f, 0.75f, false, 0x03, -1, 0xEF});
    addTaito("TAITO_HSYSTEM", "HSYSTEM_BASE", "H System", {TaitoMix::Mono, 1.0f, 0.75f, false, 0x03, -1, 0xEF});
    addTaito("TAITO_LSYSTEM", "LSYSTEM_BASE", "L System", {TaitoMix::Mono, 1.0f, 0.75f, false, 0x03, -1, 0xEF});
    // The rotary switch read by the sound program selects the separation; 0x07 ("maximum") is the factory setting.
    addTaito("TAITO_OTHUNDER", "OTHUNDER_BASE", "Operation Thunderbolt",
             {TaitoMix::Othunder, 1.0f, 0.75f, false, 0x03, 0x07, 0xEF});

    // The Z System games differ in the route gain of the YM2610, 1.0 (Chase H.Q.) or 2.0 (Continental Circus, Night
    // Striker), so each has its variant.
    MachineDefinition zsystem_def;
    zsystem_def.Id = MachineId("TAITO_ZSYSTEM");
    zsystem_def.DisplayName = "Z System";
    zsystem_def.Category = MachineCategory::Arcade;
    zsystem_def.Manufacturer = "Taito";
    zsystem_def.Variants.push_back(MachineVariant{VariantId("ZSYSTEM_BASE"), "Base"});
    zsystem_def.Variants.push_back(MachineVariant{VariantId("ZSYSTEM_GAIN2"), "Route gain 2"});
    zsystem_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        NinjaWarriorsSoundRoms roms = AssembleTaitoYm2610SoundRoms(resources);
        NinjaWarriorsMachine::Board board{NinjaWarriorsMachine::Mix::TaitoZ, 1.0f, 0.0f, false, 0x03, -1, 0xEF};
        if (variant == VariantId("ZSYSTEM_GAIN2")) board.chipRoute = 2.0f;
        if (roms.AudioCpuProgram.size() == 0x20000) board.bankMask = 0x07;
        return std::make_unique<NinjaWarriorsMachine>(std::move(roms.AudioCpuProgram), std::move(roms.AdpcmASamples),
                                                       std::move(roms.AdpcmBSamples), board);
    };
    registry.Register(std::move(zsystem_def));

    // Boards with a Z80 and a YM2610 on the Z80's I/O ports. The routes are those of the MAME machine
    // configurations; the mono ones send every chip output to both speakers.
    const auto addZ80Ym2610 = [&registry](const char* id, const char* variant, const char* name,
                                          const char* manufacturer, Z80Ym2610Machine::Board board) {
        MachineDefinition def;
        def.Id = MachineId(id);
        def.DisplayName = name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = manufacturer;
        def.Variants.push_back(MachineVariant{VariantId(variant), "Base"});
        def.Factory = [board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            NinjaWarriorsSoundRoms roms = AssembleTaitoYm2610SoundRoms(resources);
            // A board with no separate ADPCM-B ROM reads those samples from the ADPCM-A ROMs.
            if (roms.AdpcmBSamples.empty()) roms.AdpcmBSamples = roms.AdpcmASamples;
            Z80Ym2610Machine::Board withBoot = board;
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!Z80Ym2610Machine::ParseBootCommands(
                        std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), withBoot.bootCommands,
                        &error)) {
                    throw std::runtime_error("Z80 + YM2610 board: " + error);
                }
            }
            return std::make_unique<Z80Ym2610Machine>(std::move(roms.AudioCpuProgram), std::move(roms.AdpcmASamples),
                                                      std::move(roms.AdpcmBSamples), withBoot);
        };
        registry.Register(std::move(def));
    };
    using Z80Map = Z80Ym2610Machine::Map;
    addZ80Ym2610("SNK_NEOGEO", "NEOGEO_BASE", "Neo Geo", "SNK",
                 {Z80Map::NeoGeo, 4'000'000, {0.98f, 0.0f, 0.0f, 0.98f, 0.84f, 0.84f}});
    addZ80Ym2610("PSIKYO_GUNBIRD", "GUNBIRD_BASE", "Gunbird", "Psikyo",
                 {Z80Map::Psikyo, 8'000'000, {0.55f, 0.55f, 0.55f, 0.55f, 0.55f, 0.55f}});
    // MAME 0.289 lists the FM routes of this board crossed, unlike every other board of the same driver; the usual
    // wiring (left to left, right to right) is used.
    addZ80Ym2610("VSYSTEM_AEROFIGHTERS", "AEROFIGHTERS_BASE", "Aero Fighters", "Video System",
                 {Z80Map::VideoSystem, 4'000'000, {1.0f, 0.0f, 0.0f, 1.0f, 0.75f, 0.75f}});

    MachineDefinition vaportrail_def;
    vaportrail_def.Id = MachineId("DATAEAST_VAPORTRAIL");
    vaportrail_def.DisplayName = "Caveman Ninja Hardware";
    vaportrail_def.Category = MachineCategory::Arcade;
    vaportrail_def.Manufacturer = "Data East";
    vaportrail_def.Variants.push_back(MachineVariant{VariantId("VAPORTRAIL_BASE"), "Base"});
    // The game XML declares "soundcpu"/"oki1"/"oki2"; an entirely empty `resources`
    // constructs a not-yet-playable VaporTrailMachine.
    vaportrail_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        VaporTrailSoundRoms roms = AssembleVaporTrailSoundRoms(resources);
        return std::make_unique<VaporTrailMachine>(std::move(roms.SoundCpuProgram), std::move(roms.Oki1Program),
                                                    std::move(roms.Oki2Program));
    };
    registry.Register(std::move(vaportrail_def));

    MachineDefinition dragonspirit_def;
    // Board-based id: Namco System 1 is shared by many titles beyond Dragon Spirit, so the
    // MachineId/DisplayName name the board. A further System 1 title's XML only needs
    // machine="NAMCO_SYSTEM1" variant="SYSTEM1_BASE" and its own soundcpu0/soundcpu1 resources.
    dragonspirit_def.Id = MachineId("NAMCO_SYSTEM1");
    dragonspirit_def.DisplayName = "System 1";
    dragonspirit_def.Category = MachineCategory::Arcade;
    dragonspirit_def.Manufacturer = "Namco";
    dragonspirit_def.Variants.push_back(MachineVariant{VariantId("SYSTEM1_BASE"), "Base"});
    // The game XML declares "soundcpu0"/"soundcpu1"; an entirely empty `resources`
    // constructs a not-yet-playable DragonSpiritMachine.
    dragonspirit_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        DragonSpiritSoundRoms roms = AssembleDragonSpiritSoundRoms(resources);
        return std::make_unique<DragonSpiritMachine>(std::move(roms.SoundCpuProgram), std::move(roms.McuProgram),
                                                      std::move(roms.VoiceRom));
    };
    registry.Register(std::move(dragonspirit_def));

    // The Namco boards whose sound is one HD63701V0 (CUS60) and one CUS30: each XML declares "mcu" (the MCU's
    // internal ROM) and "mcusub" (its sub-program ROM); an empty `resources` constructs a not-yet-playable Machine.
    struct Cus60Board {
        const char* id;
        const char* display_name;
        const char* variant;
        NamcoCus60Machine::Board board;
    };
    static constexpr Cus60Board kCus60Boards[] = {
        {"NAMCO_PACLAND", "Pac-Land", "PACLAND_BASE", NamcoCus60Machine::Board::PacLand},
        {"NAMCO_SKYKID", "Sky Kid", "SKYKID_BASE", NamcoCus60Machine::Board::SkyKid},
        {"NAMCO_BARADUKE", "Baraduke", "BARADUKE_BASE", NamcoCus60Machine::Board::Baraduke},
    };
    for (const Cus60Board& entry : kCus60Boards) {
        MachineDefinition def;
        def.Id = MachineId(entry.id);
        def.DisplayName = entry.display_name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId(entry.variant), "Base"});
        const NamcoCus60Machine::Board board = entry.board;
        def.Factory = [board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> internal_rom;
            std::vector<std::uint8_t> sub_rom;
            if (const ResolvedResource* mcu = resources.Find("mcu")) internal_rom.assign(mcu->Data(), mcu->Data() + mcu->Size());
            if (const ResolvedResource* sub = resources.Find("mcusub")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            return std::make_unique<NamcoCus60Machine>(board, std::move(internal_rom), std::move(sub_rom));
        };
        registry.Register(std::move(def));
    }

    // The Namco System 86 sound hardware: "mcu" (the MCU's internal ROM), "mcusub" (its 32 KB sub-program ROM) and
    // "pcm0" to "pcm7" (the sample player's 64 KB blocks, optional; block N sits at N * 0x10000).
    struct System86Board {
        const char* id;
        const char* display_name;
        const char* variant;
        NamcoSystem86Machine::Board board;
    };
    static constexpr System86Board kSystem86Boards[] = {
        {"NAMCO_SYSTEM86_GENPEI", "System 86", "GENPEITD_BASE", NamcoSystem86Machine::Board::GenpeiTomaDen},
        {"NAMCO_SYSTEM86_RTHUNDER", "System 86", "RTHUNDER_BASE", NamcoSystem86Machine::Board::RollingThunder},
    };
    for (const System86Board& entry : kSystem86Boards) {
        MachineDefinition def;
        def.Id = MachineId(entry.id);
        def.DisplayName = entry.display_name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId(entry.variant), "Base"});
        const NamcoSystem86Machine::Board board = entry.board;
        def.Factory = [board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> internal_rom;
            std::vector<std::uint8_t> sub_rom;
            std::vector<std::uint8_t> pcm_rom(NamcoSystem86Machine::kPcmRomSize, 0);
            if (const ResolvedResource* mcu = resources.Find("mcu")) internal_rom.assign(mcu->Data(), mcu->Data() + mcu->Size());
            if (const ResolvedResource* sub = resources.Find("mcusub")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            for (std::size_t block = 0; block < 8; ++block) {
                if (const ResolvedResource* pcm = resources.Find("pcm" + std::to_string(block))) {
                    const std::size_t size = std::min<std::size_t>(pcm->Size(), NamcoSystem86Machine::kPcmRomSize - block * 0x10000);
                    std::copy(pcm->Data(), pcm->Data() + size, pcm_rom.begin() + static_cast<std::ptrdiff_t>(block * 0x10000));
                }
            }
            return std::make_unique<NamcoSystem86Machine>(board, std::move(internal_rom), std::move(sub_rom), std::move(pcm_rom));
        };
        registry.Register(std::move(def));
    }

    // The Namco boards of the Super Pac-Man / Mappy family: the second MC6809E runs the sound program and drives a 15XX; each
    // XML declares "sub" (that CPU's program ROM) and "namco" (the 256 byte waveform PROM).
    struct MappyBoard {
        const char* id;
        const char* display_name;
        const char* variant;
        NamcoMappyMachine::Board board;
        const char* second_variant = nullptr;  // a second board of the same system, told apart by the variant
        NamcoMappyMachine::Board second_board = NamcoMappyMachine::Board::Mappy;
    };
    static constexpr MappyBoard kMappyBoards[] = {
        {"NAMCO_SUPERPAC", "Super Pac-Man", "SUPERPAC_BASE", NamcoMappyMachine::Board::Mappy},
        {"NAMCO_MAPPY", "Mappy", "MAPPY_BASE", NamcoMappyMachine::Board::Mappy},
        {"NAMCO_GAPLUS", "Gaplus", "GAPLUS_BASE", NamcoMappyMachine::Board::Gaplus},
        {"NAMCO_LIBLRABL", "Libble Rabble", "LIBLRABL_BASE", NamcoMappyMachine::Board::Liblrabl, "TOYPOP_BASE",
         NamcoMappyMachine::Board::Toypop},
    };
    for (const MappyBoard& entry : kMappyBoards) {
        MachineDefinition def;
        def.Id = MachineId(entry.id);
        def.DisplayName = entry.display_name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId(entry.variant), "Base"});
        if (entry.second_variant != nullptr) def.Variants.push_back(MachineVariant{VariantId(entry.second_variant), entry.second_variant});
        def.Factory = [entry](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            const NamcoMappyMachine::Board board =
                entry.second_variant != nullptr && variant == VariantId(entry.second_variant) ? entry.second_board : entry.board;
            std::vector<std::uint8_t> sub_rom;
            std::vector<std::uint8_t> wave_rom;
            if (const ResolvedResource* sub = resources.Find("sub")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            if (const ResolvedResource* namco = resources.Find("namco")) wave_rom.assign(namco->Data(), namco->Data() + namco->Size());
            NamcoMappyMachine::DriverConfig driver;
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoMappyMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error))
                    throw std::runtime_error("Namco Mappy board: " + error);
            }
            return std::make_unique<NamcoMappyMachine>(std::move(sub_rom), std::move(wave_rom), driver, board);
        };
        registry.Register(std::move(def));
    }

    // The Namco boards of the Galaga family: the third Z80 runs the sound program and drives a 3-voice waveform generator;
    // each XML declares "sub2" (that CPU's program ROM) and "namco" (the 256 byte waveform PROM).
    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_DIGDUG");
        def.DisplayName = "Dig Dug";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId("DIGDUG_BASE"), "Base"});
        def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> sub_rom;
            std::vector<std::uint8_t> wave_rom;
            if (const ResolvedResource* sub = resources.Find("sub2")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            if (const ResolvedResource* namco = resources.Find("namco")) wave_rom.assign(namco->Data(), namco->Data() + namco->Size());
            NamcoGalagaMachine::DriverConfig driver;
            driver.ramBase = NamcoGalagaMachine::kRamBase;
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoGalagaMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error))
                    throw std::runtime_error("Namco Galaga board: " + error);
            }
            return std::make_unique<NamcoGalagaMachine>(std::move(sub_rom), std::move(wave_rom), driver);
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_BOSCO");
        def.DisplayName = "Bosconian";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId("BOSCO_BASE"), "Base"});
        def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> sub_rom;
            std::vector<std::uint8_t> wave_rom;
            if (const ResolvedResource* sub = resources.Find("sub2")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            if (const ResolvedResource* namco = resources.Find("namco")) wave_rom.assign(namco->Data(), namco->Data() + namco->Size());
            NamcoGalagaMachine::DriverConfig driver;
            driver.ramBase = NamcoGalagaMachine::RamStartOf(NamcoGalagaMachine::Board::Bosco);
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoGalagaMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error, NamcoGalagaMachine::Board::Bosco))
                    throw std::runtime_error("Namco Galaga board: " + error);
            }
            // The 54XX noise generator and the 52XX voice player ("mcu54", "mcu52", "voice1" to "voice3") are optional.
            NamcoGalagaMachine::McuRoms mcus;
            auto get = [&resources](const std::string& name, std::vector<std::uint8_t>& out, std::size_t at = 0) {
                if (const ResolvedResource* r = resources.Find(name)) {
                    if (out.size() < at + r->Size()) out.resize(at + r->Size(), 0);
                    std::copy(r->Data(), r->Data() + r->Size(), out.begin() + static_cast<std::ptrdiff_t>(at));
                }
            };
            get("mcu54", mcus.mcu54);
            get("mcu52", mcus.mcu52);
            get("voice1", mcus.voice, 0);
            get("voice2", mcus.voice, 0x1000);
            get("voice3", mcus.voice, 0x2000);
            return std::make_unique<NamcoGalagaMachine>(std::move(sub_rom), std::move(wave_rom), driver, NamcoGalagaMachine::Board::Bosco, std::move(mcus));
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_XEVIOUS");
        def.DisplayName = "Xevious";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId("XEVIOUS_BASE"), "Base"});
        def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            std::vector<std::uint8_t> sub_rom;
            std::vector<std::uint8_t> wave_rom;
            if (const ResolvedResource* sub = resources.Find("sub2")) sub_rom.assign(sub->Data(), sub->Data() + sub->Size());
            if (const ResolvedResource* namco = resources.Find("namco")) wave_rom.assign(namco->Data(), namco->Data() + namco->Size());
            NamcoGalagaMachine::DriverConfig driver;
            driver.ramBase = NamcoGalagaMachine::RamStartOf(NamcoGalagaMachine::Board::Xevious);
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoGalagaMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error, NamcoGalagaMachine::Board::Xevious))
                    throw std::runtime_error("Namco Galaga board: " + error);
            }
            // The 54XX noise generator ("mcu54") are optional.
            NamcoGalagaMachine::McuRoms mcus;
            auto get = [&resources](const std::string& name, std::vector<std::uint8_t>& out, std::size_t at = 0) {
                if (const ResolvedResource* r = resources.Find(name)) {
                    if (out.size() < at + r->Size()) out.resize(at + r->Size(), 0);
                    std::copy(r->Data(), r->Data() + r->Size(), out.begin() + static_cast<std::ptrdiff_t>(at));
                }
            };
            get("mcu54", mcus.mcu54);
            get("mcu52", mcus.mcu52);
            get("voice1", mcus.voice, 0);
            get("voice2", mcus.voice, 0x1000);
            get("voice3", mcus.voice, 0x2000);
            return std::make_unique<NamcoGalagaMachine>(std::move(sub_rom), std::move(wave_rom), driver, NamcoGalagaMachine::Board::Xevious, std::move(mcus));
        };
        registry.Register(std::move(def));
    }

    // The early Namco boards whose only processor is the game's Z80 (Pac-Man, New Rally-X): the program files are
    // "prg1", "prg2", ... and "namco" is the 256-byte waveform PROM.
    for (const auto& [id, variant, name, board] : {std::tuple{"NAMCO_PACMAN", "PACMAN_BASE", "Pac-Man", NamcoPacmanMachine::Board::Pacman},
                                                  std::tuple{"NAMCO_RALLYX", "RALLYX_BASE", "Rally-X", NamcoPacmanMachine::Board::Rallyx}}) {
        MachineDefinition def;
        def.Id = MachineId(id);
        def.DisplayName = name;
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId(variant), "Base"});
        def.Factory = [b = board](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            NamcoPacmanMachine::DriverConfig driver;
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoPacmanMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error))
                    throw std::runtime_error("Namco main-CPU board: " + error);
            }
            std::vector<std::vector<std::uint8_t>> files;
            for (int index = 1;; ++index) {
                const ResolvedResource* file = resources.Find("prg" + std::to_string(index));
                if (file == nullptr) break;
                files.emplace_back(file->Data(), file->Data() + file->Size());
            }
            std::vector<std::uint8_t> wave_rom;
            if (const ResolvedResource* namco = resources.Find("namco")) wave_rom.assign(namco->Data(), namco->Data() + namco->Size());
            return std::make_unique<NamcoPacmanMachine>(NamcoPacmanMachine::LayOutProgram(files, driver.splitLayout), std::move(wave_rom), driver, b);
        };
        registry.Register(std::move(def));
    }

    // Pole Position and Pole Position II: the game's Z80 with the 06XX and the custom chips' own mask ROMs ("mcu51" ..
    // "mcu54"), the engine sound ROM ("engine1", "engine2") and the 52XX's voice ROM ("voice1" .. "voice3").
    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_POLEPOS");
        def.DisplayName = "Pole Position";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId("POLEPOS_BASE"), "Base"});
        def.Variants.push_back(MachineVariant{VariantId("POLEPOS2_BASE"), "Pole Position II"});
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            NamcoPoleposMachine::DriverConfig driver;
            if (const ResolvedResource* xml = resources.Find("driver_xml")) {
                std::string error;
                if (!NamcoPacmanMachine::ParseDriverConfig(std::string(reinterpret_cast<const char*>(xml->Data()), xml->Size()), driver, &error))
                    throw std::runtime_error("Namco Pole Position board: " + error);
            }
            auto get = [&resources](const std::string& name, std::vector<std::uint8_t>& out, std::size_t at = 0) {
                if (const ResolvedResource* r = resources.Find(name)) {
                    if (out.size() < at + r->Size()) out.resize(at + r->Size(), 0);
                    std::copy(r->Data(), r->Data() + r->Size(), out.begin() + static_cast<std::ptrdiff_t>(at));
                }
            };
            NamcoPoleposMachine::Roms roms;
            get("prg1", roms.program, 0);
            get("prg2", roms.program, 0x2000);
            get("engine1", roms.engine, 0);
            get("engine2", roms.engine, 0x2000);
            get("voice1", roms.voice, 0);
            get("voice2", roms.voice, 0x2000);
            get("voice3", roms.voice, 0x4000);
            get("voice4", roms.voice, 0x6000);
            get("namco", roms.wave);
            get("mcu51", roms.mcu51);
            get("mcu52", roms.mcu52);
            get("mcu53", roms.mcu53);
            get("mcu54", roms.mcu54);
            const auto board = variant.Value() == "POLEPOS2_BASE" ? NamcoPoleposMachine::Board::Polepos2 : NamcoPoleposMachine::Board::Polepos;
            return std::make_unique<NamcoPoleposMachine>(std::move(roms), std::move(driver), board);
        };
        registry.Register(std::move(def));
    }

    MachineDefinition nes_def;
    // One variant for the cartridges whose program ROM the CPU sees fixed (NROM and CNROM): the iNES header
    // of the supplied file decides the layout, so no separate variant is needed for the two mappers.
    nes_def.Id = MachineId("NINTENDO_NES");
    nes_def.DisplayName = "NES";
    nes_def.Category = MachineCategory::Console;
    nes_def.Manufacturer = "Nintendo";
    nes_def.Variants.push_back(MachineVariant{VariantId("NES_BASE"), "Base"});
    // Without resources: a registered-but-not-playable Machine (zero-filled ROM, no routines).
    nes_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        NesMachineInputs inputs = AssembleNesMachineInputs(resources);
        return std::make_unique<NesMachine>(std::move(inputs.cartridge), std::move(inputs.driver), std::move(inputs.vrc7Instruments));
    };
    registry.Register(std::move(nes_def));

    MachineDefinition fds_def;
    // A Famicom with the Disk System RAM adapter. One variant: the sound driver's files are copied from the disk
    // image, so no BIOS is needed (see FdsMachine).
    fds_def.Id = MachineId("NINTENDO_FDS");
    fds_def.DisplayName = "Famicom Disk System";
    fds_def.Category = MachineCategory::Console;
    fds_def.Manufacturer = "Nintendo";
    fds_def.Variants.push_back(MachineVariant{VariantId("FDS_BASE"), "Base"});
    // Without resources: a registered-but-not-playable Machine (no files, no routines).
    fds_def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        FdsMachineInputs inputs = AssembleFdsMachineInputs(resources);
        return std::make_unique<FdsMachine>(std::move(inputs.disk), std::move(inputs.driver));
    };
    registry.Register(std::move(fds_def));

    MachineDefinition md_def;
    // A Mega Drive as far as its sound goes: the Z80 program of the cartridge, the YM2612 and the PSG (see
    // MegaDriveMachine). One variant.
    md_def.Id = MachineId("SEGA_MEGADRIVE");
    md_def.DisplayName = "Mega Drive";  // shown with the region of the game: "Mega Drive (Japan)" by default
    md_def.Category = MachineCategory::Console;
    md_def.Manufacturer = "Sega";
    md_def.Variants.push_back(MachineVariant{VariantId("MEGADRIVE_BASE"), "Base"});
    // The games whose sound driver runs on the 68000 (see MegaDrive68kMachine).
    md_def.Variants.push_back(MachineVariant{VariantId("MEGADRIVE_68K"), "68000 sound driver"});
    // The Super 32X games whose sampled sounds an SH-2 plays through the PWM unit (see Sega32xPwmMachine).
    md_def.Variants.push_back(MachineVariant{VariantId("MEGADRIVE_32X_PWM"), "32X SH-2 PWM sound"});
    // Both: the Mega Drive side's music and effects, and the SH-2's sampled sounds (see Sega32xMusicMachine).
    md_def.Variants.push_back(MachineVariant{VariantId("MEGADRIVE_32X_MUSIC"), "32X: 68000 sound driver and SH-2 PWM sound"});
    // The Z80 sound driver of a Super 32X game that also writes events for the SH-2's synthesizer (see Sega32xMusicMachine).
    md_def.Variants.push_back(MachineVariant{VariantId("MEGADRIVE_32X_Z80"), "32X: Z80 sound driver and SH-2 PWM synthesizer"});
    // Without resources: a registered-but-not-playable Machine (no cartridge).
    md_def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
        if (variant.Value() == "MEGADRIVE_32X_MUSIC") {
            MegaDrive68kMachineInputs md = AssembleMegaDrive68kMachineInputs(resources);
            Sega32xPwmMachineInputs pwm = AssembleSega32xPwmMachineInputs(resources);
            return std::make_unique<Sega32xMusicMachine>(std::make_unique<MegaDrive68kMachine>(std::move(md.cartridge), std::move(md.driver)),
                                                         std::make_unique<Sega32xPwmMachine>(std::move(pwm.cartridge), std::move(pwm.driver)));
        }
        if (variant.Value() == "MEGADRIVE_32X_Z80") {
            MegaDriveMachineInputs md = AssembleMegaDriveMachineInputs(resources);
            Sega32xPwmMachineInputs pwm = AssembleSega32xPwmMachineInputs(resources);
            return std::make_unique<Sega32xMusicMachine>(std::make_unique<MegaDriveMachine>(std::move(md.cartridge), std::move(md.driver)),
                                                         std::make_unique<Sega32xPwmMachine>(std::move(pwm.cartridge), std::move(pwm.driver)));
        }
        if (variant.Value() == "MEGADRIVE_32X_PWM") {
            Sega32xPwmMachineInputs inputs = AssembleSega32xPwmMachineInputs(resources);
            return std::make_unique<Sega32xPwmMachine>(std::move(inputs.cartridge), std::move(inputs.driver));
        }
        if (variant.Value() == "MEGADRIVE_68K") {
            MegaDrive68kMachineInputs inputs = AssembleMegaDrive68kMachineInputs(resources);
            return std::make_unique<MegaDrive68kMachine>(std::move(inputs.cartridge), std::move(inputs.driver));
        }
        MegaDriveMachineInputs inputs = AssembleMegaDriveMachineInputs(resources);
        return std::make_unique<MegaDriveMachine>(std::move(inputs.cartridge), std::move(inputs.driver));
    };
    registry.Register(std::move(md_def));

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_TCEPTOR");
        def.DisplayName = "Thunder Ceptor";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        def.Variants.push_back(MachineVariant{VariantId("TCEPTOR_BASE"), "Base"});
        def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            return std::make_unique<NamcoTceptorMachine>(take("mcu"), take("mcusub"), take("audio1"), take("audio2"));
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_SYSTEM21");
        def.DisplayName = "System 21";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"STARBLADE_BASE", "WINRUN_BASE", "WINRUNGP_BASE"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // Where each sample ROM sits in the chip's 16-bit word image, and the route gains (the C140 and the YM2151 to
            // the front speakers) of the MAME configurations.
            std::array<std::uint32_t, 4> offsets{0x00000, 0x80000, 0x100000, 0x180000};
            NamcoSystem2Machine::Mix mix{0.30f, 0.50f};
            if (variant.Value() == "WINRUN_BASE") {
                offsets = {0x40000, 0xC0000, 0x140000, 0x1C0000};
                mix = {0.15f, 0.25f};
            } else if (variant.Value() == "WINRUNGP_BASE") {
                offsets = {0x00000, 0x80000, 0x100000, 0x180000};
                mix = {0.15f, 0.25f};
            }
            auto machine = std::make_unique<NamcoSystem2Machine>(take("audio"), std::array<std::vector<std::uint8_t>, 4>{take("voice0"), take("voice1"), take("voice2"), take("voice3")}, offsets, mix);
            if (variant.Value() == "WINRUNGP_BASE") {
                machine->SetDualPortPreset(0x13, 0x20);
                machine->EnableThirdSlot();
            }
            return machine;
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_SYSTEM2");
        def.DisplayName = "System 2";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"FINALLAP_BASE", "ORDYNE_BASE", "VALKYRIE_BASE", "DIRTFOX_BASE", "METLHAWK_BASE",
                                    "BURNFORCE_BASE", "DSABER_BASE"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // The route gains of the MAME configurations: the YM2151 and the C140 to each speaker.
            NamcoSystem2Machine::Mix mix{0.80f, 0.75f};
            if (variant.Value() == "VALKYRIE_BASE" || variant.Value() == "BURNFORCE_BASE" || variant.Value() == "DSABER_BASE") {
                mix = {1.0f, 0.45f};
            }
            else if (variant.Value() == "DIRTFOX_BASE" || variant.Value() == "METLHAWK_BASE") mix = {0.80f, 1.0f};
            std::vector<std::uint8_t> program = take("audio");
            const std::vector<std::uint8_t> program2 = take("audio2");  // the second program ROM, at 0x20000
            if (!program2.empty()) {
                program.resize(NamcoSystem2Machine::kAudioRomSize, 0);
                program.insert(program.end(), program2.begin(), program2.end());
            }
            auto machine = std::make_unique<NamcoSystem2Machine>(std::move(program), take("voice1"), take("voice2"), mix);
            // Request slots, observed from the writes of each game's main CPU.
            if (variant.Value() == "BURNFORCE_BASE") {
                machine->SetRequestSlots(0x110, 0x210);
                machine->SetStartupByte(0x7FD, 0xA6, 0x6A);
            }
            else if (variant.Value() == "DSABER_BASE") {
                machine->SetRequestSlots(0x111, 0x211);
                machine->SetArrangeBank(0x80);  // the Dragon Spirit arrange songs (command numbers 0x1NN)
            }
            return machine;
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_NB1");
        def.DisplayName = "NB-1";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"NEBULRAY_BASE", "OUTFXIES_BASE", "MACHBRKR_BASE"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // The C352's 16 MB sample space: one 2 MB ROM at the start, or (Mach Breakers) two ROMs each mirrored once.
            std::vector<std::uint8_t> samples(NamcoNb1Machine::kSampleImageSize, 0);
            const std::vector<std::uint8_t> voice0 = take("voice0");
            const std::vector<std::uint8_t> voice1 = take("voice1");
            auto place = [&samples](const std::vector<std::uint8_t>& rom, std::size_t offset) {
                if (offset + rom.size() <= samples.size()) std::copy(rom.begin(), rom.end(), samples.begin() + offset);
            };
            place(voice0, 0);
            if (variant.Value() == "MACHBRKR_BASE") {
                place(voice0, 0x400000);
                place(voice1, 0x800000);
                place(voice1, 0xC00000);
            }
            return std::make_unique<NamcoNb1Machine>(NamcoNb1Machine::kNb1, take("bios"), take("program"), std::move(samples));
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_SYSTEM11");
        def.DisplayName = "System 11";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"TEKKEN_BASE", "SOULEDGE_BASE"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // The C352's 16 MB sample space: one ROM at the start, or (Soul Edge) a 4 MB ROM that is also mirrored at 8 MB.
            std::vector<std::uint8_t> samples(NamcoNb1Machine::kSampleImageSize, 0);
            const std::vector<std::uint8_t> voice0 = take("voice0");
            std::copy(voice0.begin(), voice0.end(), samples.begin());
            if (variant.Value() == "SOULEDGE_BASE" && 0x800000 + voice0.size() <= samples.size()) std::copy(voice0.begin(), voice0.end(), samples.begin() + 0x800000);
            return std::make_unique<NamcoNb1Machine>(variant.Value() == "SOULEDGE_BASE" ? NamcoNb1Machine::kSoulEdge : NamcoNb1Machine::kSystem11, take("bios"), take("program"), std::move(samples));
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_SYSTEM22");
        def.DisplayName = "System 22";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"RIDGERACER_BASE", "RIDGERACER2_BASE", "RAVERACER_BASE"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId&, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // Four 1 MB sample ROMs: the first at 0, the third at 1 MB, the second at 2 MB and the fourth at 3 MB.
            std::vector<std::uint8_t> samples(NamcoNb1Machine::kSampleImageSize, 0);
            const char* const names[4] = {"voice0", "voice2", "voice1", "voice3"};
            for (std::size_t i = 0; i < 4; ++i) {
                const std::vector<std::uint8_t> rom = take(names[i]);
                const std::size_t offset = i * 0x100000;
                if (offset + rom.size() <= samples.size()) std::copy(rom.begin(), rom.end(), samples.begin() + offset);
            }
            return std::make_unique<NamcoNb1Machine>(NamcoNb1Machine::kSystem22, take("bios"), take("program"), std::move(samples));
        };
        registry.Register(std::move(def));
    }

    {
        MachineDefinition def;
        def.Id = MachineId("NAMCO_NA1");
        def.DisplayName = "NA-1";
        def.Category = MachineCategory::Arcade;
        def.Manufacturer = "Namco";
        for (const char* variant : {"FA_C69", "NUMANATH_C70"}) {
            def.Variants.push_back(MachineVariant{VariantId(variant), variant});
        }
        def.Factory = [](const VariantId& variant, const MachineResources& resources) -> std::unique_ptr<IMachine> {
            auto take = [&resources](const char* name) {
                std::vector<std::uint8_t> data;
                if (const ResolvedResource* r = resources.Find(name)) data.assign(r->Data(), r->Data() + r->Size());
                return data;
            };
            // The ROMs come in pairs (l: odd bytes, u: even bytes); the program ROMs fill 0xC00000-0xDFFFFF from the start
            // (ep0 first, ep1 next), the data ROMs fill 0x400000-0xBFFFFF in 2MB steps (ma0 to ma3).
            std::vector<std::uint8_t> program(NamcoNa1Machine::kProgramSize, 0);
            std::vector<std::uint8_t> mask(NamcoNa1Machine::kMaskRomSize, 0);
            auto interleave = [](std::vector<std::uint8_t>& dest, std::size_t offset, const std::vector<std::uint8_t>& lower, const std::vector<std::uint8_t>& upper) {
                for (std::size_t i = 0; i < lower.size() && offset + i * 2 + 1 < dest.size(); ++i) dest[offset + i * 2 + 1] = lower[i];
                for (std::size_t i = 0; i < upper.size() && offset + i * 2 + 1 < dest.size(); ++i) dest[offset + i * 2] = upper[i];
            };
            interleave(program, 0x000000, take("ep0l"), take("ep0u"));
            interleave(program, 0x100000, take("ep1l"), take("ep1u"));
            interleave(mask, 0x000000, take("ma0l"), take("ma0u"));
            interleave(mask, 0x200000, take("ma1l"), take("ma1u"));
            interleave(mask, 0x400000, take("ma2l"), take("ma2u"));
            interleave(mask, 0x600000, take("ma3l"), take("ma3u"));
            const NamcoNa1Machine::GameType type = variant.Value() == "FA_C69" ? NamcoNa1Machine::GameType::Fa : NamcoNa1Machine::GameType::Numanath;
            return std::make_unique<NamcoNa1Machine>(type, take("bios"), std::move(program), std::move(mask));
        };
        registry.Register(std::move(def));
    }

    return registry;
}

}  // namespace

MachineRegistry& DefaultMachineRegistry() {
    static MachineRegistry registry = BuildDefaultRegistry();
    return registry;
}
