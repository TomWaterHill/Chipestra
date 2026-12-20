// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/m37710/mame_derived_m37702_adapter.h"
#include "devices/cpu/m68000/mame_derived_m68000_adapter.h"
#include "devices/sound/c140/c140_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// Namco NA-1 / NA-2: a 68000 runs the game; an M37702 sound MCU (C69 on NA-1, C70 on NA-2, with an on-chip BIOS) boots the
// 68000 and runs the sound program the game copies into the 512KB work RAM they share; the sound chip is a C219 (16 voices
// of 8-bit PCM) that reads its samples from that same work RAM. The Machine runs the game's 68000 code (no video). A song is
// requested the way the game does it: the game's own routine loads the sound data of the song's scene (a "set": four blocks of
// the mask ROM copied into the work RAM) and the request (the song number and a flag byte) is written into the request slot
// of the work RAM, which the sound program (running on the MCU) reads.
class NamcoNa1Machine final : public IMachine {
public:
    enum class GameType { Fa, Numanath };

    static constexpr std::uint64_t kMasterClockHz = 50'113'000;
    static constexpr ClockRate kMainClockRate{kMasterClockHz / 4};
    static constexpr ClockRate kMcuClockRate{kMasterClockHz / 4 / 2};  // one instruction cycle
    static constexpr std::uint32_t kC219SampleRate = 44100;
    static constexpr std::uint64_t kSliceTicks = 16;
    static constexpr std::uint64_t kFrameTicks = 3200;  // 60Hz
    static constexpr std::uint32_t kScanlines = 256;
    static constexpr std::uint32_t kVblankLine = 224;
    static constexpr std::size_t kWorkRamSize = 0x80000;
    static constexpr std::size_t kBiosSize = 0x4000;
    static constexpr std::size_t kProgramSize = 0x200000;
    static constexpr std::size_t kMaskRomSize = 0x800000;
    // The BIOS boots the game and the game's attract mode starts the sound program (11.6 s); the first request of the game itself
    // comes at 12.4 s, so the start-up run ends before it.
    static constexpr std::uint64_t kBootWarmupFrames = 192'000ull * 116 / 10;
    static constexpr std::uint64_t kInputFrameTicks = 3200;
    static constexpr std::uint64_t kBlockFrames = 256;
    static constexpr std::uint8_t kControlTrackBit = 0x80;
    // The request slot of the sound program: the song number and a flag byte (0x40: play, 0: stop) at 0x820, and the same
    // pair with the flag 0x80 (0: stop) at 0x1130. The flag 0x82 does not stop a song. The loader
    // subroutine of the game is called from a few instructions
    // written to the unused work RAM at kTrampolineAddress (it ends in an endless loop, where the 68000 stays).
    static constexpr std::uint32_t kRequestSlotAddress = 0x820;
    static constexpr std::uint32_t kRequestMirrorAddress = 0x1130;
    static constexpr std::uint8_t kRequestPlayFlag = 0x40;
    static constexpr std::uint8_t kRequestMirrorPlayFlag = 0x80;
    static constexpr std::uint8_t kRequestStopFlag = 0x00;
    static constexpr std::uint32_t kRequestSlotCount = 16;
    static constexpr std::uint32_t kTrampolineAddress = 0x16000;
    static constexpr std::uint32_t kSetVariableAddress = 0x1128;  // four words: the blocks the loader copies
    static constexpr std::uint64_t kSettleFrames = 12;
    static constexpr std::uint64_t kLoaderTimeoutFrames = 600;

    NamcoNa1Machine(GameType type, std::vector<std::uint8_t> bios, std::vector<std::uint8_t> program, std::vector<std::uint8_t> maskRom);
    ~NamcoNa1Machine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only: (register offset, data, MCU cycle) of every write to the C219.
    using WriteObserver = std::function<void(std::uint16_t, std::uint8_t, std::uint64_t)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }
    std::uint64_t McuCyclesForTest() const { return mcu_cycles_done_; }
    std::uint16_t MailboxForTest(std::uint32_t index) const { return mailbox_[index & 7]; }
    bool MainRunningForTest() const { return main_running_; }
    std::uint32_t MainPcForTest() const { return cpu_main_->Snapshot().pc; }
    void SetWorkByteForTest(std::uint32_t address, std::uint8_t value) { work_[address & (kWorkRamSize - 1)] = value; }
    std::uint8_t WorkByteForTest(std::uint32_t address) const { return work_[address & (kWorkRamSize - 1)]; }
    // Test-only: (byte address, value, seconds, 68000 pc) of every byte the 68000 writes into the work RAM below 0x1200.
    void SetMainWriteObserverForTest(std::function<void(std::uint32_t, std::uint8_t, double, std::uint32_t)> observer) { main_write_observer_ = std::move(observer); }
    void SetMailboxWriteObserverForTest(std::function<void(std::uint32_t, std::uint16_t, double)> observer) { mailbox_observer_ = std::move(observer); }

