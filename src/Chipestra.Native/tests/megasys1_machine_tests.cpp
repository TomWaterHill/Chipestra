// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Megasys1Machine native tests with hand-assembled 68000 code, and the comparison with MAME's record of the original.
#include "megasys1_machine_tests.h"

#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/jaleco/megasys1/megasys1_machine.h"
#include "machine_registry.h"
#include "reference_paths.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

void Emit(std::vector<std::uint8_t>& rom, std::size_t at, std::initializer_list<std::uint16_t> words) {
    for (const std::uint16_t w : words) {
        rom[at++] = static_cast<std::uint8_t>(w >> 8);
        rom[at++] = static_cast<std::uint8_t>(w);
    }
}

// The interrupt 4 handler copies the latch to 0x0E0000 and counts the interrupts in 0x0E0001.
std::vector<std::uint8_t> BuildProgram() {
    std::vector<std::uint8_t> rom(Megasys1Machine::kProgramSize, 0x00);
    Emit(rom, 0x000, {0x000F, 0x0000, 0x0000, 0x0100});  // stack pointer and entry point
    Emit(rom, 0x070, {0x0000, 0x0200});                  // autovector of level 4
    Emit(rom, 0x100, {0x46FC, 0x2000, 0x60FE});          // MOVE #$2000,SR; loop
    Emit(rom, 0x200, {0x13F9, 0x0004, 0x0001, 0x000E, 0x0000,  // MOVE.B $040001,$0E0000
                      0x5239, 0x000E, 0x0001,                  // ADDQ.B #1,$0E0001
                      0x4E73});                                // RTE
    return rom;
}

std::unique_ptr<Megasys1Machine> CreateMachine() {
    auto machine = std::make_unique<Megasys1Machine>(BuildProgram(), std::vector<std::uint8_t>{},
                                                     std::vector<std::uint8_t>{});
    machine->Initialize();
    return machine;
}

void Run(Megasys1Machine& machine, int blocks) {
    for (int i = 0; i < blocks; ++i) machine.Render(EmuDuration{256}, nullptr);
}

// The writes to the YM2151 and the M6295 without the YM2151's timer registers, which the program rewrites on every
// timer interrupt.
struct Writes {
    std::vector<std::uint16_t> ym;
    std::vector<std::uint16_t> oki;  // chip number in the high byte
    void Add(std::uint16_t reg, std::uint8_t value) {
        if (reg >= 0x100) oki.push_back(static_cast<std::uint16_t>(reg | value));
        else if (reg < 0x10 || reg > 0x14) ym.push_back(static_cast<std::uint16_t>((reg << 8) | value));
    }
};

struct LatchWrite {
    double seconds;
    std::uint16_t value;
};

// A record holds "C <seconds> <frame> 084308 <data> <mask>" for the main CPU's writes to the command latch and
// "S <seconds> <frame> <address> <data> <mask>" for the sound CPU's writes to the YM2151 (0x080000-0x080003) and the
// two M6295 (0x0A0000, 0x0C0000).
bool ReadRecord(const std::filesystem::path& path, std::vector<LatchWrite>& latch, Writes& writes, double fromSeconds) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    std::uint8_t address = 0;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string tag, offset, data;
        double seconds = 0;
        std::uint64_t frame = 0;
        if (!(fields >> tag >> seconds >> frame >> offset >> data)) continue;
        const auto at = static_cast<std::uint32_t>(std::stoul(offset, nullptr, 16));
        const auto value = static_cast<std::uint8_t>(std::stoul(data, nullptr, 16));
        if (tag == "C") {
            latch.push_back({seconds, static_cast<std::uint16_t>(std::stoul(data, nullptr, 16))});
        } else if (at == 0x080000) {
            address = value;
        } else if (seconds >= fromSeconds && at == 0x080002) {
            writes.Add(address, value);
        } else if (seconds >= fromSeconds && (at & ~std::uint32_t{3}) == 0x0A0000) {
            writes.Add(0x100, value);
        } else if (seconds >= fromSeconds && (at & ~std::uint32_t{3}) == 0x0C0000) {
            writes.Add(0x200, value);
        }
    }
    return true;
}

template <typename T>
std::size_t CommonPrefix(const std::vector<T>& a, const std::vector<T>& b) {
    std::size_t n = 0;
    while (n < a.size() && n < b.size() && a[n] == b[n]) ++n;
    return n;
}

// The number of writes that agree when each YM2151 register is compared on its own (the longest common subsequence of
// its values): the order between registers follows the phase of the program's timer against the 68000's commands.
std::size_t MatchedPerRegister(const std::vector<std::uint16_t>& a, const std::vector<std::uint16_t>& b) {
    std::size_t matched = 0;
    for (int reg = 0; reg < 0x100; ++reg) {
        std::vector<std::uint16_t> va, vb;
        for (const std::uint16_t w : a) if ((w >> 8) == reg) va.push_back(w);
        for (const std::uint16_t w : b) if ((w >> 8) == reg) vb.push_back(w);
        std::vector<std::size_t> row(vb.size() + 1, 0);
        for (const std::uint16_t x : va) {
            std::size_t diagonal = 0;
            for (std::size_t k = 1; k <= vb.size(); ++k) {
                const std::size_t above = row[k];
                row[k] = x == vb[k - 1] ? diagonal + 1 : std::max(above, row[k - 1]);
                diagonal = above;
            }
        }
        matched += row.back();
    }
    return matched;
}

}  // namespace

