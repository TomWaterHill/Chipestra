// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// BionicCommandoMachine native tests with hand-assembled Z80 code, and the comparison with MAME's record of the
// original.
#include "bionic_machine_tests.h"

#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/capcom/bionicc/bionic_commando_machine.h"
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

// One call of the board's frame: the time and the byte the Z80 read.
struct Frame {
    double seconds;
    std::uint8_t value;
};

// A record holds "<tag> <seconds> <frame> <address> <data> <mask>": N for the main CPU's write that interrupts the
// Z80, R for the Z80's read of the MCU byte that follows it, S for its writes to the YM2151.
bool ReadRecord(const std::filesystem::path& path, std::vector<Frame>& frames, std::vector<std::uint16_t>& writes,
                double fromSeconds) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    std::uint8_t address = 0;
    double nmi = -1.0;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string tag, offset, data;
        double seconds = 0;
        std::uint64_t frame = 0;
        if (!(fields >> tag >> seconds >> frame >> offset >> data)) continue;
        const auto at = static_cast<std::uint32_t>(std::stoul(offset, nullptr, 16));
        const auto value = static_cast<std::uint8_t>(std::stoul(data, nullptr, 16));
        if (tag == "N") {
            nmi = seconds;
        } else if (tag == "R") {
            if (nmi >= 0.0) frames.push_back({nmi, value});
            nmi = -1.0;
        } else if (at == 0x8000) {
            address = value;
        } else if (seconds >= fromSeconds) {
            writes.push_back(static_cast<std::uint16_t>((address << 8) | value));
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

void BionicCommandoHandsOneCommandToAFrame() {
    // The NMI handler stores a byte other than 0xFF in 0xC000 and counts the calls in 0xC001.
    std::vector<std::uint8_t> rom(BionicCommandoMachine::kSoundRomSize, 0x00);
    const std::vector<std::uint8_t> boot = {0x31, 0x00, 0xC8, 0x18, 0xFE};
    const std::vector<std::uint8_t> handler = {0x3A, 0x00, 0xA0, 0xFE, 0xFF, 0x28, 0x03, 0x32, 0x00, 0xC0,
                                               0x21, 0x01, 0xC0, 0x34, 0xED, 0x45};
    std::copy(boot.begin(), boot.end(), rom.begin());
    std::copy(handler.begin(), handler.end(), rom.begin() + 0x66);
    BionicCommandoMachine machine(rom);
    machine.Initialize();
    machine.SendCommand(MusicCommand{MusicCommandKind::Raw, 0x2F});
    for (int i = 0; i < 40; ++i) machine.Render(EmuDuration{256}, nullptr);
    Check(machine.ReadMemoryForTest(0xC000) == 0x2F, "a command reaches the NMI handler");
    Check(machine.ReadMemoryForTest(0xA000) == BionicCommandoMachine::kIdleLatchValue, "the next frame is idle again");
    Check(!machine.AcceptsCommand(MusicCommand{MusicCommandKind::Wsg, 1}), "WSG requests are refused");
    machine.SendCommand(MusicCommand{MusicCommandKind::Raw, BionicCommandoMachine::kIdleLatchValue});
    Check(machine.ReadMemoryForTest(0xC000) == 0, "the stop command starts the board again");
    Check(DefaultMachineRegistry().Find(MachineId("CAPCOM_BIONICC")) != nullptr, "the board is in the default catalog");
}

void BionicCommandoRealRomMatchesTheOriginal() {
    std::printf("BionicCommandoRealRomMatchesTheOriginal\n");
    char* rom = nullptr;
    std::size_t size = 0;
    _dupenv_s(&rom, &size, "CHIPESTRA_ROM_ROOT");
    const std::string romRoot = rom != nullptr ? rom : "";
    std::free(rom);
    if (romRoot.empty() || ReferenceFolder("capcom_bionic", "topsecrt2", "real_game").empty()) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT or CHIPESTRA_REFERENCE_DIR is not set\n");
        return;
    }
    constexpr double kFromSeconds = 1.0;
    constexpr double kUntilSeconds = 149.0;
    std::vector<Frame> frames;
    std::vector<std::uint16_t> original;
    const bool read = ReadRecord(ReferenceFolder("capcom_bionic", "topsecrt2", "real_game") / "coin_start.txt", frames,
                                 original, kFromSeconds);
    Check(read, "topsecrt2: the reference record exists");
    const auto xml = FindDefinitionXml("topsecrt2.xml");
    if (!read || !xml) return;
    std::ifstream in(*xml, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    const ResourceResolver resolver{std::filesystem::path(romRoot)};
    const ResourceResolutionResult resources = resolver.Resolve(parsed.Definition.BuildRequiredResources());
    if (parsed.Status != XmlParseStatus::Ok || !resources.Ok) {
        std::printf("  SKIP: topsecrt2 ROM set not found\n");
        return;
    }
    auto machine = DefaultMachineRegistry().Create(MachineId(parsed.Definition.Machine),
                                                   VariantId(parsed.Definition.Variant), resources.Resources);
    auto* board = dynamic_cast<BionicCommandoMachine*>(machine.get());
    Check(board != nullptr, "topsecrt2: the definition makes a Bionic Commando board");
    if (board == nullptr) return;
    board->Initialize();

    std::uint64_t ticks = BionicCommandoMachine::kBootWarmupTicks;
    std::vector<std::uint16_t> mine;
    const auto fromCycle = static_cast<std::uint64_t>(kFromSeconds * BionicCommandoMachine::kZ80ClockRate.hz);
    board->SetWriteObserverForTest([&mine, fromCycle](std::uint64_t cycle, std::uint8_t reg, std::uint8_t value) {
        if (cycle >= fromCycle) mine.push_back(static_cast<std::uint16_t>((reg << 8) | value));
    });
    const auto runTo = [&](double seconds) {
        const auto target = static_cast<std::uint64_t>(seconds * 192000.0);
        while (ticks < target) {
            const std::uint64_t step = std::min<std::uint64_t>(target - ticks, 256);
            board->Render(EmuDuration{step}, nullptr);
            ticks += step;
        }
    };
    for (const Frame& frame : frames) {
        if (frame.seconds >= kUntilSeconds) break;
        if (frame.seconds * 192000.0 < static_cast<double>(ticks)) continue;
        runTo(frame.seconds);
        board->FrameForTest(frame.value);
    }
    runTo(kUntilSeconds + 1.0);

    const std::size_t inOrder = CommonPrefix(original, mine);
    const std::size_t matched = MatchedPerRegister(original, mine);
    std::printf("  topsecrt2: YM2151 %zu of %zu writes in order, %zu register by register (mine %zu)\n", inOrder,
                original.size(), matched, mine.size());
    Check(!original.empty() && matched * 100 >= original.size() * 96 && mine.size() * 100 <= original.size() * 102,
          "topsecrt2: the YM2151 registers get the original's values");
}
