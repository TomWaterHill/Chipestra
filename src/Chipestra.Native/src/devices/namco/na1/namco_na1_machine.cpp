// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "namco_na1_machine.h"

#include <algorithm>
#include <string>
#include <utility>

namespace {
// The 68000 reaches the MCU through eight 16-bit mailbox words at 0x3F8000.
constexpr std::uint32_t kMailboxBase = 0x3F8000;
constexpr std::uint32_t kMailboxEnd = 0x400000;
constexpr std::uint32_t kMaskRomBase = 0x400000;
constexpr std::uint32_t kProgramBase = 0xC00000;
constexpr std::uint32_t kEepromBase = 0xE00000;
constexpr std::uint32_t kKeyBase = 0xE40000;
constexpr std::uint32_t kVregBase = 0xEFFF00;
constexpr std::uint32_t kVideoBase = 0xF00000;

// The sound data of a scene is four blocks of the mask ROM that the game's loader copies into the work RAM; a set is the
// four words the loader reads from 0x1128 (the blocks are numbered in units of 64 KB, see LoadSoundSet). The sets are the ones
// the game's scene code sets before it calls the loader, in the order the XML's <driver><set> elements declare them.
struct SoundSet {
    std::uint16_t blocks[4];
};
// Numan Athletics: the loader subroutine at 0xC12BDC; the first six sets are the ones of the game's menu, title and result
// scenes, the others (at 0x1128 = 0 or 1, 0x112C = 6, 0x112E = 5) the data of one event each.
constexpr std::uint32_t kNumanLoaderAddress = 0xC12BDC;
constexpr SoundSet kNumanSets[] = {
    {{0, 0x08, 6, 4}},  // 1: title, attract and the sound test's set
    {{0, 0x00, 2, 4}},  // 2
    {{1, 0x2C, 2, 4}},  // 3
    {{1, 0x10, 2, 4}},  // 4
    {{0, 0x08, 6, 5}},  // 5
    {{0, 0x10, 2, 4}},  // 6
    {{1, 0x0E, 6, 5}},  // 7
    {{1, 0x0A, 6, 5}},  // 8
    {{1, 0x0C, 6, 5}},  // 9
    {{1, 0x2A, 6, 5}},  // 10
    {{1, 0x2C, 6, 5}},  // 11
};

// The request slots a track can select (the track's request number, 0 to 7): the slot index in the 16 slot pairs at 0x820.
constexpr std::uint32_t kRequestSlots[8] = {0, 5, 6, 7, 4, 8, 9, 2};
}  // namespace

NamcoNa1Machine::NamcoNa1Machine(GameType type, std::vector<std::uint8_t> bios, std::vector<std::uint8_t> program, std::vector<std::uint8_t> maskRom)
    : type_(type), bios_(std::move(bios)), program_(std::move(program)), mask_rom_(std::move(maskRom)),
      main_clock_(kNativeRuntimeTickRateHz, kMainClockRate), mcu_clock_(kNativeRuntimeTickRateHz, kMcuClockRate) {
    bios_.resize(kBiosSize, 0);
    program_.resize(kProgramSize, 0);
    mask_rom_.resize(kMaskRomSize, 0);
}

NamcoNa1Machine::~NamcoNa1Machine() = default;

void NamcoNa1Machine::SyncC219ToCpu() {
    SyncC219(std::min<std::uint64_t>(cpu_mcu_->CyclesExecutedTotal() * kC219SampleRate / kMcuClockRate.hz, c219_block_end_samples_));
}

std::uint16_t NamcoNa1Machine::WorkWord(std::uint32_t a) const {
    a &= ~1u;
    if (a + 1 >= kWorkRamSize) return 0;
    return static_cast<std::uint16_t>(work_[a] | (work_[a + 1] << 8));  // the MCU reads the bytes little-endian
}

