// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/m6809/mame_derived_m6809_adapter.h"
#include "devices/sound/c140/c140_device_adapter.h"
#include "devices/sound/ym2151/ym2151_device_adapter.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

// The sound board of Namco System 2: an MC6809E (2.048MHz) with a 128 KB banked program ROM, a YM2151 and a C140 (24 PCM
// voices, 21.333kHz) whose sample ROM is two 8-bit voice ROMs. The main 68000 talks to it through a 2 KB dual-port RAM; the
// Machine writes the requests the game's main CPU writes there: a song or sound number in a slot's command byte and the
// "request" flag (0x40) in the byte after it; the sound program answers with 0x80 in the flag.
class NamcoSystem2Machine final : public IMachine {
public:
    static constexpr ClockRate kAudioCpuClockRate{2'048'000};
    static constexpr ClockRate kYm2151ClockRate{3'579'545};
    // 49.152MHz / 384 / 6.
    static constexpr std::uint32_t kC140ClockHz = 21'333;
    static constexpr std::uint64_t kIrqPeriodTicks = 1600;  // 120Hz
    static constexpr std::uint64_t kSliceTicks = 32;

    static constexpr std::uint16_t kSongSlot = 0x100;
    static constexpr std::uint16_t kEffectSlot = 0x200;
    static constexpr std::uint16_t kThirdSlot = 0x202;
    static constexpr std::uint16_t kFrameFlagOffset = 0x500;
    static constexpr std::uint8_t kFrameFlagValue = 0x80;
    static constexpr std::uint16_t kFrameParameterOffset = 0x520;
    static constexpr std::uint8_t kFrameParameterValue = 0x66;
    static constexpr std::uint16_t kRaceMusicOffset = 0x521;
    static constexpr std::uint64_t kFrameParameterDelay = 119;
    static constexpr std::uint64_t kRaceStartFrames = 125;
    static constexpr std::uint64_t kFramePeriodTicks = 3200;  // 60 Hz
    static constexpr std::uint8_t kThirdSlotFirst = 0x02;
    static constexpr std::uint8_t kThirdSlotLimit = 0x10;  // an effect request below this number goes to the third slot
    static constexpr std::uint16_t kHandshakeOffset = 0x3A;
    static constexpr std::uint8_t kHandshakeValue = 0xA6;
    static constexpr std::uint8_t kRequestFlag = 0x40;
    static constexpr std::uint16_t kBankOffsetByte = 0x7F9;
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    // The program ROM: 128 KB (eight 16 KB banks) or, for a game with two program ROMs, 256 KB (sixteen banks).
    static constexpr std::size_t kAudioRomSize = 0x20000;
    static constexpr std::size_t kLargeAudioRomSize = 0x40000;
    static constexpr std::uint64_t kBootWarmupFrames = 96'000ull;  // 0.5 s
    static constexpr std::uint64_t kBlockFrames = 256;

    struct Mix {
        float ym2151;  // route gain of the YM2151 to each speaker
        float c140;    // route gain of the C140 to each speaker
    };

    NamcoSystem2Machine(std::vector<std::uint8_t> audio_rom, std::vector<std::uint8_t> voice1, std::vector<std::uint8_t> voice2, Mix mix);
    // The System 21 sound board: the same program and chips, the sample ROMs are four 8-bit ROMs placed at `word_offsets`
    // (in 16-bit words of a 4 MB image; a ROM that is absent is empty).
    NamcoSystem2Machine(std::vector<std::uint8_t> audio_rom, std::array<std::vector<std::uint8_t>, 4> voices,
                        std::array<std::uint32_t, 4> word_offsets, Mix mix);
    ~NamcoSystem2Machine() override;

    // A byte of the dual-port RAM that the main board sets up before the sound program starts (Winning Run: Suzuka Grand Prix
    // sets the sample bank number its effects use). Applied at every start of the board.
    void SetDualPortPreset(std::uint16_t offset, std::uint8_t value) { dpram_preset_.emplace_back(offset, value); }
    // A byte the main board changes while the sound program starts: it holds `first` until the program has read it, then
    // `then`. Burning Force waits for 0xA6 and then for 0x6A at offset 0x7FD before it starts.
    void SetStartupByte(std::uint16_t offset, std::uint8_t first, std::uint8_t then) {
        SetDualPortPreset(offset, first);
        startup_offset_ = offset & 0x7ff;
        startup_first_ = first;
        startup_then_ = then;
        has_startup_byte_ = true;
    }
    // The sound program of Winning Run: Suzuka Grand Prix has a third request slot (effect requests 0x02-0x0F start its race
    // music); the sound programs of the other games do not.
    void EnableThirdSlot() { third_slot_enabled_ = true; }
    // Where the game's main CPU writes its requests. The default is the song slot 0x100 and the effect slot 0x200, each a number
    // followed by the request flag.
    void SetRequestSlots(std::uint16_t song, std::uint16_t effect) {
        song_slot_ = song;
        effect_slot_ = effect;
    }

