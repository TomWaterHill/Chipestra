// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Synthetic programs for the boards with a Z80 and a YM2610 on the I/O ports: the NMI handler passes the command on
// to a YM2610 port, switches a bank and passes on the byte it then reads from the banked window.

#include "z80_ym2610_machine_tests.h"

#include "devices/z80_ym2610/z80_ym2610_machine.h"
#include "test_support.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr std::uint8_t kMarker = 0xA7;

std::vector<std::uint8_t> Program(std::initializer_list<std::uint8_t> boot, std::initializer_list<std::uint8_t> nmi,
                                  std::size_t markerAt) {
    std::vector<std::uint8_t> rom(0x20000, 0x00);
    std::copy(boot.begin(), boot.end(), rom.begin());
    std::copy(nmi.begin(), nmi.end(), rom.begin() + 0x66);
    rom[markerAt] = kMarker;
    return rom;
}

void CheckBoard(const std::string& name, Z80Ym2610Machine::Map map, std::uint64_t z80Hz,
                std::vector<std::uint8_t> rom) {
    Z80Ym2610Machine machine(std::move(rom), {}, {}, {map, z80Hz, {1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.5f}});
    machine.Initialize();
    std::vector<std::uint8_t> written;
    machine.SetYmWriteObserverForTest(
        [&written](std::uint64_t, std::uint32_t, std::uint8_t value) { written.push_back(value); });
    LogicalChannelSink sink;
    const auto run = [&]() {
        for (int block = 0; block < 16; ++block) {
            machine.Render(EmuDuration{256}, &sink);
            sink.ClearAll();
        }
    };
    MusicCommand command;
    command.Kind = MusicCommandKind::Raw;

    run();
    Check(written.empty(), (name + ": nothing is written without a command").c_str());

    command.Value = 0x21;
    machine.SendCommand(command);
    run();
    Check(written == std::vector<std::uint8_t>{0x21, kMarker},
          (name + ": the command and the banked byte reach the YM2610").c_str());

    written.clear();
    command.Value = 0x22;
    machine.SendCommand(command);
    run();
    Check(written == std::vector<std::uint8_t>{0x22, kMarker}, (name + ": the next command restarts the board").c_str());

    written.clear();
    command.Value = 0x00;
    machine.SendCommand(command);
    run();
    Check(written.empty(), (name + ": Music Stop writes nothing").c_str());
}

}  // namespace

void Z80Ym2610BootCommandsComeFromTheDriverElement() {
    std::printf("Z80Ym2610BootCommandsComeFromTheDriverElement\n");
    std::vector<std::uint8_t> commands;
    std::string error;
    Check(Z80Ym2610Machine::ParseBootCommands("<driver boot_commands=\"0x04 0x10\"/>", commands, &error) &&
              commands == std::vector<std::uint8_t>{0x04, 0x10},
          "boot_commands lists the commands in order");
    Check(Z80Ym2610Machine::ParseBootCommands("<driver/>", commands, &error) && commands.empty(),
          "a driver element without boot_commands gives none");
    Check(!Z80Ym2610Machine::ParseBootCommands("<driver boot_commands=\"0x100\"/>", commands, &error),
          "a value over 0xFF is rejected");
    Check(!Z80Ym2610Machine::ParseBootCommands("<driver boot_commands=\"0x07,0x04\"/>", commands, &error),
          "a list separated by commas is rejected");
}