void NamcoNa1Machine::SetWorkWord(std::uint32_t a, std::uint16_t value, std::uint16_t mask) {
    a &= ~1u;
    if (a + 1 >= kWorkRamSize) return;
    if ((mask & 0x00ff) != 0) work_[a] = static_cast<std::uint8_t>(value);
    if ((mask & 0xff00) != 0) work_[a + 1] = static_cast<std::uint8_t>(value >> 8);
}

// The custom key chip of the game board: it identifies the game and returns a changing number.
std::uint16_t NamcoNa1Machine::CustomKeyRead(std::uint32_t index) {
    const std::uint16_t old = key_count_;
    do {
        rng_ = rng_ * 1103515245u + 12345u;
        key_count_ = static_cast<std::uint16_t>(rng_ >> 8);
    } while (key_count_ == old);
    switch (type_) {
    case GameType::Fa:
        if (index == 2) return 0x015d;
        if (index == 4) return key_count_;
        break;
    case GameType::Numanath:
        if (index == 1) return 0x0167;
        if (index == 2) return key_count_;
        break;
    }
    return static_cast<std::uint16_t>(rng_ >> 4);
}

std::uint8_t NamcoNa1Machine::MainRead(std::uint32_t address) {
    address &= 0xFFFFFF;
    if (address < kWorkRamSize) return work_[address];
    if (address >= kMailboxBase && address < kMailboxEnd) {
        const std::uint16_t word = mailbox_[((address - kMailboxBase) >> 1) & 7];
        return static_cast<std::uint8_t>((address & 1) != 0 ? word : word >> 8);
    }
    if (address >= kMaskRomBase && address < kProgramBase) return mask_rom_[address - kMaskRomBase];
    if (address >= kProgramBase && address < kEepromBase) return program_[address - kProgramBase];
    if (address >= kEepromBase && address < kEepromBase + 0x1000) {
        return (address & 1) != 0 ? eeprom_[(address - kEepromBase) >> 1] : std::uint8_t{0};
    }
    if (address >= kKeyBase && address < kKeyBase + 0x10) {
        const std::uint32_t index = (address - kKeyBase) >> 1;
        if ((address & 1) == 0) key_word_ = CustomKeyRead(index);
        return static_cast<std::uint8_t>((address & 1) != 0 ? key_word_ : key_word_ >> 8);
    }
    if (address >= kVregBase && address < kVideoBase) {
        const std::uint16_t word = vreg_[(address - kVregBase) >> 1];
        return static_cast<std::uint8_t>((address & 1) != 0 ? word : word >> 8);
    }
    if (address >= kVideoBase) return video_[address - kVideoBase];
    return 0;
}

void NamcoNa1Machine::MailboxWrite(std::uint32_t index, std::uint16_t data, std::uint16_t mask) {
    index &= 7;
    if (index == 4) cpu_mcu_->SetIrqLine(MameDerivedM37702Adapter::M37710_LINE_IRQ0, true);
    mailbox_[index] = static_cast<std::uint16_t>((mailbox_[index] & ~mask) | (data & mask));
    if (mailbox_observer_) mailbox_observer_(index, mailbox_[index], static_cast<double>(cumulative_ticks_) / kNativeRuntimeTickRateHz);
    // The BIOS of NA-2 does not answer the version request: the board answers it with its version string.
    if (type_ == GameType::Numanath && work_[0xf72] == 7) {
        static constexpr std::uint16_t kVersion[8] = {0x534e, 0x2d41, 0x4942, 0x534f, 0x7620, 0x7265, 0x2e31, 0x3133};
        for (std::uint32_t i = 0; i < 8; ++i) {
            work_[0x1000 + i * 2] = static_cast<std::uint8_t>(kVersion[i] >> 8);
            work_[0x1000 + i * 2 + 1] = static_cast<std::uint8_t>(kVersion[i]);
        }
    }
}

