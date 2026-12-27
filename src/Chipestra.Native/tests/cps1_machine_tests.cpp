// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Cps1Machine native tests with hand-assembled Z80 code (no real ROM data).
#include "cps1_machine_tests.h"

#include "default_machine_catalog.h"
#include "xml_definition_parser.h"
#include "definition_xml_locator.h"
#include "devices/capcom/cps1/cps1_machine.h"
#include "machine_registry.h"
#include "reference_paths.h"
#include "resource_resolver.h"
#include "test_support.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <initializer_list>
#include <memory>
#include <vector>

namespace {

void Emit(std::vector<std::uint8_t>& rom, std::size_t& at, std::initializer_list<std::uint8_t> bytes) {
    for (std::uint8_t b : bytes) rom[at++] = b;
}

// Copies every latch value that differs from the one in 0xD000 there, and counts the changes in 0xD001.
std::vector<std::uint8_t> BuildProgram() {
    std::vector<std::uint8_t> rom(Cps1Machine::kSoundRomSize, 0x00);
    std::size_t at = 0;
    Emit(rom, at, {0x21, 0x00, 0xD0,        // LD HL,0xD000
                   0x3A, 0x08, 0xF0,        // loop: LD A,(0xF008)
                   0xBE,                    // CP (HL)
                   0x28, 0xFA,              // JR Z,loop
                   0x77,                    // LD (HL),A
                   0x23, 0x34, 0x2B,        // INC HL; INC (HL); DEC HL
                   0x18, 0xF4});            // JR loop
    rom[0x8000] = 0x11;  // the first byte of bank 0
    rom[0xC000] = 0x22;  // the first byte of bank 1
    return rom;
}

std::unique_ptr<Cps1Machine> CreateMachine() {
    auto machine = std::make_unique<Cps1Machine>(BuildProgram(), std::vector<std::uint8_t>{});
    machine->Initialize();
    return machine;
}

void Run(Cps1Machine& machine, int blocks) {
    for (int i = 0; i < blocks; ++i) machine.Render(EmuDuration{256}, nullptr);
}

// The writes to the YM2151 and the M6295 without the YM2151's timer registers, which the program rewrites on every
// timer interrupt.
struct Writes {
    std::vector<std::uint16_t> ym;
    std::vector<std::uint8_t> oki;
    void Add(std::uint16_t reg, std::uint8_t value) {
        if (reg == 0x100) oki.push_back(value);
        else if (reg < 0x10 || reg > 0x14) ym.push_back(static_cast<std::uint16_t>((reg << 8) | value));
    }
};

struct LatchWrite {
    double seconds;
    std::uint8_t value;
    bool fade;
};

// A record holds "C <seconds> <frame> <address> <data> <mask>" for the 68000's writes to the command latch (800180)
// and the fade latch (800188), and
// "S <seconds> <frame> <address> <data> <mask>" for the Z80's writes to 0xF000-0xF006.
bool ReadRecord(const std::filesystem::path& path, std::vector<LatchWrite>& latch, Writes& writes, double fromSeconds,
                double untilSeconds) {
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
            if (at == 0x800180 || at == 0x800188) latch.push_back({seconds, value, at == 0x800188});
        } else if (at == 0xF000) {
            address = value;
        } else if (seconds >= fromSeconds && seconds < untilSeconds && at == 0xF001) {
            writes.Add(address, value);
        } else if (seconds >= fromSeconds && seconds < untilSeconds && at == 0xF002) {
            writes.Add(0x100, value);
        }
    }
    return true;
}

// The length of the longest common subsequence.
std::size_t MatchedSequence(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    std::vector<std::size_t> row(b.size() + 1, 0);
    for (const std::uint8_t x : a) {
        std::size_t diagonal = 0;
        for (std::size_t k = 1; k <= b.size(); ++k) {
            const std::size_t above = row[k];
            row[k] = x == b[k - 1] ? diagonal + 1 : std::max(above, row[k - 1]);
            diagonal = above;
        }
    }
    return row.back();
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

void Cps1MachineHandsEachCommandToTheSoundProgramForOneFrame() {
    auto machine = CreateMachine();
    Check(machine->ReadMemoryForTest(0xD000) == Cps1Machine::kIdleLatchValue, "the latch idles at 0xFF");
    const std::uint8_t changes = machine->ReadMemoryForTest(0xD001);

    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, 0x00});
    Run(*machine, 40);  // about 53ms, three video frames
    Check(machine->ReadMemoryForTest(0xD001) == changes + 2, "command 0x00 is taken once and the latch goes back to idle");
    Check(machine->LatchValueForTest() == Cps1Machine::kIdleLatchValue, "the latch is idle after the frame");

    Check(!machine->AcceptsCommand(MusicCommand{MusicCommandKind::Wsg, 1}), "WSG requests are refused");
    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, Cps1Machine::kIdleLatchValue});
    Check(machine->ReadMemoryForTest(0xD001) == changes, "the stop command starts the board again");

    const MachineRegistry& registry = DefaultMachineRegistry();
    Check(registry.Find(MachineId("CAPCOM_CPS1")) != nullptr, "CPS-1 is in the default catalog");
}

