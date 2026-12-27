// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/sound/ym2610/ym2610_device_adapter.h"
#include "chipestra_abi.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// A sound board with a Z80 and a YM2610, where the chip, the bank registers and the sound command latch sit on the
// Z80's I/O ports. The main processor of the game is not emulated: SendCommand() writes the latch, which raises the
// NMI. The memory maps follow MAME's neogeo.cpp, psikyo.cpp (the boards with the LZ8420M) and pspikes.cpp (the
// boards of Sonic Wings).
//
// The sound programs do not all silence the running song when a new command arrives, so a new command restarts the
// board first. Command 0x00 ("Music Stop") is the restart alone.
class Z80Ym2610Machine final : public IMachine {
public:
    enum class Map { NeoGeo, Psikyo, VideoSystem };

    // Gains from the chip's outputs to the two speakers, as the MAME machine configuration routes them.
    struct Routes {
        float fmLeftToLeft;
        float fmLeftToRight;
        float fmRightToLeft;
        float fmRightToRight;
        float ssgToLeft;
        float ssgToRight;
    };

    struct Board {
        Map map;
        std::uint64_t z80Hz;  // the YM2610 runs at 8 MHz on all of these boards
        Routes routes;
        // Commands the main program sends after the reset, before any request for music.
        std::vector<std::uint8_t> bootCommands = {};
    };

    static constexpr std::uint32_t kChannelCount = Ym2610DeviceAdapter::kChannelCount;
    static constexpr std::uint64_t kYm2610Hz = 8'000'000;

    Z80Ym2610Machine(std::vector<std::uint8_t> program, std::vector<std::uint8_t> adpcmARom,
                     std::vector<std::uint8_t> adpcmBRom, const Board& board);
    ~Z80Ym2610Machine() override;

    // Reads <driver boot_commands="0x04 0x10"/>: the commands (at most 8, each 0x01-0xFF) that the game's main program
    // sends after a reset, before its first request for music. A <driver> without the attribute gives none.
    static bool ParseBootCommands(const std::string& driverXml, std::vector<std::uint8_t>& out, std::string* error);

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;

    std::uint64_t CpuClockHz() const { return board_.z80Hz; }

    // Test hook: every write of the sound CPU to the YM2610 ports, with the CPU cycle it happens at (counted from the
    // last reset).
    using YmWriteObserver = std::function<void(std::uint64_t cycles, std::uint32_t offset, std::uint8_t value)>;
    void SetYmWriteObserverForTest(YmWriteObserver observer) { ymWriteObserver_ = std::move(observer); }

private:
    std::uint8_t ReadMemory(std::uint16_t address) const;
    void WriteMemory(std::uint16_t address, std::uint8_t value);
    std::uint8_t ReadPort(std::uint8_t port);
    void WritePort(std::uint8_t port, std::uint8_t value);
    std::uint8_t ReadYm(std::uint8_t offset);
    void WriteYm(std::uint8_t offset, std::uint8_t value);
    std::uint8_t ProgramByte(std::size_t offset) const;

    void ResetBoard();
    void RunSilently(std::uint64_t frames);
    void UpdateNmi();
    void Latch(std::uint8_t value);
    void SyncSoundDevices(std::uint64_t cpuCycleMark);
    void UpdateRouting(bool mark = false);

    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> adpcmARom_;
    std::vector<std::uint8_t> adpcmBRom_;
    Board board_;

    DeviceManager deviceManager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    Ym2610DeviceAdapter* ym_ = nullptr;

    std::array<std::uint8_t, 0x800> ram_{};
    std::uint8_t latch_ = 0;
    bool latchPending_ = false;
    bool nmiEnabled_ = false;  // Neo Geo only: the sound program switches the NMI on and off
    // Neo Geo: the four bank registers (windows at F000, E000, C000, 8000). The others: bank_[0].
    std::uint8_t bank_[4] = {0, 0, 0, 0};
    bool commandSent_ = false;

    ClockConverter clockConverter_;
    std::uint64_t ticks_ = 0;
    std::uint64_t cycles_ = 0;
    std::uint64_t soundSyncCursor_ = 0;

    std::vector<LogicalChannel> channels_;
    bool channelsRegistered_ = false;
    std::vector<std::vector<float>> scratch_;
    LogicalChannelSink* renderSink_ = nullptr;
    YmWriteObserver ymWriteObserver_;

    // The SSG output rests at a constant level, which the board's analog stage does not pass.
    struct DcBlocker {
        float prevInput = 0.0f;
        float prevOutput = 0.0f;
    };
    DcBlocker ssgDc_[Ym2610DeviceAdapter::kSsgChannelCount];
};