void Megasys1MachineHandsEachCommandToTheSoundProgramWithAnInterrupt() {
    auto machine = CreateMachine();
    Run(*machine, 40);
    Check(machine->ReadMemoryForTest(0x0E0001) > 0, "the latch is written every video frame");
    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, 0x23});
    Run(*machine, 4);
    Check(machine->ReadMemoryForTest(0x0E0000) == 0x23, "a command is read from the latch");
    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, 0x24});
    Run(*machine, 4);
    Check(machine->ReadMemoryForTest(0x0E0000) == 0x24, "the next command starts the board again");
    Check(!machine->AcceptsCommand(MusicCommand{MusicCommandKind::Wsg, 1}), "WSG requests are refused");
    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, Megasys1Machine::kStopCommand});
    Run(*machine, 40);
    Check(machine->ReadMemoryForTest(0x0E0000) == 0, "the stop command starts the board again with an empty latch");

    const MachineRegistry& registry = DefaultMachineRegistry();
    Check(registry.Find(MachineId("JALECO_MEGASYS1")) != nullptr, "Mega System 1 is in the default catalog");
}

void Megasys1MachineRoutesTheChannels() {
    auto machine = CreateMachine();
    const std::vector<LogicalChannel>& channels = machine->LogicalChannels();
    Check(channels.size() == Megasys1Machine::kChannelCount, "eight FM channels and eight voices");
    machine->WriteMemoryForTest(0x080001, 0x20);
    machine->WriteMemoryForTest(0x080003, 0x40);  // channel 1 to the left output only
    Run(*machine, 1);
    Check(channels[0].RoutingGain == Megasys1Machine::kYm2151RouteGain && channels[0].Pan == -1.0f,
          "a YM2151 output goes to its own speaker");
}

void Megasys1MachineRealRomMatchesTheOriginal() {
    std::printf("Megasys1MachineRealRomMatchesTheOriginal\n");
    char* rom = nullptr;
    std::size_t size = 0;
    _dupenv_s(&rom, &size, "CHIPESTRA_ROM_ROOT");
    const std::string romRoot = rom != nullptr ? rom : "";
    std::free(rom);
    if (romRoot.empty() || ReferenceFolder("jaleco_ms1", "plusalph", "real_game").empty()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT or CHIPESTRA_REFERENCE_DIR is not set\n");
        return;
    }
    // The writes are compared from here on; the board has booted by then.
    constexpr double kFromSeconds = 1.0;
    constexpr double kUntilSeconds = 149.0;
    for (const char* game : {"plusalph", "rodlandj"}) {
        std::vector<LatchWrite> latch;
        Writes original;
        const bool read = ReadRecord(ReferenceFolder("jaleco_ms1", game, "real_game") / "coin_start.txt", latch, original,
                                     kFromSeconds);
        Check(read, (std::string(game) + ": the reference record exists").c_str());
        const auto xml = FindDefinitionXml(std::string(game) + ".xml");
        if (!read || !xml) continue;
        std::ifstream in(*xml, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        const XmlParseResult parsed = ParseGameDefinition(text.str());
        const ResourceResolver resolver{std::filesystem::path(romRoot)};
        const ResourceResolutionResult resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
        if (parsed.Status != XmlParseStatus::Ok || !resources.Ok) {
            std::printf("  SKIP: %s ROM set not found\n", game);
            continue;
        }
        auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                       VariantId(parsed.Definition.Variant), resources.Resources);
        auto* board = dynamic_cast<Megasys1Machine*>(machine.get());
        Check(board != nullptr, (std::string(game) + ": the definition makes a Mega System 1 board").c_str());
        if (board == nullptr) continue;
        board->Initialize();

        std::uint64_t ticks = Megasys1Machine::kBootWarmupTicks;
        Writes mine;
        const std::uint64_t fromCycle = static_cast<std::uint64_t>(kFromSeconds * 7000000.0);
        board->SetWriteObserverForTest([&mine, fromCycle](std::uint64_t cycle, std::uint16_t reg, std::uint8_t value) {
            if (cycle >= fromCycle) mine.Add(reg, value);
        });
        const auto runTo = [&](double seconds) {
            const auto target = static_cast<std::uint64_t>(seconds * 192000.0);
            while (ticks < target) {
                const std::uint64_t step = std::min<std::uint64_t>(target - ticks, 256);
                board->Render(EmuDuration{step}, nullptr);
                ticks += step;
            }
        };
        for (const LatchWrite& write : latch) {
            if (write.seconds >= kUntilSeconds) break;
            runTo(write.seconds);
            board->SetLatchForTest(write.value);
        }
        runTo(kUntilSeconds + 1.0);

        const std::size_t ym = CommonPrefix(original.ym, mine.ym);
        std::size_t oki = 0;
        for (int chip = 1; chip <= 2; ++chip) {
            std::vector<std::uint16_t> a, b;
            for (const std::uint16_t w : original.oki) if ((w >> 8) == chip) a.push_back(w);
            for (const std::uint16_t w : mine.oki) if ((w >> 8) == chip) b.push_back(w);
            oki += CommonPrefix(a, b);
        }
        const std::size_t matched = MatchedPerRegister(original.ym, mine.ym);
        std::printf("  %s: YM2151 %zu of %zu writes in order, %zu register by register (mine %zu), M6295 %zu of %zu\n", game,
                    ym, original.ym.size(), matched, mine.ym.size(), oki, original.oki.size());
        Check(matched * 100 >= original.ym.size() * 96 && mine.ym.size() * 100 <= original.ym.size() * 102,
              (std::string(game) + ": the YM2151 registers get the original's values").c_str());
        Check(oki == original.oki.size(), (std::string(game) + ": the M6295s get the original's commands").c_str());
    }
}