void NamcoNa1Machine::MainWrite(std::uint32_t address, std::uint8_t value) {
    address &= 0xFFFFFF;
    if (address < kWorkRamSize) {
        work_[address] = value;
        if (main_write_observer_ && address < 0x1200) main_write_observer_(address, value, static_cast<double>(cumulative_ticks_) / kNativeRuntimeTickRateHz, cpu_main_->Snapshot().pc);
    } else if (address >= kMailboxBase && address < kMailboxEnd) {
        const std::uint32_t index = (address - kMailboxBase) >> 1;
        if ((address & 1) != 0) MailboxWrite(index, value, 0x00ff);
        else MailboxWrite(index, static_cast<std::uint16_t>(value << 8), 0xff00);
    } else if (address >= kEepromBase && address < kEepromBase + 0x1000) {
        if ((address & 1) != 0) eeprom_[(address - kEepromBase) >> 1] = value;
    } else if (address >= kVregBase && address < kVideoBase) {
        const std::uint32_t index = (address - kVregBase) >> 1;
        std::uint16_t& word = vreg_[index];
        word = (address & 1) != 0 ? static_cast<std::uint16_t>((word & 0xff00) | value) : static_cast<std::uint16_t>((word & 0x00ff) | (value << 8));
        // Writing the interrupt mask (word 0x1A) is what switches the interrupts on.
        if (index == 0x1a / 2) interrupts_enabled_ = true;
    } else if (address >= kVideoBase) {
        video_[address - kVideoBase] = value;
    }
}

std::uint16_t NamcoNa1Machine::McuRead(std::uint32_t address, std::uint16_t mask) {
    if (address >= 0x800 && address < 0x1000) return static_cast<std::uint16_t>(mailbox_[(address >> 1) & 7] & mask);
    if (address >= 0x1000 && address < 0x2000) {
        SyncC219ToCpu();
        std::uint16_t value = 0;
        if ((mask & 0x00ff) != 0) value |= c219_->Read8(static_cast<std::uint16_t>((address & 0x1ff) ^ 1));
        if ((mask & 0xff00) != 0) value |= static_cast<std::uint16_t>(c219_->Read8(static_cast<std::uint16_t>(((address + 1) & 0x1ff) ^ 1)) << 8);
        return static_cast<std::uint16_t>(value & mask);
    }
    if (address >= 0x2000 && address < 0x3000) return static_cast<std::uint16_t>(WorkWord(address - 0x2000) & mask);
    if (address >= 0x3000 && address < 0xB000) {
        const std::uint32_t o = (address - 0x3000) & ~1u;
        return static_cast<std::uint16_t>((mcu_ram_[o] | (mcu_ram_[o + 1] << 8)) & mask);
    }
    if (address >= 0x200000 && address < 0x200000 + kWorkRamSize) return static_cast<std::uint16_t>(WorkWord(address - 0x200000) & mask);
    return 0;
}

void NamcoNa1Machine::McuWrite(std::uint32_t address, std::uint16_t data, std::uint16_t mask) {
    if (address >= 0x800 && address < 0x1000) {
        const std::uint32_t index = (address >> 1) & 7;
        mailbox_[index] = static_cast<std::uint16_t>((mailbox_[index] & ~mask) | (data & mask));
        return;
    }
    if (address >= 0x1000 && address < 0x2000) {
        SyncC219ToCpu();
        if ((mask & 0x00ff) != 0) {
            const std::uint16_t reg = static_cast<std::uint16_t>((address & 0x1ff) ^ 1);
            c219_->Write8(reg, static_cast<std::uint8_t>(data));
            if (reg < 0x100 && (reg & 0xf) <= 1) ApplyVoiceRouting(reg >> 4, true);
            if (write_observer_) write_observer_(reg, static_cast<std::uint8_t>(data), cpu_mcu_->CyclesExecutedTotal());
        }
        if ((mask & 0xff00) != 0) {
            const std::uint16_t reg = static_cast<std::uint16_t>(((address + 1) & 0x1ff) ^ 1);
            c219_->Write8(reg, static_cast<std::uint8_t>(data >> 8));
            if (reg < 0x100 && (reg & 0xf) <= 1) ApplyVoiceRouting(reg >> 4, true);
            if (write_observer_) write_observer_(reg, static_cast<std::uint8_t>(data >> 8), cpu_mcu_->CyclesExecutedTotal());
        }
        return;
    }
    if (address >= 0x2000 && address < 0x3000) {
        SetWorkWord(address - 0x2000, data, mask);
        return;
    }
    if (address >= 0x3000 && address < 0xB000) {
        const std::uint32_t o = (address - 0x3000) & ~1u;
        if ((mask & 0x00ff) != 0) mcu_ram_[o] = static_cast<std::uint8_t>(data);
        if ((mask & 0xff00) != 0) mcu_ram_[o + 1] = static_cast<std::uint8_t>(data >> 8);
        return;
    }
    if (address >= 0x200000 && address < 0x200000 + kWorkRamSize) SetWorkWord(address - 0x200000, data, mask);
}

