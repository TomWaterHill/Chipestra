// license:BSD-3-Clause
// copyright-holders:ElSemi, R. Belmont
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/sound/scsp.cpp
//   src/devices/sound/scsp.h
//   src/devices/sound/scspdsp.cpp
//   src/devices/sound/scspdsp.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// The sound RAM of the SCSP's board: the chip's waveforms, the DSP's delay line and the 68000's work area are all in it.
// Big-endian words; an address outside the RAM reads 0 and a write there is dropped.
class ScspMemory {
public:
    explicit ScspMemory(std::vector<std::uint8_t>* ram = nullptr) : ram_(ram) {}
    std::uint8_t ReadByte(std::uint32_t address) const { return ram_ != nullptr && address < ram_->size() ? (*ram_)[address] : std::uint8_t{0}; }
    std::uint16_t ReadWord(std::uint32_t address) const {
        address &= ~1u;
        return static_cast<std::uint16_t>((ReadByte(address) << 8) | ReadByte(address + 1));
    }
    void WriteWord(std::uint32_t address, std::uint16_t value) {
        address &= ~1u;
        if (ram_ != nullptr && address + 1 < ram_->size()) {
            (*ram_)[address] = static_cast<std::uint8_t>(value >> 8);
            (*ram_)[address + 1] = static_cast<std::uint8_t>(value);
        }
    }

private:
    std::vector<std::uint8_t>* ram_;
};

// The DSP of the SCSP (128 steps of a 64-bit program, run once for every output sample).
struct ScspDsp {
    ScspMemory Space;
    std::uint32_t RBP = 0;   // ring buffer pointer
    std::uint32_t RBL = 0;   // delay RAM (ring buffer) size in words

    std::int16_t COEF[64];
    std::uint16_t MADRS[32];
    std::uint16_t MPRO[128 * 4];
    std::int32_t TEMP[128];
    std::int32_t MEMS[32];
    std::uint32_t DEC = 0;

    std::int32_t MIXS[16];
    std::int16_t EXTS[2];

    std::int16_t EFREG[16];

    bool Stopped = true;
    int LastStep = 0;

    void Init();
    void SetSample(std::int32_t sample, std::int32_t SEL, std::int32_t MXL);
    void Step();
    void Start();
};

// The Yamaha YMF292-F (SCSP): 32 slots of PCM and FM, an envelope generator and two LFOs per slot, a DSP for the effects, three
// timers, a MIDI input and an interrupt controller for the board's 68000. One output sample is 512 input clocks (44100 Hz at
// 22.5792MHz). Nothing here reads a clock: every call of MakeSample() makes one output sample and counts the timers by one.
//
// The slots' direct output is kept apart from the effects' (the DSP's output registers) so that a Machine can show each slot as a
// channel: SlotLeft/SlotRight and EffectLeft/EffectRight are the contributions to the left and the right output of the last
// sample, before the master volume.
class ScspCore {
public:
    static constexpr std::uint32_t kSlotCount = 32;
    static constexpr std::uint32_t kClockDivider = 512;

    // Called when an interrupt level to the board's CPU changes: (level, 1 = asserted, 0 = cleared). Level 0 with state 0
    // clears every level.
    using IrqFn = std::function<void(int level, int state)>;

    static constexpr std::uint64_t kNoTimer = ~0ull;

    // `cyclesPerSample`: how many cycles of the board's CPU one output sample is (the CPU's time is the time of the board).
    ScspCore(std::uint32_t clockHz, ScspMemory memory, IrqFn irq, std::uint32_t cyclesPerSample = 256);

    // The board's time (CPU cycles) of the access that follows: a timer started by a register write expires that many
    // cycles later, the way a timer of the original does (not at the next sample).
    void SetNow(std::uint64_t cycles) { now_ = cycles; }
    // The cycle at which the first running timer expires (kNoTimer when none runs).
    std::uint64_t NextTimerDue() const;
    // The expiry time of timer `index` (0 to 2), and a delay of it: used when the write that started it is placed later in its instruction.
    std::uint64_t TimerDue(int index) const { return m_TimerDue[index]; }
    void DelayTimer(int index, std::uint64_t cycles) { if (m_TimerDue[index] != kNoTimer) m_TimerDue[index] += cycles; }
    // Expires the timers due by `cycles` (in order); each raises its interrupt flag.
    void RunTimers(std::uint64_t cycles);

    // The chip's 16-bit registers (offset in words, 0 to 0x7FF; 0x1000 bytes).
    std::uint16_t Read(std::uint32_t offset);
    void Write(std::uint32_t offset, std::uint16_t data, std::uint16_t mask = 0xFFFF);

    // A byte arrives at the MIDI input.
    void MidiReceive(std::uint8_t value);

    // Makes one output sample (all slots, the DSP, the timers). The result is read with the accessors below.
    void MakeSample();

    // The master volume (0 to 1) of the last register write.
    float MasterGain() const { return outputGain_; }
    // The last sample's contributions, scaled so that 1.0 is the DAC's full scale (the master volume not applied).
    float SlotLeft(std::uint32_t slot) const { return slotLeft_[slot] * (1.0f / 131072.0f); }
    float SlotRight(std::uint32_t slot) const { return slotRight_[slot] * (1.0f / 131072.0f); }
    float EffectLeft() const { return effectLeft_ * (1.0f / 131072.0f); }
    float EffectRight() const { return effectRight_ * (1.0f / 131072.0f); }
    bool SlotActive(std::uint32_t slot) const { return m_Slots[slot].active != 0; }