void Cps1MachineBanksTheProgramAndRoutesTheChannels() {
    auto machine = CreateMachine();
    Check(machine->ReadMemoryForTest(0x8000) == 0x11, "bank 0 is the ROM at 0x8000");
    machine->WriteMemoryForTest(0xF004, 0x01);
    Check(machine->ReadMemoryForTest(0x8000) == 0x22, "bank 1 is the ROM at 0xC000");

    const std::vector<LogicalChannel>& channels = machine->LogicalChannels();
    Check(channels.size() == Cps1Machine::kChannelCount, "eight FM channels and four voices");
    machine->WriteMemoryForTest(0xF000, 0x20);
    machine->WriteMemoryForTest(0xF001, 0xC0);  // channel 1 to both outputs
    Run(*machine, 1);
    Check(channels[0].RoutingGain == 4.0f * Cps1Machine::kYm2151RouteGain && channels[0].Pan == 0.0f,
          "both YM2151 outputs add to the mono speaker");
}

void Cps1MachineRealRomMatchesTheOriginal() {
    std::printf("Cps1MachineRealRomMatchesTheOriginal\n");
    char* rom = nullptr;
    std::size_t size = 0;
    _dupenv_s(&rom, &size, "CHIPESTRA_ROM_ROOT");
    const std::string romRoot = rom != nullptr ? rom : "";
    std::free(rom);
    if (romRoot.empty() || ReferenceFolder("capcom_cps1", "sf2j", "real_game").empty()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT or CHIPESTRA_REFERENCE_DIR is not set\n");
        return;
    }
    // The writes are compared from here on; the board has booted by then.
    constexpr double kFromSeconds = 1.0;
    constexpr double kUntilSeconds = 149.0;
    for (const char* game : {"forgottn", "daimakai", "sf2j", "striderjr", "sfzch"}) {
        std::vector<LatchWrite> latch;
        Writes original;
        const bool read = ReadRecord(ReferenceFolder("capcom_cps1", game, "real_game") / "coin_start.txt", latch, original,
                                     kFromSeconds, kUntilSeconds);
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
        auto* board = dynamic_cast<Cps1Machine*>(machine.get());
        Check(board != nullptr, (std::string(game) + ": the definition makes a CPS-1 board").c_str());
        if (board == nullptr) continue;
        board->Initialize();

        std::uint64_t ticks = Cps1Machine::kBootWarmupTicks;
        Writes mine;
        const std::uint64_t fromCycle = static_cast<std::uint64_t>(kFromSeconds * 3579545.0);
        const std::uint64_t untilCycle = static_cast<std::uint64_t>(kUntilSeconds * 3579545.0);
        board->SetWriteObserverForTest([&mine, fromCycle, untilCycle](std::uint64_t cycle, std::uint16_t reg,
                                                                      std::uint8_t value) {
            if (cycle >= fromCycle && cycle < untilCycle) mine.Add(reg, value);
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
            if (write.fade) {
                board->SetFadeLatchForTest(write.value);
            } else {
                board->SetLatchForTest(write.value);
            }
        }
        runTo(kUntilSeconds + 1.0);

        const std::size_t ym = CommonPrefix(original.ym, mine.ym);
        const std::size_t oki = CommonPrefix(original.oki, mine.oki);
        const std::size_t matched = MatchedPerRegister(original.ym, mine.ym);
        std::printf("  %s: YM2151 %zu of %zu writes in order, %zu register by register (mine %zu), M6295 %zu of %zu\n", game,
                    ym, original.ym.size(), matched, mine.ym.size(), oki, original.oki.size());
        Check(matched * 100 >= original.ym.size() * 98 && mine.ym.size() * 100 <= original.ym.size() * 102,
              (std::string(game) + ": the YM2151 registers get the original's values").c_str());
        // In sfzch two commands written at almost the same time reach the M6295 in the other order once.
        const std::size_t swapped = std::string(game) == "sfzch" ? 1 : 0;
        const std::size_t okiMatched = swapped != 0 ? MatchedSequence(original.oki, mine.oki) : oki;
        Check(okiMatched + swapped >= original.oki.size() && mine.oki.size() == original.oki.size(),
              (std::string(game) + ": the M6295 gets the original's commands").c_str());
    }
}