void NamcoNa1Machine::UpdateMainIrq() {
    std::uint8_t level = 0;
    for (std::uint8_t l = 7; l >= 1; --l) {
        if ((main_irq_pending_ & (1u << l)) != 0) {
            level = l;
            break;
        }
    }
    cpu_main_->SetInterruptLevel(level);
}

void NamcoNa1Machine::AssertMainIrq(std::uint8_t level) {
    main_irq_pending_ = static_cast<std::uint8_t>(main_irq_pending_ | (1u << level));
    UpdateMainIrq();
}

void NamcoNa1Machine::Port4Write(std::uint8_t data) {
    // A rising edge of bit 3 releases the reset of the 68000 (the BIOS has written its vectors by then).
    if ((data & 0x08) != 0 && (port4_ & 0x08) == 0) {
        cpu_main_->Reset();
        main_running_ = true;
    }
    port4_ = data;
}

void NamcoNa1Machine::Initialize() {
    auto c219 = std::make_unique<C140DeviceAdapter>(C140DeviceAdapter::Type::C219, kC219SampleRate);
    c219_ = c219.get();
    c219_->SetExternalBytes(work_.data(), work_.size());
    device_manager_.Add(std::move(c219));

    channels_.clear();
    for (std::uint32_t v = 0; v < 16; ++v) {
        LogicalChannel channel;
        channel.Id = v;
        channel.DeviceName = "C219";
        channel.ChannelName = "Voice" + std::to_string(v + 1);
        channel.NativeSampleRate = kC219SampleRate;
        channel.RoutingGain = 0.0f;
        channels_.push_back(std::move(channel));
    }
    channels_registered_ = false;
    c219_scratch_.assign(16, {});

    ResetState();
    RunBootWarmup();
}

