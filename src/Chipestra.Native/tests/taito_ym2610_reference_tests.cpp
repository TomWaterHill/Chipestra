// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Real-ROM tests of the Taito games that share the YM2610 sound board (Darius II and the F2 System games)
// and of the Taito boards with the same sound CPU program layout, and of the other games on a Z80 + YM2610 board:
// the YM2610 register writes after a sound command are compared with the writes recorded from the original.

#include "taito_ym2610_reference_tests.h"

#include "chipestra_abi.h"
#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/taito/ninjaw/ninja_warriors_machine.h"
#include "devices/z80_ym2610/z80_ym2610_machine.h"
#include "machine_registry.h"
#include "pugixml/pugixml.hpp"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

const char* GetEnvVar(const char* name) {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)  // getenv is fine for a read-only test lookup
#endif
    const char* value = std::getenv(name);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
    return value != nullptr && value[0] != '\0' ? value : nullptr;
}

// (register bank, register, value)
using Write = std::tuple<int, int, int>;

// Turns address/data port writes into register writes. The timer registers (0x24-0x27) are left out: they are
// written by the interrupt handler, not by the song.
struct WriteList {
    int address[2] = {-1, -1};
    std::vector<Write> writes;
    void Port(std::uint32_t port, std::uint8_t value) {
        const int bank = static_cast<int>(port >> 1) & 1;
        if ((port & 1) == 0) {
            address[bank] = value;
        } else if (!(bank == 0 && address[0] >= 0x24 && address[0] <= 0x27)) {
            writes.emplace_back(bank, address[bank], value);
        }
    }
};

struct Case {
    const char* game;
    const char* folder;  // below CHIPESTRA_REFERENCE_DIR
    const char* track;
    std::uint32_t command;
    std::size_t compared;
    // Programs that interleave their channels by a timer are compared register by register: the share (per thousand)
    // of the first `compared` writes of the original that appear in the same order in the same register. 0 compares
    // the whole sequence.
    int share = 0;
};

// The writes of each register; the key writes (0x28) are kept apart by channel. Register 0x1C only clears the ADPCM
// end flags, and stopping ADPCM-B again while it is stopped does nothing; both are left out.
std::map<std::tuple<int, int, int>, std::vector<int>> ByRegister(const std::vector<Write>& writes, std::size_t limit) {
    std::map<std::tuple<int, int, int>, std::vector<int>> streams;
    for (std::size_t i = 0; i < writes.size() && i < limit; ++i) {
        const auto& [bank, address, value] = writes[i];
        if (bank == 0 && address == 0x1C) continue;
        std::vector<int>& stream = streams[{bank, address, bank == 0 && address == 0x28 ? value & 7 : 0}];
        if (bank == 0 && address == 0x10 && value == 0 && !stream.empty() && stream.back() == 0) continue;
        stream.push_back(value);
    }
    return streams;
}

std::size_t CommonInOrder(const std::vector<int>& a, const std::vector<int>& b) {
    std::vector<std::size_t> row(b.size() + 1, 0);
    for (const int x : a) {
        std::size_t diagonal = 0;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t above = row[j];
            row[j] = x == b[j - 1] ? diagonal + 1 : std::max(above, row[j - 1]);
            diagonal = above;
        }
    }
    return row[b.size()];
}