void Z80Ym2610MachineHandsTheCommandToTheSoundProgramAndBanks() {
    std::printf("Z80Ym2610MachineHandsTheCommandToTheSoundProgramAndBanks\n");
    // Neo Geo: DI; LD SP,0; OUT (08),A (NMI on); JR $.  NMI: IN A,(00); OUT (05),A; LD A,5; IN A,(0B) (bank 5 of the
    // 16 KB window); LD A,(8000); OUT (05),A; RETN.
    CheckBoard("Neo Geo", Z80Ym2610Machine::Map::NeoGeo, 4'000'000,
               Program({0xF3, 0x31, 0x00, 0x00, 0xD3, 0x08, 0x18, 0xFE},
                       {0xDB, 0x00, 0xD3, 0x05, 0x3E, 0x05, 0xDB, 0x0B, 0x3A, 0x00, 0x80, 0xD3, 0x05, 0xED, 0x45},
                       5 * 0x4000));
    // Psikyo: DI; LD SP,8200; JR $.  NMI: IN A,(08); OUT (05),A; OUT (0C),A (acknowledge); LD A,20; OUT (00),A
    // (bank 2); LD A,(8200); OUT (05),A; RETN.
    CheckBoard("Psikyo", Z80Ym2610Machine::Map::Psikyo, 8'000'000,
               Program({0xF3, 0x31, 0x00, 0x82, 0x18, 0xFE},
                       {0xDB, 0x08, 0xD3, 0x05, 0xD3, 0x0C, 0x3E, 0x20, 0xD3, 0x00, 0x3A, 0x00, 0x82, 0xD3, 0x05,
                        0xED, 0x45},
                       0x200 + 2 * 0x8000));
    // Video System: DI; LD SP,8000; JR $.  NMI: IN A,(0C); OUT (01),A; OUT (08),A (acknowledge); LD A,2; OUT (04),A;
    // LD A,(8000); OUT (01),A; RETN.
    CheckBoard("Video System", Z80Ym2610Machine::Map::VideoSystem, 4'000'000,
               Program({0xF3, 0x31, 0x00, 0x80, 0x18, 0xFE},
                       {0xDB, 0x0C, 0xD3, 0x01, 0xD3, 0x08, 0x3E, 0x02, 0xD3, 0x04, 0x3A, 0x00, 0x80, 0xD3, 0x01,
                        0xED, 0x45},
                       2 * 0x8000));
}

void Z80Ym2610PsikyoPowerOnSampleDoesNotSoundAfterTheBoot() {
    std::printf("Z80Ym2610PsikyoPowerOnSampleDoesNotSoundAfterTheBoot\n");
    // DI; LD SP,8200; then ADPCM-A channel 1 keyed on through port B (OUT (06),address; OUT (07),data) with a sample
    // of about half a second; JR $.
    std::vector<std::uint8_t> rom(0x20000, 0x00);
    std::vector<std::uint8_t> boot{0xF3, 0x31, 0x00, 0x82};
    const std::pair<std::uint8_t, std::uint8_t> writes[] = {{0x10, 0x00}, {0x18, 0x00}, {0x20, 0x10}, {0x28, 0x00},
                                                            {0x08, 0xDF}, {0x01, 0x3F}, {0x00, 0x01}};
    for (const auto& [reg, value] : writes) boot.insert(boot.end(), {0x3E, reg, 0xD3, 0x06, 0x3E, value, 0xD3, 0x07});
    boot.insert(boot.end(), {0x18, 0xFE});
    std::copy(boot.begin(), boot.end(), rom.begin());
    Z80Ym2610Machine machine(std::move(rom), std::vector<std::uint8_t>(0x10000, 0x77), {},
                             {Z80Ym2610Machine::Map::Psikyo, 8'000'000, {1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.5f}});
    machine.Initialize();
    LogicalChannelSink sink;
    float peak = 0.0f;
    for (int block = 0; block < 64; ++block) {
        machine.Render(EmuDuration{256}, &sink);
        const LogicalChannelBuffer& buffer = sink.ChannelBuffer(Ym2610DeviceAdapter::kAdpcmABase);
        for (std::size_t i = 0; i < buffer.Size(); ++i) peak = std::max(peak, std::fabs(buffer[i]));
        sink.ClearAll();
    }
    Check(peak == 0.0f, "Psikyo: the sample started at power-on is silent after the boot");
}