void NamcoNa1Machine::ResetState() {
    routing_shadow_.fill(RoutingShadow{});
    work_.fill(std::uint8_t{0});
    mcu_ram_.fill(std::uint8_t{0});
    video_.fill(std::uint8_t{0});
    eeprom_.fill(std::uint8_t{0xff});
    mailbox_.fill(std::uint16_t{0});
    vreg_.fill(std::uint16_t{0});
    key_count_ = 0;
    key_word_ = 0;
    rng_ = 1;
    port4_ = 0;
    port5_ = 1;
    port6_ = 0;
    port8_ = 0;
    main_running_ = false;
    interrupts_enabled_ = false;
    main_irq_pending_ = 0;

    cpu_mcu_ = std::make_unique<MameDerivedM37702Adapter>();
    cpu_mcu_->SetInternalRom(bios_);
    cpu_mcu_->SetExternalCallbacks([this](std::uint32_t addr, std::uint16_t mask) { return McuRead(addr, mask); },
                                   [this](std::uint32_t addr, std::uint16_t data, std::uint16_t mask) { McuWrite(addr, data, mask); });
    cpu_mcu_->SetPortCallbacks(4, [this]() { return port4_; }, [this](std::uint8_t value) { Port4Write(value); });
    // Bit 0 of port 5 must mirror bit 1 (the BIOS checks it).
    cpu_mcu_->SetPortCallbacks(5, [this]() { return port5_; }, [this](std::uint8_t value) {
        port5_ = static_cast<std::uint8_t>((value & 0xfe) | ((value & 2) >> 1));
    });
    cpu_mcu_->SetPortCallbacks(6, []() { return std::uint8_t{0}; }, [this](std::uint8_t value) { port6_ = value; });
    // Port 7 reads the input selected by port 6: nothing is pressed (the active-low inputs read 1).
    cpu_mcu_->SetPortCallbacks(7, []() { return std::uint8_t{0xff}; }, [](std::uint8_t) {});
    cpu_mcu_->SetPortCallbacks(8, [this]() { return port8_; }, [this](std::uint8_t value) { port8_ = value; });
    for (int ch = 0; ch < 8; ++ch) cpu_mcu_->SetAnalogCallback(ch, []() { return std::uint16_t{0xffff}; });
    cpu_mcu_->Reset();

    cpu_main_ = std::make_unique<MameDerivedM68000Adapter>();
    cpu_main_->SetMemoryCallbacks([this](std::uint32_t address) { return MainRead(address); },
                                  [this](std::uint32_t address, std::uint8_t value) { MainWrite(address, value); });
    cpu_main_->SetAutovectorAcknowledgeCallback([this](std::uint8_t level) {
        main_irq_pending_ = static_cast<std::uint8_t>(main_irq_pending_ & ~(1u << level));
        UpdateMainIrq();
    });

    c219_->Reset();
    cumulative_ticks_ = 0;
    main_cycles_done_ = 0;
    mcu_cycles_done_ = 0;
    c219_samples_done_ = 0;
    c219_block_end_samples_ = 0;
    scanline_index_ = 0;
    command_sent_since_reset_ = false;
    current_set_ = 0;
    main_parked_ = false;
}

void NamcoNa1Machine::RunSilentUntilFrame(std::uint64_t frame) {
    while (CurrentFrame() < frame) Render(EmuDuration{kBlockFrames}, nullptr);
}

void NamcoNa1Machine::Reset() {
    ResetState();
    channels_registered_ = false;
    RunBootWarmup();
}

void NamcoNa1Machine::Shutdown() {}

std::vector<LogicalChannel>& NamcoNa1Machine::LogicalChannels() { return channels_; }

void NamcoNa1Machine::SyncC219(std::uint64_t samples) {
    if (samples <= c219_samples_done_) return;
    c219_->Render(samples - c219_samples_done_, c219_scratch_);
    c219_samples_done_ = samples;
}

// One scanline of the 256-line frame: the vertical blank (line 224) interrupts the MCU and, if enabled, the 68000.
void NamcoNa1Machine::Scanline(std::uint32_t line) {
    const std::uint16_t enabled = interrupts_enabled_ ? static_cast<std::uint16_t>(~vreg_[0x1a / 2]) : std::uint16_t{0};
    if (line == kVblankLine) {
        cpu_mcu_->SetIrqLine(MameDerivedM37702Adapter::M37710_LINE_IRQ1, true);
        // The board's MCU simulation: the "MCU ready" word of the shared RAM is cleared every frame.
        work_[0xf60] = 0;
        work_[0xf61] = 0;
        if ((enabled & 8) != 0) AssertMainIrq(4);
    }
    const std::uint16_t posirq = static_cast<std::uint16_t>(vreg_[0x8a / 2] & 0xff);
    if (line == posirq && (enabled & 4) != 0 && posirq != 0) AssertMainIrq(3);
}