void CheckGame(const Case& test, const char* romRoot, const char* referenceRoot) {
    const std::filesystem::path record = std::filesystem::path(referenceRoot) / test.folder / "real_game" /
                                         test.game / (std::string(test.track) + ".txt");
    std::ifstream file(record);
    if (!file) {
        std::printf("  SKIP: no recording for %s %s\n", test.game, test.track);
        return;
    }
    WriteList expected;
    for (std::string line; std::getline(file, line);) {
        if (line.empty()) continue;
        if (line[0] == '#') {
            // What the original wrote before the command belongs to what the game was playing then.
            if (line.find(" command ") != std::string::npos) expected = WriteList{};
            continue;
        }
        std::istringstream in(line);
        double seconds = 0;
        unsigned port = 0, value = 0;
        if (in >> seconds >> port >> std::hex >> value) expected.Port(port, static_cast<std::uint8_t>(value));
    }

    const auto xml = FindDefinitionXml((std::string(test.game) + ".xml").c_str());
    if (!xml.has_value()) {
        Check(false, (std::string(test.game) + ".xml is found").c_str());
        return;
    }
    std::ifstream xmlFile(*xml, std::ios::binary);
    std::ostringstream text;
    text << xmlFile.rdbuf();
    const XmlParseResult parsed = ParseGameDefinition(text.str());
    Check(parsed.Status == XmlParseStatus::Ok, (std::string(test.game) + ".xml parses").c_str());
    if (parsed.Status != XmlParseStatus::Ok) return;
    const GameDefinition& def = parsed.Definition;

    std::vector<RequiredResource> required;
    for (const RomResourceDefinition& rom : def.Resources) {
        RequiredResource r;
        r.LogicalName = rom.Name;
        r.AcceptedNames = {rom.File};
        r.SizeBytes = rom.SizeBytes;
        r.Crc32 = rom.Crc32;
        r.Sha1 = rom.Sha1;
        if (!def.Archive.empty()) r.Archive = def.Archive;
        required.push_back(std::move(r));
    }
    const ResourceResolutionResult resolved = ResourceResolver{std::filesystem::path(romRoot)}.Resolve(required);
    if (!resolved.Ok) {
        std::printf("  SKIP: the %s ROM set is not under CHIPESTRA_ROM_ROOT\n", test.game);
        return;
    }
    MachineResources resources = resolved.Resources;
    pugi::xml_document document;
    document.load_string(text.str().c_str());
    if (const pugi::xml_node driver = document.child("chipestra").child("game").child("driver")) {
        std::ostringstream element;
        driver.print(element);
        const std::string xmlText = element.str();
        resources.Add(ResolvedResource("driver_xml", std::vector<std::uint8_t>(xmlText.begin(), xmlText.end())));
    }
    std::unique_ptr<IMachine> machine =
        DefaultMachineRegistry().Create(MachineId(def.Machine), VariantId(def.Variant), resources);
    auto* taito = dynamic_cast<NinjaWarriorsMachine*>(machine.get());
    auto* other = dynamic_cast<Z80Ym2610Machine*>(machine.get());
    Check(taito != nullptr || other != nullptr, (std::string(test.game) + " is played by a YM2610 board").c_str());
    if (taito == nullptr && other == nullptr) return;
    machine->Initialize();

    WriteList actual;
    const auto observe = [&actual](std::uint64_t, std::uint32_t offset, std::uint8_t value) {
        actual.Port(offset, value);
    };
    if (taito != nullptr) taito->SetYmWriteObserverForTest(observe);
    else other->SetYmWriteObserverForTest(observe);
    MusicCommand command;
    command.Kind = MusicCommandKind::Raw;
    command.Value = test.command;
    machine->SendCommand(command);
    LogicalChannelSink sink;
    // The comparison register by register needs some more writes than it compares, as the channels interleave.
    const std::size_t wanted = test.share == 0 ? test.compared : test.compared * 2;
    for (int block = 0; block < 750 * 8 && actual.writes.size() < wanted; ++block) {
        machine->Render(EmuDuration{256}, &sink);
        sink.ClearAll();
    }

    if (test.share != 0) {
        const auto original = ByRegister(expected.writes, test.compared);
        auto played = ByRegister(actual.writes, wanted);
        std::size_t total = 0, common = 0;
        for (const auto& [key, values] : original) {
            total += values.size();
            common += CommonInOrder(values, played[key]);
        }
        const std::size_t share = total == 0 ? 0 : common * 1000 / total;
        std::printf("  %s %s: %zu of %zu writes as in the original, register by register\n", test.game, test.track,
                    common, total);
        Check(expected.writes.size() >= test.compared && share >= static_cast<std::size_t>(test.share),
              (std::string(test.game) + " " + test.track + " writes as the original does").c_str());
        return;
    }

    std::size_t same = 0;
    while (same < test.compared && same < actual.writes.size() && same < expected.writes.size() &&
           actual.writes[same] == expected.writes[same]) {
        ++same;
    }
    std::printf("  %s %s: %zu of %zu writes as in the original\n", test.game, test.track, same, test.compared);
    Check(same == test.compared, (std::string(test.game) + " " + test.track + " writes as the original does").c_str());
}

}  // namespace

void TaitoYm2610RealRomWritesMatchTheOriginal() {
    std::printf("TaitoYm2610RealRomWritesMatchTheOriginal\n");
    const char* romRoot = GetEnvVar("CHIPESTRA_ROM_ROOT");
    const char* referenceRoot = GetEnvVar("CHIPESTRA_REFERENCE_DIR");
    if (romRoot == nullptr || referenceRoot == nullptr) {
        std::printf("  SKIP: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are needed\n");
        return;
    }
    // PuLiRuLa's driver runs two timers, so the order of its writes depends on when a command arrives; only the
    // writes before the two timers first interleave are compared. The same holds for Nastar (rastsag2).
    const Case cases[] = {
        {"darius2", "taito_ninjaw", "C0A", 0x0a, 2000},  {"darius2", "taito_ninjaw", "C0F", 0x0f, 2000},
        {"cameltryj", "taito_f2", "C0B", 0x0b, 2000},    {"dondokodj", "taito_f2", "C09", 0x09, 2000},
        {"gunfrontj", "taito_f2", "C39", 0x39, 2000},    {"pulirulaj", "taito_f2", "C1A", 0x1a, 500},
        {"ainfernoj", "taito_ym2610", "C0A", 0x0a, 2000}, {"topland", "taito_ym2610", "C0B", 0x0b, 2000},
        {"rastsag2", "taito_ym2610", "C2C", 0x2c, 1000},  {"syvalion", "taito_ym2610", "C38", 0x38, 2000},
        {"othunderj", "taito_ym2610", "C07", 0x07, 2000},
        {"chasehqj", "taito_ym2610", "C71", 0x71, 4000},    {"contcircj", "taito_ym2610", "C0A", 0x0a, 4000},
        {"nightstrj", "taito_ym2610", "C3E", 0x3e, 4000},  {"raimaisj", "taito_ym2610", "C06", 0x06, 4000},
        {"aof", "z80_ym2610", "C29", 0x29, 2000, 990},          {"fatfury1", "z80_ym2610", "C31", 0x31, 2000, 990},
        {"galaxyfg", "z80_ym2610", "C31", 0x31, 2000, 990},     {"kof94", "z80_ym2610", "C22", 0x22, 2000, 990},
        {"mslug", "z80_ym2610", "C02", 0x02, 400, 990},         {"samsho", "z80_ym2610", "C53", 0x53, 2000, 990},
        {"twinspri", "z80_ym2610", "C02", 0x02, 1000, 990},     {"s1945nj", "z80_ym2610", "C2D", 0x2d, 2000, 990},
        {"sonicwi", "z80_ym2610", "C39", 0x39, 2000, 990},
    };
    for (const Case& test : cases) CheckGame(test, romRoot, referenceRoot);
}
