// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include "chipestra_abi.h"
#include "clock.h"
#include "device_manager.h"
#include "devices/cpu/z80/mame_derived_z80_adapter.h"
#include "devices/namco/custom/namco_custom_mcus.h"
#include "devices/namco/pacman/namco_pacman_machine.h"
#include "devices/sound/namco_wsg/namco_wsg_device_adapter.h"
#include "devices/sound/polepos/polepos_sound_circuits.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Namco Pole Position and Pole Position II: the sound as the game's own Z80 program drives it. The game program runs
// (the picture is not drawn: the video memory is plain RAM, and the two 16-bit video processors are not run) together
// with the board's custom chips, each running its own mask ROM: the 06XX bus controller, the 51XX input chip, the 53XX
// steering and switch chip, the 52XX voice player and the 54XX noise generator. The sound the board makes is the 8-voice
// waveform sound generator (four outputs per voice), the engine sound device, and the discrete circuit on the 54XX and
// 52XX outputs.
//
// A track is a request: the bytes the game's program leaves in its sound variables when the event happens (<driver><request
// command=".."><ram addr value/>), written into the game's RAM after the start-up run of the program. The program's own
// sound routine then writes the chips, as it does in the game. Reset() restores the state the start-up run left.
class NamcoPoleposMachine final : public IMachine {
public:
    enum class Board { Polepos, Polepos2 };

    // 24.576MHz / 8: the Z80; the 192kHz tick of the runtime is 16 of its cycles.
    static constexpr std::uint64_t kCpuHz = 3'072'000;
    static constexpr std::uint64_t kCyclesPerTick = 16;
    // 264 lines of 192 cycles: 60.606Hz.
    static constexpr std::uint64_t kCyclesPerLine = 192;
    static constexpr std::uint32_t kLinesPerFrame = 264;
    // The picture starts at the beginning of the vertical blanking: time zero of the board is line 240.
    static constexpr std::uint64_t kFirstLine = 240;
    static constexpr std::uint64_t kBlockTicks = 256;
    static constexpr std::uint8_t kRepeatRequestBit = 0x20;
    // Auxiliary bit 7 marks a control track (the Music Stop).
    static constexpr std::uint8_t kControlTrackBit = 0x80;

    struct Roms {
        std::vector<std::uint8_t> program;  // 0x3000 bytes at 0x0000
        std::vector<std::uint8_t> engine;   // 0x4000 bytes
        std::vector<std::uint8_t> voice;    // the 52XX's sample ROM, up to 0x8000 bytes
        std::vector<std::uint8_t> wave;     // the 256-byte waveform PROM
        std::vector<std::uint8_t> mcu51, mcu52, mcu53, mcu54;  // 1 KB each
    };
    using DriverConfig = NamcoPacmanMachine::DriverConfig;

    NamcoPoleposMachine(Roms roms, DriverConfig driver, Board board);
    ~NamcoPoleposMachine() override;

    void Initialize() override;
    void Reset() override;
    void Shutdown() override;
    std::vector<LogicalChannel>& LogicalChannels() override;
    void Render(EmuDuration duration, LogicalChannelSink* sink) override;
    void SendCommand(const MusicCommand& command) override;
    bool AcceptsCommand(const MusicCommand& command) const override;
    void OnPanOverrideCleared(std::uint32_t channelId) override;

    // Test and trace hooks.
    MameDerivedZ80Adapter& CpuForTest() { return *cpu_; }
    NamcoWsgDeviceAdapter& ChipForTest() { return *chip_; }
    Namco51xx& Mcu51ForTest() { return *mcu51_; }
    Namco52xx& Mcu52ForTest() { return *mcu52_; }
    Namco53xx& Mcu53ForTest() { return *mcu53_; }
    Namco54xx& Mcu54ForTest() { return *mcu54_; }
    std::uint8_t ReadForTest(std::uint16_t address) { return CpuRead(address); }
    void WriteForTest(std::uint16_t address, std::uint8_t value) { CpuWrite(address, value); }
    // Called for every write into the waveform generator's register window: (board time in main-CPU cycles, address, value) for the writes into 0x8000-0x8FFF.
    using RegisterObserver = std::function<void(std::uint64_t, std::uint16_t, std::uint8_t)>;
    void SetRegisterWriteObserverForTest(RegisterObserver observer) { register_observer_ = std::move(observer); }
    // Called for every write of the engine latches (time, 0 = LSB / 1 = MSB, value).
    using EngineObserver = std::function<void(std::uint64_t, int, std::uint8_t)>;
    void SetEngineWriteObserverForTest(EngineObserver observer) { engine_observer_ = std::move(observer); }
    // Called for every write into the 06XX's window (time, address, value).
    using BusObserver = std::function<void(std::uint64_t, std::uint16_t, std::uint8_t)>;
    void SetBusWriteObserverForTest(BusObserver observer) { bus_observer_ = std::move(observer); }
    // Called for every output write of the 54XX (time, output, value) and the 52XX (time, 3, value).
    void SetMcuOutputObserverForTest(std::function<void(std::uint64_t, int, std::uint8_t)> observer) { mcu_output_observer_ = std::move(observer); }
    void SetMcu54FetchObserverForTest(MameDerivedMb88xxAdapter::FetchObserver observer) { mcu54_fetch_observer_ = std::move(observer); }
    void SetOpcodeFetchObserverForTest(MameDerivedZ80Adapter::OpcodeFetchObserver observer) { fetch_observer_ = std::move(observer); }
    std::uint64_t CpuCyclesForTest() const { return cpu_cycles_done_; }
    void SetWarmupMsForTest(std::uint32_t ms) { driver_.warmupMs = ms; }

private:
    std::uint8_t CpuRead(std::uint16_t address);
    void CpuWrite(std::uint16_t address, std::uint8_t value);
    std::uint64_t Now() const { return cpu_cycles_done_ + cpu_->CyclesConsumedThisCall(); }
    void LatchWrite(unsigned output, std::uint8_t value);
    std::uint8_t Namco06DataRead();
    void Namco06DataWrite(std::uint8_t data);
    void Namco06ControlWrite(std::uint8_t data);
    void Namco06Toggle();
    void RunMcusTo(std::uint64_t cycles);
    void SyncWsg(std::uint64_t cycles);
    void SyncEngine(std::uint64_t cycles);
    void SyncDiscrete(std::uint64_t cycles);
    void RunCpuTo(std::uint64_t target);
    void RunBlock(std::uint64_t endCycles);
    void ProcessLine(std::uint64_t lineIndex);
    bool AdcInterruptActive(std::uint64_t now);
    void UpdateChannelRouting();
    void RunBootWarmup();
    void PowerOn();
    void CaptureSnapshot();
    void RestoreSnapshot();