void NamcoNa1Machine::RunSlice(std::uint64_t sliceEndTicks) {
    // Scanlines that start in this slice: the frame is 256 lines of 12.5 ticks.
    const std::uint64_t lines = sliceEndTicks * kScanlines / kFrameTicks;
    while (scanline_index_ < lines) {
        ++scanline_index_;
        Scanline(static_cast<std::uint32_t>(scanline_index_ % kScanlines));
    }
    const std::uint64_t mainTarget = main_clock_.TicksToCycles(EmuDuration(sliceEndTicks));
    if (main_running_) {
        while (main_cycles_done_ < mainTarget) {
            const std::uint64_t used = cpu_main_->Execute(mainTarget - main_cycles_done_);
            main_cycles_done_ += used;
            if (used == 0) break;
        }
    } else {
        main_cycles_done_ = mainTarget;
    }
    const std::uint64_t mcuTarget = mcu_clock_.TicksToCycles(EmuDuration(sliceEndTicks));
    while (mcu_cycles_done_ < mcuTarget) {
        const std::uint64_t used = cpu_mcu_->Execute(mcuTarget - mcu_cycles_done_);
        mcu_cycles_done_ += used;
        if (used == 0) break;
    }
    SyncC219(std::min<std::uint64_t>(mcu_cycles_done_ * kC219SampleRate / kMcuClockRate.hz, c219_block_end_samples_));
}

void NamcoNa1Machine::Render(EmuDuration duration, LogicalChannelSink* sink) {
    render_sink_ = sink;
    if (sink != nullptr && !channels_registered_) {
        for (const LogicalChannel& channel : channels_) {
            if (!sink->HasChannel(channel.Id)) sink->RegisterChannel(channel.Id);
        }
        channels_registered_ = true;
    }
    for (std::vector<float>& buffer : c219_scratch_) buffer.clear();

    const std::uint64_t blockEnd = cumulative_ticks_ + duration.ticks;
    c219_block_end_samples_ = blockEnd * kC219SampleRate / kNativeRuntimeTickRateHz;
    while (cumulative_ticks_ < blockEnd) {
        cumulative_ticks_ = std::min<std::uint64_t>(cumulative_ticks_ + kSliceTicks, blockEnd);
        RunSlice(cumulative_ticks_);
    }
    SyncC219(c219_block_end_samples_);

    if (sink != nullptr) {
        for (std::uint32_t v = 0; v < 16; ++v) {
            sink->WriteSamples(channels_[v].Id, c219_scratch_[v].data(), c219_scratch_[v].size());
        }
    }
    render_sink_ = nullptr;
    UpdateChannelRouting();
}

void NamcoNa1Machine::ApplyVoiceRouting(std::uint32_t v, bool mark) {
    // The chip's left output goes to the right speaker and the right output to the left speaker (the board's wiring).
    const float left = static_cast<float>(c219_->VoiceVolumeLeft(v));
    const float right = static_cast<float>(c219_->VoiceVolumeRight(v));
    LogicalChannel& channel = channels_[v];
    const float sum = left + right;
    const float gain = sum;  // the route gain of the board is 1.0
    const float pan = sum > 0.0f ? (left - right) / sum : 0.0f;
    RoutingShadow& shadow = routing_shadow_[v];
    const bool changed = gain != shadow.gain || pan != shadow.pan;
    shadow = {gain, pan};
    channel.RoutingGain = gain;
    if (!channel.PanOverridden) channel.Pan = pan;
    if (changed && mark && render_sink_ != nullptr) render_sink_->AddRoutingEvent(channel.Id, c219_scratch_[v].size(), gain, pan);
}

void NamcoNa1Machine::UpdateChannelRouting() {
    for (std::uint32_t v = 0; v < 16; ++v) ApplyVoiceRouting(v, false);
}

void NamcoNa1Machine::RunBootWarmup() {
    for (std::uint64_t rendered = 0; rendered < kBootWarmupFrames; rendered += kBlockFrames) {
        Render(EmuDuration{kBlockFrames}, nullptr);
    }
    // The game's own attract mode would go on writing song and effect requests into the request slots (the sound program
    // plays them over the requested song), so the 68000 stays stopped from here on. Only the loader runs it again.
    main_running_ = false;
}

void NamcoNa1Machine::WriteRequest(std::uint32_t slot, std::uint8_t number, std::uint8_t flag, std::uint8_t mirrorFlag) {
    work_[kRequestSlotAddress + 2 * slot] = number;
    work_[kRequestSlotAddress + 2 * slot + 1] = flag;
    work_[kRequestMirrorAddress + 2 * slot] = number;
    work_[kRequestMirrorAddress + 2 * slot + 1] = mirrorFlag;
}

