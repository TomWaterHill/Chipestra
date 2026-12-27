// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// The boards with a Z80 and two AY-3-8910 (Time Pilot, 1942): native tests with hand-assembled Z80 code, and the
// comparison with MAME's record of the original.
#include "ay_boards_machine_tests.h"

#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/capcom/c1942/capcom_1942_machine.h"
#include "devices/konami/timeplt/timeplt_machine.h"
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

struct Writes {
    std::array<std::vector<std::uint16_t>, 2> ay;
    void Add(int chip, std::uint8_t reg, std::uint8_t value) {
        ay[chip].push_back(static_cast<std::uint16_t>((reg << 8) | value));
    }
};

// A request of the main CPU: a command latch (0 or 1) or the interrupt trigger's level.
struct Request {
    double seconds;
    std::uint32_t address;
    std::uint8_t value;
};

// A record holds "<tag> <seconds> <frame> <address> <data> <mask>": C for the command latch, I for Time Pilot's
// interrupt trigger, S for the Z80's writes to the AY chips (and, on Time Pilot, its filters).
bool ReadRecord(const std::filesystem::path& path, bool timePilot, std::vector<Request>& requests, Writes& writes,
                double fromSeconds) {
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
        if (tag != "S") {
            requests.push_back({seconds, at, value});
            continue;
        }
        int chip = 0;
        bool isAddress = false;
        if (timePilot) {
            if (at >= 0x8000) continue;
            chip = static_cast<int>((at >> 13) & 1);
            isAddress = (at & 0x1000) != 0;
        } else {
            chip = at >= 0xC000 ? 1 : 0;
            isAddress = (at & 1) == 0;
        }
        if (isAddress) {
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

// A board of the definition `game`.xml, or null when its ROM set is missing.
std::unique_ptr<IMachine> Load(const char* game, const std::string& romRoot) {
    const auto xml = FindDefinitionXml(std::string(game) + ".xml");
    if (!xml) return nullptr;
    std::ifstream in(*xml, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    const ResourceResolver resolver{std::filesystem::path(romRoot)};
    const ResourceResolutionResult resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (parsed.Status != XmlParseStatus::Ok || !resources.Ok) return nullptr;
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                   VariantId(parsed.Definition.Variant), resources.Resources);
    if (machine != nullptr) machine->Initialize();
    return machine;
}

template <typename Board>
void Compare(const char* game, Board& board, const std::vector<Request>& requests, const Writes& original,
             double fromSeconds, double untilSeconds, const std::function<void(const Request&)>& deliver) {
    std::uint64_t ticks = Board::kBootWarmupTicks;
    Writes mine;
    const auto fromCycle = static_cast<std::uint64_t>(fromSeconds * Board::kZ80ClockRate.hz);
    board.SetWriteObserverForTest(
        [&mine, fromCycle](std::uint64_t cycle, int chip, std::uint8_t reg, std::uint8_t value) {
            if (cycle >= fromCycle) mine.Add(chip, reg, value);
        });
    const auto runTo = [&](double seconds) {
        const auto target = static_cast<std::uint64_t>(seconds * 192000.0);
        while (ticks < target) {
            const std::uint64_t step = std::min<std::uint64_t>(target - ticks, 256);
            board.Render(EmuDuration{step}, nullptr);
            ticks += step;
        }
    };
    for (const Request& request : requests) {
        if (request.seconds >= untilSeconds) break;
        runTo(request.seconds);
        deliver(request);
    }
    runTo(untilSeconds + 1.0);

    std::size_t total = 0, inOrder = 0, matched = 0, written = 0;
    for (int chip = 0; chip < 2; ++chip) {
        total += original.ay[chip].size();
        written += mine.ay[chip].size();
        inOrder += CommonPrefix(original.ay[chip], mine.ay[chip]);
        matched += MatchedPerRegister(original.ay[chip], mine.ay[chip]);
    }
    std::printf("  %s: AY %zu of %zu writes in order, %zu register by register (mine %zu)\n", game, inOrder, total,
                matched, written);
    Check(total > 0 && matched * 100 >= total * 96 && written * 100 <= total * 102,
          (std::string(game) + ": the AY registers get the original's values").c_str());
}

}  // namespace

void AyBoardsHandCommandsToTheSoundProgram() {
    // Time Pilot: the interrupt handler (mode 1) writes a counter to AY #1's register 0.
    std::vector<std::uint8_t> rom(TimePilotMachine::kSoundRomSize, 0x00);
    const std::vector<std::uint8_t> boot = {0x31, 0x00, 0x34, 0xED, 0x56, 0xFB, 0x18, 0xFE};
    const std::vector<std::uint8_t> handler = {0x21, 0x00, 0x30, 0x34, 0xFB, 0xC9};  // INC (0x3000); EI; RET
    std::copy(boot.begin(), boot.end(), rom.begin());
    std::copy(handler.begin(), handler.end(), rom.begin() + 0x38);
    TimePilotMachine pilot(rom);
    pilot.Initialize();
    pilot.SendCommand(MusicCommand{MusicCommandKind::Raw, 7});
    pilot.Render(EmuDuration{256}, nullptr);
    Check(pilot.ReadMemoryForTest(0x3000) == 1, "a command interrupts the sound program once");
    Check(pilot.LogicalChannels().size() == TimePilotMachine::kChannelCount, "six AY channels");
    Check(!pilot.AcceptsCommand(MusicCommand{MusicCommandKind::Wsg, 1}), "WSG requests are refused");
    pilot.SendCommand(MusicCommand{MusicCommandKind::Raw, TimePilotMachine::kStopCommand});
    Check(pilot.ReadMemoryForTest(0x3000) == 0, "the stop command starts the board again");

    Capcom1942Machine board(std::vector<std::uint8_t>(Capcom1942Machine::kSoundRomSize, 0),
                            std::vector<std::uint8_t>(Capcom1942Machine::kIrqPromSize, 0));
    board.Initialize();
    board.SendCommand(MusicCommand{MusicCommandKind::Raw, 0x0A});
    Check(board.ReadMemoryForTest(0x6000) == 0x0A, "a command takes the latch");
    for (int i = 0; i < 20; ++i) board.Render(EmuDuration{256}, nullptr);
    Check(board.ReadMemoryForTest(0x6000) == Capcom1942Machine::kIdleLatchValue, "the latch is idle after a frame");

    const MachineRegistry& registry = DefaultMachineRegistry();
    Check(registry.Find(MachineId("KONAMI_TIMEPILOT")) != nullptr && registry.Find(MachineId("CAPCOM_1942")) != nullptr,
          "both boards are in the default catalog");
}

void AyBoardsRealRomMatchesTheOriginal() {
    std::printf("AyBoardsRealRomMatchesTheOriginal\n");
    char* rom = nullptr;
    std::size_t size = 0;
    _dupenv_s(&rom, &size, "CHIPESTRA_ROM_ROOT");
    const std::string romRoot = rom != nullptr ? rom : "";
    std::free(rom);
    if (romRoot.empty() || ReferenceFolder("ay_boards", "timeplt", "real_game").empty()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT or CHIPESTRA_REFERENCE_DIR is not set\n");
        return;
    }
    constexpr double kFromSeconds = 1.0;
    constexpr double kUntilSeconds = 149.0;
    for (const bool timePilot : {true, false}) {
        const char* game = timePilot ? "timeplt" : "1942";
        std::vector<Request> requests;
        Writes original;
        const bool read = ReadRecord(ReferenceFolder("ay_boards", game, "real_game") / "coin_start.txt", timePilot,
                                     requests, original, kFromSeconds);
        Check(read, (std::string(game) + ": the reference record exists").c_str());
        if (!read) continue;
        auto machine = Load(game, romRoot);
        if (machine == nullptr) {
            std::printf("  SKIP: %s ROM set not found\n", game);
            continue;
        }
        if (auto* pilot = dynamic_cast<TimePilotMachine*>(machine.get())) {
            bool trigger = false;
            Compare(game, *pilot, requests, original, kFromSeconds, kUntilSeconds, [&](const Request& request) {
                if (request.address == 0xC000) {
                    pilot->LatchForTest(request.value);
                } else if (request.address == 0xC304) {
                    if (!trigger && (request.value & 1) != 0) pilot->InterruptForTest();
                    trigger = (request.value & 1) != 0;
                }
            });
        } else if (auto* board = dynamic_cast<Capcom1942Machine*>(machine.get())) {
            Compare(game, *board, requests, original, kFromSeconds, kUntilSeconds, [&](const Request& request) {
                if (request.address == 0xC800 || request.address == 0xC801) {
                    board->LatchForTest(static_cast<int>(request.address & 1), request.value);
                }
            });
        }
    }
}