    Roms roms_;
    DriverConfig driver_;
    Board board_;

    std::array<std::uint8_t, 0x400> ram_{};         // 0x8000, only 0x3C0 bytes are used
    std::array<std::uint8_t, 0x800> nvram_{};       // 0x3000 (mirrored at 0x3800)
    std::array<std::uint8_t, 0x1800> video_ram_{};  // 0x4000-0x57FF

    DeviceManager device_manager_;
    MameDerivedZ80Adapter* cpu_ = nullptr;
    NamcoWsgDeviceAdapter* chip_ = nullptr;
    std::unique_ptr<Namco51xx> mcu51_;
    std::unique_ptr<Namco52xx> mcu52_;
    std::unique_ptr<Namco53xx> mcu53_;
    std::unique_ptr<Namco54xx> mcu54_;
    std::unique_ptr<polepos_circuits::EngineSound> engine_;
    std::unique_ptr<polepos_circuits::DiscreteCircuit> discrete_;

    // The board's addressable latch and what hangs on it.
    std::uint8_t latch_ = 0;
    bool auto_start_mask_ = false;
    bool adc_select_ = false;

    // The 06XX.
    std::uint8_t n06_control_ = 0;
    bool n06_timer_state_ = false;
    bool n06_read_stretch_ = false;
    bool n06_timer_running_ = false;
    std::uint64_t n06_next_toggle_ = 0;
    std::uint64_t n06_period_ = 0;

    // The ADC0804: the cycle its conversion ends (0: no conversion started), and whether INTR is active.
    std::uint64_t adc_end_ = 0;
    bool adc_busy_ = false;
    bool adc_intr_ = false;
    std::uint8_t adc_result_ = 0;
    std::uint64_t handshake_done_at_ = 0;

    std::uint64_t cumulative_ticks_ = 0;
    std::uint64_t cpu_cycles_done_ = 0;
    std::uint64_t line_index_ = 0;  // the next line boundary to process
    std::uint64_t wsg_clocks_done_ = 0;
    std::uint64_t engine_done_ = 0;
    std::uint64_t discrete_done_ = 0;
    bool command_sent_since_reset_ = false;
    std::vector<std::pair<std::uint16_t, std::uint8_t>> repeated_;
    std::uint32_t hold_frames_left_ = 0;                                  // frames until the request is cleared (0 = not counting)
    std::vector<std::pair<std::uint16_t, std::uint8_t>> hold_end_;        // addresses and the values they get back when it is cleared

    std::vector<LogicalChannel> channels_;
    bool channels_registered_ = false;
    std::vector<std::vector<float>> wsg_scratch_;
    std::vector<float> engine_scratch_;
    std::array<std::vector<float>, 4> discrete_scratch_;

    MameDerivedZ80Adapter::OpcodeFetchObserver fetch_observer_;
    MameDerivedMb88xxAdapter::FetchObserver mcu54_fetch_observer_;
    RegisterObserver register_observer_;
    EngineObserver engine_observer_;
    BusObserver bus_observer_;
    std::function<void(std::uint64_t, int, std::uint8_t)> mcu_output_observer_;

    struct Snapshot {
        bool valid = false;
        std::unique_ptr<polepos_circuits::EngineSound> engine;
        std::unique_ptr<polepos_circuits::DiscreteCircuit> discrete;
        MameDerivedZ80Adapter::SavedState cpu;
        std::array<std::uint8_t, 0x400> ram{};
        std::array<std::uint8_t, 0x800> nvram{};
        std::array<std::uint8_t, 0x1800> video_ram{};
        NamcoCustomMcu::SavedState m51, m52, m53, m54;
        std::uint8_t latch = 0;
        bool auto_start_mask = false, adc_select = false;
        std::uint8_t n06_control = 0;
        bool n06_timer_state = false, n06_read_stretch = false, n06_timer_running = false;
        std::uint64_t n06_next_toggle = 0, n06_period = 0;
        std::uint64_t adc_end = 0;
        bool adc_busy = false, adc_intr = false;
        std::uint8_t adc_result = 0;
        std::uint64_t handshake_done_at = 0;
        std::uint64_t cumulative_ticks = 0, cpu_cycles_done = 0, line_index = 0, wsg_clocks_done = 0, engine_done = 0, discrete_done = 0;
    };
    Snapshot snapshot_;
};
