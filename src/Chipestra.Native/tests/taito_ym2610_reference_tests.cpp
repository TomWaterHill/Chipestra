// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// Real-ROM tests of the Taito games that share the YM2610 sound board (Darius II and the F2 System games):
// the YM2610 register writes after a sound command are compared with the writes recorded from the original.

#include "taito_ym2610_reference_tests.h"

#include "chipestra_abi.h"
#include "default_machine_catalog.h"
#include "definition_xml_locator.h"
#include "devices/taito/ninjaw/ninja_warriors_machine.h"
#include "machine_registry.h"
#include "resource_resolver.h"
#include "test_support.h"
#include "xml_definition_parser.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
};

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
        if (line.empty() || line[0] == '#') continue;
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
    std::unique_ptr<IMachine> machine =
        DefaultMachineRegistry().Create(MachineId(def.Machine), VariantId(def.Variant), resolved.Resources);
    auto* board = dynamic_cast<NinjaWarriorsMachine*>(machine.get());
    Check(board != nullptr, (std::string(test.game) + " is played by the YM2610 board").c_str());
    if (board == nullptr) return;
    board->Initialize();

    WriteList actual;
    board->SetYmWriteObserverForTest(
        [&actual](std::uint64_t, std::uint32_t offset, std::uint8_t value) { actual.Port(offset, value); });
    MusicCommand command;
    command.Kind = MusicCommandKind::Raw;
    command.Value = test.command;
    board->SendCommand(command);
    LogicalChannelSink sink;
    for (int block = 0; block < 750 * 6 && actual.writes.size() < test.compared; ++block) {
        board->Render(EmuDuration{256}, &sink);
        sink.ClearAll();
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
    // writes before the two timers first interleave are compared.
    const Case cases[] = {
        {"darius2", "taito_ninjaw", "C0A", 0x0a, 2000},  {"darius2", "taito_ninjaw", "C0F", 0x0f, 2000},
        {"cameltryj", "taito_f2", "C0B", 0x0b, 2000},    {"dondokodj", "taito_f2", "C09", 0x09, 2000},
        {"gunfrontj", "taito_f2", "C39", 0x39, 2000},    {"pulirulaj", "taito_f2", "C1A", 0x1a, 500},
    };
    for (const Case& test : cases) CheckGame(test, romRoot, referenceRoot);
}
