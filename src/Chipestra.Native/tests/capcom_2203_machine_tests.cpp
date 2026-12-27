// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Capcom2203Machine native tests with hand-assembled Z80 code, and the comparison with MAME's record of the original.
#include "capcom_2203_machine_tests.h"

#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/capcom/ym2203x2/capcom_2203_machine.h"
#include "machine_registry.h"
#include "reference_paths.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include <algorithm>
#include <array>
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

// The interrupt handler (mode 1) copies a latch value other than 0xFF to 0xC000 and counts the interrupts in 0xC001.
std::vector<std::uint8_t> BuildProgram() {
    std::vector<std::uint8_t> rom(Capcom2203Machine::kSoundRomSize, 0x00);
    const auto put = [&rom](std::size_t at, std::initializer_list<std::uint8_t> bytes) {
        for (const std::uint8_t b : bytes) rom[at++] = b;
    };
    put(0x00, {0x31, 0x00, 0xC8, 0xED, 0x56, 0xFB, 0x18, 0xFE});  // LD SP,0xC800; IM 1; EI; loop
    put(0x38, {0x3A, 0x00, 0xC8, 0xFE, 0xFF, 0x28, 0x03,        // LD A,(0xC800); CP 0xFF; JR Z,+3
               0x32, 0x00, 0xC0,                                // LD (0xC000),A
               0x21, 0x01, 0xC0, 0x34, 0xFB, 0xC9});             // INC (0xC001); EI; RET
    return rom;
}

std::unique_ptr<Capcom2203Machine> CreateMachine(const Capcom2203Machine::Board& board) {
    auto machine = std::make_unique<Capcom2203Machine>(board, BuildProgram());
    machine->Initialize();
    return machine;
}

// One emulated second.
void RunSecond(Capcom2203Machine& machine) {
    for (int i = 0; i < 750; ++i) machine.Render(EmuDuration{256}, nullptr);
}

// The writes to the two YM2203 without the timer registers.
struct Writes {
    std::array<std::vector<std::uint16_t>, 2> ym;
    void Add(int chip, std::uint8_t reg, std::uint8_t value) {
        if (reg < 0x24 || reg > 0x27) ym[chip].push_back(static_cast<std::uint16_t>((reg << 8) | value));
    }
};

struct LatchWrite {
    double seconds;
    std::uint8_t value;
};

// A record holds "C <seconds> <frame> <address> <data> <mask>" for the main CPU's writes to the command latch and
// "S <seconds> <frame> <address> <data> <mask>" for the Z80's writes to the two YM2203 (0xE000-0xE003).
bool ReadRecord(const std::filesystem::path& path, std::vector<LatchWrite>& latch, Writes& writes, double fromSeconds) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    std::array<std::uint8_t, 2> address{};
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string tag, offset, data;
        double seconds = 0;
        std::uint64_t frame = 0;
        if (!(fields >> tag >> seconds >> frame >> offset >> data)) continue;
        const auto at = static_cast<std::uint32_t>(std::stoul(offset, nullptr, 16));
        const auto value = static_cast<std::uint8_t>(std::stoul(data, nullptr, 16));
        const int chip = static_cast<int>((at >> 1) & 1);
        if (tag == "C") {
            latch.push_back({seconds, value});
        } else if ((at & 1) == 0) {
            address[chip] = value;
        } else if (seconds >= fromSeconds) {
            writes.Add(chip, address[chip], value);
        }
    }
    return true;
}