    // Dragon Saber's sound program adds the byte at offset 0x7F9 (set by the game's main CPU) to the bank numbers of its
    // song and sample tables: 0 is the game's own set, `bank` the arranged songs of Dragon Spirit under the same numbers. A
    // command number with the high byte 1 selects the arranged set.
    void SetArrangeBank(std::uint8_t bank) { arrange_bank_ = bank; }
    bool AcceptsWideCommand() const override { return arrange_bank_ != 0; }

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test-only observation points: (is_ym2151, offset, value, cycle of the audio CPU).
    using WriteObserver = std::function<void(bool, std::uint16_t, std::uint8_t, std::uint64_t)>;
    void SetWriteObserverForTest(WriteObserver observer) { write_observer_ = std::move(observer); }
    // Test-only: called for every program ROM read of the audio CPU (address of the 6809, value).
    using ReadObserver = std::function<void(std::uint16_t, std::uint8_t)>;
    void SetRomReadObserverForTest(ReadObserver observer) { rom_read_observer_ = std::move(observer); }
    std::uint16_t AudioPcForTest() const { return cpu_->Snapshot().pc; }
    std::uint64_t AudioCyclesForTest() const { return cpu_cycles_done_; }
    std::uint8_t DualPortForTest(std::uint16_t offset) const { return dpram_[offset & 0x7ff]; }
    void WriteDualPortForTest(std::uint16_t offset, std::uint8_t value) { dpram_[offset & 0x7ff] = value; }

private:
    std::uint8_t AudioRead(std::uint16_t address);
    void AudioWrite(std::uint16_t address, std::uint8_t value);
    std::uint64_t AudioNowCycles() const;
    void SyncYm2151(std::uint64_t clocks);
    void SyncC140(std::uint64_t samples);
    void SyncYm2151ToCpu();
    void SyncC140ToCpu();
    void UpdateFirq();
    void RunSlice(std::uint64_t sliceEndTicks);
    void UpdateChannelRouting();
    // Recomputes the routing of one channel from the chip's registers. With `mark` (a register write inside Render()),
    // a change is marked in the sink at the sample of the channel the write came after.
    void ApplyYm2151Routing(std::uint32_t ch, bool mark);
    void ApplyC140Routing(std::uint32_t voice, bool mark);
    void RunBootWarmup();
    void ResetState();

    static constexpr std::uint32_t kYm2151Base = 0;
    static constexpr std::uint32_t kC140Base = kYm2151Base + Ym2151DeviceAdapter::kChannelCount;

    std::vector<std::uint8_t> audio_rom_;
    std::vector<std::uint16_t> voice_words_;
    Mix mix_;
    bool system21_ = false;
    bool third_slot_enabled_ = false;
    std::uint16_t song_slot_ = kSongSlot;
    std::uint16_t effect_slot_ = kEffectSlot;
    std::uint8_t arrange_bank_ = 0;
    std::array<std::uint8_t, 0x800> dpram_{};
    std::vector<std::pair<std::uint16_t, std::uint8_t>> dpram_preset_;
    bool has_startup_byte_ = false;
    bool startup_byte_pending_ = false;
    std::uint16_t startup_offset_ = 0;
    std::uint8_t startup_first_ = 0;
    std::uint8_t startup_then_ = 0;
    std::array<std::uint8_t, 0x2000> ram_{};
    std::uint32_t bank_ = 0;

    DeviceManager device_manager_;
    MameDerivedM6809Adapter* cpu_ = nullptr;
    Ym2151DeviceAdapter* ym2151_ = nullptr;
    C140DeviceAdapter* c140_ = nullptr;
    ClockConverter clock_converter_;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t ym2151_clocks_done_ = 0;
    std::uint64_t ym2151_block_end_clocks_ = 0;
    std::uint64_t c140_samples_done_ = 0;
    std::uint64_t c140_block_end_samples_ = 0;
    std::uint64_t irq_pulses_ = 0;
    bool command_sent_since_reset_ = false;
    // Race music of Winning Run: Suzuka Grand Prix: the third request slot, with the two bytes the game writes every frame.
    bool frame_writes_active_ = false;
    std::uint8_t race_music_ = 9;  // the number the game writes for the race music
    std::uint64_t frame_write_next_tick_ = 0;
    std::uint64_t frame_write_count_ = 0;

    std::vector<std::vector<float>> c140_scratch_;
    std::vector<std::vector<float>> ym2151_scratch_;
    std::vector<LogicalChannel> channels_;
    LogicalChannelSink* render_sink_ = nullptr;  // the sink of the Render() call in progress
    struct RoutingShadow { float gain = -1.0f; float pan = 0.0f; };
    std::array<RoutingShadow, 8> ym2151_routing_{};
    std::array<RoutingShadow, 24> c140_routing_{};
    bool channels_registered_ = false;
    WriteObserver write_observer_;
    ReadObserver rom_read_observer_;
};