private:
    std::uint8_t MainRead(std::uint32_t address);
    void MainWrite(std::uint32_t address, std::uint8_t value);
    void MailboxWrite(std::uint32_t index, std::uint16_t data, std::uint16_t mask);
    std::uint16_t McuRead(std::uint32_t address, std::uint16_t mask);
    void McuWrite(std::uint32_t address, std::uint16_t data, std::uint16_t mask);
    std::uint16_t CustomKeyRead(std::uint32_t index);
    std::uint16_t WorkWord(std::uint32_t byte_address) const;
    void SetWorkWord(std::uint32_t byte_address, std::uint16_t value, std::uint16_t mask);
    void UpdateMainIrq();
    void AssertMainIrq(std::uint8_t level);
    void Port4Write(std::uint8_t data);
    void SyncC219(std::uint64_t samples);
    void SyncC219ToCpu();
    void RunSlice(std::uint64_t sliceEndTicks);
    void Scanline(std::uint32_t line);
    void UpdateChannelRouting();
    // Recomputes one voice's routing from the C219 registers; with `mark` (a register write inside Render()) a change
    // is marked in the sink at the sample of the voice the write came after.
    void ApplyVoiceRouting(std::uint32_t voice, bool mark);
    void RunBootWarmup();
    void ResetState();

    GameType type_;
    std::vector<std::uint8_t> bios_;
    std::vector<std::uint8_t> program_;
    std::vector<std::uint8_t> mask_rom_;

    std::array<std::uint8_t, kWorkRamSize> work_{};     // 68000 byte order
    std::array<std::uint8_t, 0x8000> mcu_ram_{};         // MCU 0x3000-0xAFFF
    std::array<std::uint8_t, 0x100000> video_{};         // 0xF00000-0xFFFFFF, not interpreted
    std::array<std::uint8_t, 0x800> eeprom_{};
    std::array<std::uint16_t, 8> mailbox_{};
    std::array<std::uint16_t, 0x80> vreg_{};
    std::uint16_t key_count_ = 0;
    std::uint16_t key_word_ = 0;
    std::uint32_t rng_ = 1;

    DeviceManager device_manager_;
    C140DeviceAdapter* c219_ = nullptr;
    std::unique_ptr<MameDerivedM37702Adapter> cpu_mcu_;
    std::unique_ptr<MameDerivedM68000Adapter> cpu_main_;
    ClockConverter main_clock_;
    ClockConverter mcu_clock_;

    std::vector<LogicalChannel> channels_;
    std::vector<std::vector<float>> c219_scratch_;
    bool channels_registered_ = false;
    LogicalChannelSink* render_sink_ = nullptr;  // the sink of the Render() call in progress
    struct RoutingShadow { float gain = -1.0f; float pan = 0.0f; };
    std::array<RoutingShadow, 16> routing_shadow_{};
    WriteObserver write_observer_;
    std::function<void(std::uint32_t, std::uint16_t, double)> mailbox_observer_;
    std::function<void(std::uint32_t, std::uint8_t, double, std::uint32_t)> main_write_observer_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t main_cycles_done_ = 0;
    std::uint64_t mcu_cycles_done_ = 0;
    std::uint64_t c219_samples_done_ = 0;
    std::uint64_t c219_block_end_samples_ = 0;
    std::uint64_t scanline_index_ = 0;  // scanlines started since reset
    std::uint8_t port4_ = 0;
    std::uint8_t port5_ = 1;
    std::uint8_t port6_ = 0;
    std::uint8_t port8_ = 0;
    bool main_running_ = false;
    bool interrupts_enabled_ = false;
    std::uint8_t main_irq_pending_ = 0;  // bit per level
    bool command_sent_since_reset_ = false;

    std::uint64_t CurrentFrame() const { return cumulative_ticks_ / kInputFrameTicks; }
    void RunSilentUntilFrame(std::uint64_t frame);
    // Loads the sound data of set `setNumber` (1-based; 0 is the first set) the way the game does: its own loader subroutine runs.
    void LoadSoundSet(std::uint32_t setNumber);
    void WriteRequest(std::uint32_t slot, std::uint8_t number, std::uint8_t flag, std::uint8_t mirrorFlag);
    std::uint32_t current_set_ = 0;
    bool main_parked_ = false;
};