std::size_t CommonPrefix(const std::vector<std::uint16_t>& a, const std::vector<std::uint16_t>& b) {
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

void Capcom2203MachineInterruptsTheSoundProgramFourTimesAFrame() {
    auto machine = CreateMachine(Capcom2203Machine::kBoardGng);
    const std::uint8_t before = machine->ReadMemoryForTest(0xC001);
    RunSecond(*machine);
    Check(static_cast<std::uint8_t>(machine->ReadMemoryForTest(0xC001) - before) == 240, "240 interrupts a second");

    auto other = CreateMachine(Capcom2203Machine::kBoard1943);
    const std::uint8_t start = other->ReadMemoryForTest(0xC001);
    RunSecond(*other);
    const int count = static_cast<std::uint8_t>(other->ReadMemoryForTest(0xC001) - start);
    Check(count >= 238 && count <= 239, "four interrupts a video frame");

    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, 0x23});
    RunSecond(*machine);
    Check(machine->ReadMemoryForTest(0xC000) == 0x23, "a command is read from the latch");
    Check(!machine->AcceptsCommand(MusicCommand{MusicCommandKind::Wsg, 1}), "WSG requests are refused");
    machine->SendCommand(MusicCommand{MusicCommandKind::Raw, Capcom2203Machine::kIdleLatchValue});
    RunSecond(*machine);
    Check(machine->ReadMemoryForTest(0xC000) == 0, "the stop command starts the board again");

    const MachineRegistry& registry = DefaultMachineRegistry();
    Check(registry.Find(MachineId("CAPCOM_1943")) != nullptr && registry.Find(MachineId("CAPCOM_GNG")) != nullptr &&
              registry.Find(MachineId("CAPCOM_LWINGS")) != nullptr,
          "the three boards are in the default catalog");
}

void Capcom2203MachineRoutesTheChannels() {
    auto machine = CreateMachine(Capcom2203Machine::kBoardGng);
    const std::vector<LogicalChannel>& channels = machine->LogicalChannels();
    Check(channels.size() == Capcom2203Machine::kChannelCount, "three FM and three SSG channels on each chip");
    Check(channels[0].RoutingGain == 2.0f * 0.20f && channels[3].RoutingGain == 2.0f * 0.40f,
          "FM and SSG take the board's route gains");
    Check(channels[6].ChannelName == "YM2 FM1", "the second chip has its own number");
}

void Capcom2203MachineRealRomMatchesTheOriginal() {
    std::printf("Capcom2203MachineRealRomMatchesTheOriginal\n");
    char* rom = nullptr;
    std::size_t size = 0;
    _dupenv_s(&rom, &size, "CHIPESTRA_ROM_ROOT");
    const std::string romRoot = rom != nullptr ? rom : "";
    std::free(rom);
    if (romRoot.empty() || ReferenceFolder("capcom_2203", "1943j", "real_game").empty()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT or CHIPESTRA_REFERENCE_DIR is not set\n");
        return;
    }
    constexpr double kFromSeconds = 1.0;
    constexpr double kUntilSeconds = 149.0;
    for (const char* game : {"1943j", "1943kai", "lwingsj", "sectionza"}) {
        std::vector<LatchWrite> latch;
        Writes original;
        const bool read = ReadRecord(ReferenceFolder("capcom_2203", game, "real_game") / "coin_start.txt", latch,
                                     original, kFromSeconds);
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
        auto* board = dynamic_cast<Capcom2203Machine*>(machine.get());
        Check(board != nullptr, (std::string(game) + ": the definition makes a two-YM2203 board").c_str());
        if (board == nullptr) continue;
        board->Initialize();

        std::uint64_t ticks = Capcom2203Machine::kBootWarmupTicks;
        Writes mine;
        const std::uint64_t fromCycle = static_cast<std::uint64_t>(kFromSeconds * Capcom2203Machine::kZ80ClockRate.hz);
        board->SetWriteObserverForTest(
            [&mine, fromCycle](std::uint64_t cycle, int chip, std::uint8_t reg, std::uint8_t value) {
                if (cycle >= fromCycle) mine.Add(chip, reg, value);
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

        std::size_t total = 0, inOrder = 0, matched = 0, written = 0;
        for (int chip = 0; chip < 2; ++chip) {
            total += original.ym[chip].size();
            written += mine.ym[chip].size();
            inOrder += CommonPrefix(original.ym[chip], mine.ym[chip]);
            matched += MatchedPerRegister(original.ym[chip], mine.ym[chip]);
        }
        std::printf("  %s: YM2203 %zu of %zu writes in order, %zu register by register (mine %zu)\n", game, inOrder, total,
                    matched, written);
        Check(total > 0 && matched * 100 >= total * 96 && written * 100 <= total * 102,
              (std::string(game) + ": the YM2203 registers get the original's values").c_str());
    }
}