    // The output rate of the chip.
    std::uint32_t SampleRate() const { return clockHz_ / kClockDivider; }

private:
    enum SCSP_STATE { SCSP_ATTACK, SCSP_DECAY1, SCSP_DECAY2, SCSP_RELEASE };

    struct SCSP_EG_t {
        int volume;
        SCSP_STATE state;
        int step;
        int AR;
        int D1R;
        int D2R;
        int RR;
        int DL;
        std::uint8_t EGHOLD;
        std::uint8_t LPLINK;
    };

    struct SCSP_LFO_t {
        std::uint16_t phase;
        std::uint32_t phase_step;
        int* table;
        int* scale;
    };

    struct SCSP_SLOT {
        union {
            std::uint16_t data[0x10];
            std::uint8_t datab[0x20];
        } udata;

        std::uint8_t Backwards;
        std::uint8_t active;
        std::uint32_t cur_addr;
        std::uint32_t nxt_addr;
        std::uint32_t step;
        SCSP_EG_t EG;
        SCSP_LFO_t PLFO;
        SCSP_LFO_t ALFO;
        int slot;
        std::int16_t Prev;
    };

    std::uint32_t clockHz_;
    ScspMemory memory_;
    IrqFn irq_;
    float outputGain_ = 0.0f;
    std::uint32_t rand_ = 0x12345678u;

    std::array<std::int32_t, kSlotCount> slotLeft_{};
    std::array<std::int32_t, kSlotCount> slotRight_{};
    std::int32_t effectLeft_ = 0;
    std::int32_t effectRight_ = 0;

    union {
        std::uint16_t data[0x30 / 2];
        std::uint8_t datab[0x30];
    } m_udata;

    SCSP_SLOT m_Slots[32];
    std::int16_t m_RINGBUF[128];
    std::uint8_t m_BUFPTR;

    std::uint32_t m_IrqTimA;
    std::uint32_t m_IrqTimBC;
    std::uint32_t m_IrqMidi;

    std::uint8_t m_latched_MSLC;
    std::uint16_t m_latched_MSLC_data;
    std::uint8_t m_MidiStack[32];
    std::uint8_t m_MidiW, m_MidiR;

    std::int32_t m_EG_TABLE[0x400];

    int m_LPANTABLE[0x10000];
    int m_RPANTABLE[0x10000];

    int m_TimPris[3];
    int m_TimCnt[3];
    // The time (in cycles of the board's CPU) at which each timer expires; kNoTimer when it is not running.
    std::uint64_t m_TimerDue[3];
    std::uint64_t now_ = 0;
    std::uint32_t cyclesPerSample_ = 256;

    struct {
        std::uint32_t dmea;
        std::uint16_t drga;
        std::uint16_t dtlg;
        std::uint8_t dgate;
        std::uint8_t ddir;
    } m_dma;

    std::uint16_t m_mcieb;
    std::uint16_t m_mcipd;

    int m_ARTABLE[64], m_DRTABLE[64];

    ScspDsp m_DSP;

    std::int16_t* m_RBUFDST;

    int m_PLFO_TRI[256], m_PLFO_SQR[256], m_PLFO_SAW[256], m_PLFO_NOI[256];
    int m_ALFO_TRI[256], m_ALFO_SQR[256], m_ALFO_SAW[256], m_ALFO_NOI[256];
    int m_PSCALES[8][256];
    int m_ASCALES[8][256];

    std::uint32_t Rand() { rand_ = rand_ * 1664525u + 1013904223u; return rand_ >> 8; }
    std::uint8_t ReadByte(std::uint32_t address) const { return memory_.ReadByte(address); }
    std::uint16_t ReadWord(std::uint32_t address) const { return memory_.ReadWord(address); }
    void WriteRamWord(std::uint32_t address, std::uint16_t value) { memory_.WriteWord(address, value); }
    void RaiseIrq(int level, int state) { if (irq_) irq_(level, state); }

    void exec_dma();
    std::uint8_t DecodeSCI(std::uint8_t irq);
    void CheckPendingIRQ();
    void MainCheckPendingIRQ(std::uint16_t irq_type);
    void ResetInterrupts();
    void TimerA();
    void TimerB();
    void TimerC();
    int Get_AR(int base, int R);
    int Get_DR(int base, int R);
    void Compute_EG(SCSP_SLOT* slot);
    int EG_Update(SCSP_SLOT* slot);
    std::uint32_t Step(SCSP_SLOT* slot);
    void Compute_LFO(SCSP_SLOT* slot);
    void StartSlot(SCSP_SLOT* slot);
    void StopSlot(SCSP_SLOT* slot, int keyoff);
    void init();
    void UpdateSlotReg(int s, int r);
    void UpdateReg(int reg);
    void UpdateSlotRegR(int slot, int reg);
    void UpdateRegR(int reg);
    void w16(std::uint32_t addr, std::uint16_t val);
    std::uint16_t r16(std::uint32_t addr);
    inline std::int32_t UpdateSlot(SCSP_SLOT* slot);

    void LFO_Init();
    std::int32_t PLFO_Step(SCSP_LFO_t* LFO);
    std::int32_t ALFO_Step(SCSP_LFO_t* LFO);
    void LFO_ComputeStep(SCSP_LFO_t* LFO, std::uint32_t LFOF, std::uint32_t LFOWS, std::uint32_t LFOS, int ALFO);
};