// Runs the game's loader for a set: a few instructions in the unused work RAM store the four block numbers where the
// loader reads them and call it, and the 68000 is sent there. When the loader returns, the 68000 is stopped again (the game's
// own attract mode, which would start songs and stop them, is not run any more).
void NamcoNa1Machine::LoadSoundSet(std::uint32_t setNumber) {
    const std::size_t count = sizeof(kNumanSets) / sizeof(kNumanSets[0]);
    const SoundSet& set = kNumanSets[setNumber >= 1 && setNumber <= count ? setNumber - 1 : 0];
    std::uint8_t code[64];
    std::size_t n = 0;
    auto word = [&](std::uint16_t value) {
        code[n++] = static_cast<std::uint8_t>(value >> 8);
        code[n++] = static_cast<std::uint8_t>(value);
    };
    for (std::uint32_t i = 0; i < 4; ++i) {  // move.w #block,$1128+2i
        word(0x31FC);
        word(set.blocks[i]);
        word(static_cast<std::uint16_t>(kSetVariableAddress + 2 * i));
    }
    word(0x4EB9);  // jsr loader
    word(static_cast<std::uint16_t>(kNumanLoaderAddress >> 16));
    word(static_cast<std::uint16_t>(kNumanLoaderAddress));
    const std::uint32_t markerAddress = kTrampolineAddress + 0x100;
    word(0x33FC);  // move.w #1,marker
    word(1);
    word(static_cast<std::uint16_t>(markerAddress >> 16));
    word(static_cast<std::uint16_t>(markerAddress));
    word(0x60FE);  // bra.s *
    std::copy(code, code + n, work_.begin() + kTrampolineAddress);
    work_[markerAddress] = 0;
    work_[markerAddress + 1] = 0;

    MameDerivedM68000Adapter::SavedState state = cpu_main_->SaveState();
    state.regs.pc = kTrampolineAddress;
    state.regs.sr.interruptMask = 0;
    state.halted = false;
    cpu_main_->RestoreState(state);
    main_running_ = true;
    const std::uint64_t limit = CurrentFrame() + kLoaderTimeoutFrames;
    while (work_[markerAddress + 1] == 0 && CurrentFrame() < limit) Render(EmuDuration{kBlockFrames}, nullptr);
    main_running_ = false;
    main_parked_ = true;
    current_set_ = setNumber;
}

void NamcoNa1Machine::SendCommand(const MusicCommand& command) {
    if (command_sent_since_reset_) {
        // A slot stops its music when its flag byte is cleared (the flag 0x82 does not stop it, and a song that is not stopped goes
        // on under the next one).
        for (std::uint32_t slot = 0; slot < kRequestSlotCount; ++slot) {
            work_[kRequestSlotAddress + 2 * slot + 1] = kRequestStopFlag;
            work_[kRequestMirrorAddress + 2 * slot + 1] = kRequestStopFlag;
        }
        RunSilentUntilFrame(CurrentFrame() + 6);
    }
    command_sent_since_reset_ = true;
    if ((command.Auxiliary & kControlTrackBit) != 0) return;
    // F/A loads its sound data once, at start-up; Numan Athletics loads the data of the scene that is being played.
    if (type_ == GameType::Numanath) LoadSoundSet(command.Auxiliary & 0x0F);
    RunSilentUntilFrame(CurrentFrame() + kSettleFrames);
    WriteRequest(kRequestSlots[(command.Auxiliary >> 4) & 7], command.Value, kRequestPlayFlag, kRequestMirrorPlayFlag);
}

bool NamcoNa1Machine::AcceptsCommand(const MusicCommand& command) const {
    if ((command.Auxiliary & kControlTrackBit) != 0) return true;
    return command.Kind != MusicCommandKind::Wsg;
}

void NamcoNa1Machine::OnPanOverrideCleared(std::uint32_t) {}
