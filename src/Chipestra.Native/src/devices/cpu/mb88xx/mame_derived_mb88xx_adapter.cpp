// license:BSD-3-Clause
// copyright-holders:Ernesto Corvi
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/cpu/mb88xx/mb88xx.cpp
//   src/devices/cpu/mb88xx/mb88xx.h
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "devices/cpu/mb88xx/mame_derived_mb88xx_adapter.h"

#include <utility>

namespace {
// Values MAME marks as guesses.
constexpr int kTimerPrescale = 32;
constexpr int kSerialDisableThreshold = 1000;  // at this value the serial clock is given up until the program reads the flag

constexpr std::uint8_t kIntCauseSerial = 0x01;
constexpr std::uint8_t kIntCauseTimer = 0x02;
constexpr std::uint8_t kIntCauseExternal = 0x04;

inline void UpdateStC(std::uint8_t& st, unsigned v) { st = (v & 0x10) ? 0 : 1; }
inline void UpdateStZ(std::uint8_t& st, unsigned v) { st = (v == 0) ? 0 : 1; }
inline std::uint8_t CfFrom(unsigned v) { return ((v & 0x10) == 0) ? 0 : 1; }
inline std::uint8_t ZfFrom(unsigned v) { return (v != 0) ? 0 : 1; }
}  // namespace

MameDerivedMb88xxAdapter::MameDerivedMb88xxAdapter(Config config)
    : programMask_(static_cast<std::uint16_t>((1u << config.programBits) - 1)),
      dataMask_(static_cast<std::uint16_t>((1u << config.dataBits) - 1)) {
    Reset();
}

void MameDerivedMb88xxAdapter::SetProgram(std::vector<std::uint8_t> program) {
    program_.fill(0);
    for (std::size_t i = 0; i < program.size() && i < program_.size(); ++i) program_[i] = program[i];
}

void MameDerivedMb88xxAdapter::Reset() {
    // mb88_cpu_device::device_reset()
    pc_ = 0;
    pa_ = 0;
    sp_.fill(0);
    si_ = 0;
    a_ = 0;
    x_ = 0;
    y_ = 0;
    st_ = 1;  // start off with st=1
    zf_ = 0;
    cf_ = 0;
    vf_ = 0;
    sf_ = 0;
    pio_ = 0;
    th_ = 0;
    tl_ = 0;
    tp_ = 0;
    sb_ = 0;
    sbCount_ = 0;
    serialRunning_ = false;
    pendingIrq_ = 0;
    inIrq_ = false;
    icount_ = 0;
}

void MameDerivedMb88xxAdapter::SetResetLine(bool asserted) {
    if (asserted) {
        inReset_ = true;
    } else if (inReset_) {
        inReset_ = false;
        Reset();
    }
}

MameDerivedMb88xxAdapter::Snapshot MameDerivedMb88xxAdapter::GetSnapshot() const {
    Snapshot s;
    s.pc = Pc();
    s.a = a_;
    s.x = x_;
    s.y = y_;
    s.st = st_;
    s.zf = zf_;
    s.cf = cf_;
    s.vf = vf_;
    s.sf = sf_;
    s.pio = pio_;
    s.th = th_;
    s.tl = tl_;
    s.sb = sb_;
    s.si = si_;
    return s;
}

void MameDerivedMb88xxAdapter::SerialTick() {
    // serial_timer(): runs once per machine cycle while the serial interface is enabled.
    sbCount_++;

    // if we get too many interrupts with no servicing, disable the timer until somebody does something
    if (sbCount_ >= kSerialDisableThreshold) serialRunning_ = false;

    // only read if not full; this is needed by the Namco 52xx to ensure that the program can write to S and recover the
    // value even if serial is enabled
    if (!sf_) {
        const std::uint8_t bit = (readSi_ && readSi_()) ? 8 : 0;
        sb_ = static_cast<std::uint8_t>((sb_ >> 1) | bit);

        if (sbCount_ >= 4) {
            sf_ = 1;
            pendingIrq_ |= kIntCauseSerial;
        }
    }
}

void MameDerivedMb88xxAdapter::WritePla(std::uint8_t index) {
    // The PLA is the 8-bit pass-through (the board supplies no PLA data): bit 4 of the index selects the nibble.
    const std::uint8_t shift = (index & 0x10) ? 4 : 0;
    const std::uint8_t mask = static_cast<std::uint8_t>(0xf << shift);
    oOutput_ = static_cast<std::uint8_t>((oOutput_ & ~mask) | ((index << shift) & mask));
    if (writeO_) writeO_(oOutput_, mask);
}

void MameDerivedMb88xxAdapter::SetIrqLine(bool state) {
    const std::uint8_t s = state ? 1 : 0;
    // On rising edge trigger interrupt. Note this is a logical level, the actual pin is high-to-low voltage triggered.
    if (!if_ && s && (pio_ & kIntCauseExternal)) pendingIrq_ |= kIntCauseExternal;
    if_ = s;
}

void MameDerivedMb88xxAdapter::SetTcLine(bool state) {
    const std::uint8_t s = state ? 1 : 0;
    // on a falling clock, increment the timer, but only if enabled
    if (ctr_ && !s && (pio_ & 0x40)) IncrementTimer();
    ctr_ = s;
}

void MameDerivedMb88xxAdapter::PioEnable(std::uint8_t newPio) {
    // if the serial state has changed, configure the timer
    if ((pio_ ^ newPio) & 0x30) {
        // (0x00 stops the serial clock, 0x20 starts it; MAME stops with an error on the other values.)
        serialRunning_ = ((newPio & 0x30) == 0x20);
    }
    pio_ = newPio;
}

void MameDerivedMb88xxAdapter::IncrementTimer() {
    tl_ = (tl_ + 1) & 0x0f;
    if (tl_ == 0) {
        th_ = (th_ + 1) & 0x0f;
        if (th_ == 0) {
            vf_ = 1;
            pendingIrq_ |= kIntCauseTimer;
        }
    }
}

void MameDerivedMb88xxAdapter::BurnCycles(int cycles) {
    icount_ -= cycles;

    // internal clock enable
    if (pio_ & 0x80) {
        tp_ = static_cast<std::uint8_t>(tp_ + cycles);
        while (tp_ >= kTimerPrescale) {
            tp_ = static_cast<std::uint8_t>(tp_ - kTimerPrescale);
            IncrementTimer();
        }
    }

    if (serialRunning_) {
        for (int i = 0; i < cycles; ++i) {
            if (!serialRunning_) break;
            SerialTick();
        }
    }

    // process pending interrupts
    if (!inIrq_ && (pendingIrq_ & pio_)) {
        inIrq_ = true;
        const std::uint16_t intpc = Pc();

        sp_[si_] = intpc;
        sp_[si_] |= static_cast<std::uint16_t>((cf_ & 1) << 15);
        sp_[si_] |= static_cast<std::uint16_t>((zf_ & 1) << 14);
        sp_[si_] |= static_cast<std::uint16_t>((st_ & 1) << 13);
        si_ = (si_ + 1) & 3;

        // the datasheet doesn't mention interrupt vectors but the Arabian MCU program expects the following
        if (pendingIrq_ & pio_ & kIntCauseExternal) {
            pc_ = 0x02;
        } else if (pendingIrq_ & pio_ & kIntCauseTimer) {
            pc_ = 0x04;
        } else if (pendingIrq_ & pio_ & kIntCauseSerial) {
            pc_ = 0x06;
        }

        pa_ = 0x00;
        st_ = 1;
        pendingIrq_ = 0;

        BurnCycles(3);  // ?
    }
}

int MameDerivedMb88xxAdapter::Execute(int cycles) {
    if (inReset_) return cycles;  // held in reset: time passes, nothing runs
    icount_ = cycles;
    while (icount_ > 0) {
        std::uint8_t opcode, arg, oc;

        // fetch the opcode
        const std::uint16_t fetchPc = Pc();
        opcode = ReadOp(fetchPc);
        if (fetchObserver_) fetchObserver_(fetchPc, opcode);

        // increment the PC
        IncPc();

        // start with instruction doing 1 cycle
        oc = 1;

        switch (opcode) {
            case 0x00:  // nop
                st_ = 1;
                break;

            case 0x01:  // outO
                WritePla(static_cast<std::uint8_t>((cf_ & 1) << 4 | a_));
                st_ = 1;
                break;

            case 0x02:  // outP
                if (writeP_) writeP_(a_);
                st_ = 1;
                break;

            case 0x03:  // outR
                arg = y_;
                if (writeR_[arg & 3]) writeR_[arg & 3](a_);
                st_ = 1;
                break;

            case 0x04:  // tay
                y_ = a_;
                st_ = 1;
                break;

            case 0x05:  // tath
                th_ = a_;
                st_ = 1;
                break;

            case 0x06:  // tatl
                tl_ = a_;
                st_ = 1;
                break;

            case 0x07:  // tas
                sb_ = a_;
                st_ = 1;
                break;

            case 0x08:  // icy
                y_++;
                UpdateStC(st_, y_);
                y_ &= 0x0f;
                zf_ = ZfFrom(y_);
                break;

            case 0x09:  // icm
                arg = RdMem(GetEa());
                arg++;
                UpdateStC(st_, arg);
                arg &= 0x0f;
                zf_ = ZfFrom(arg);
                WrMem(GetEa(), arg);
                break;

            case 0x0a:  // stic
                WrMem(GetEa(), a_);
                y_++;
                UpdateStC(st_, y_);
                y_ &= 0x0f;
                zf_ = ZfFrom(y_);
                break;

            case 0x0b:  // x
                arg = RdMem(GetEa());
                WrMem(GetEa(), a_);
                a_ = arg;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x0c:  // rol
                a_ <<= 1;
                a_ |= cf_ & 1;
                UpdateStC(st_, a_);
                cf_ = st_ ^ 1;
                a_ &= 0x0f;
                zf_ = ZfFrom(a_);
                break;

            case 0x0d:  // l
                a_ = RdMem(GetEa());
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x0e:  // adc
                arg = RdMem(GetEa());
                arg += a_;
                arg += cf_ & 1;
                UpdateStC(st_, arg);
                cf_ = st_ ^ 1;
                a_ = arg & 0x0f;
                zf_ = ZfFrom(a_);
                break;

            case 0x0f:  // and
                a_ &= RdMem(GetEa());
                zf_ = ZfFrom(a_);
                st_ = zf_ ^ 1;
                break;

            case 0x10:  // daa
                if ((cf_ & 1) || a_ > 9) a_ += 6;
                UpdateStC(st_, a_);
                cf_ = st_ ^ 1;
                a_ &= 0x0f;
                break;

            case 0x11:  // das
                if ((cf_ & 1) || a_ > 9) a_ += 10;
                UpdateStC(st_, a_);
                cf_ = st_ ^ 1;
                a_ &= 0x0f;
                break;

            case 0x12:  // inK
                a_ = (readK_ ? readK_() : 0) & 0x0f;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x13:  // inR
                arg = y_;
                a_ = (readR_[arg & 3] ? readR_[arg & 3]() : 0) & 0x0f;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x14:  // tya
                a_ = y_;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x15:  // ttha
                a_ = th_;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x16:  // ttla
                a_ = tl_;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x17:  // tsa
                a_ = sb_;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x18:  // dcy
                y_--;
                UpdateStC(st_, y_);
                y_ &= 0x0f;
                break;

            case 0x19:  // dcm
                arg = RdMem(GetEa());
                arg--;
                UpdateStC(st_, arg);
                arg &= 0x0f;
                zf_ = ZfFrom(arg);
                WrMem(GetEa(), arg);
                break;

            case 0x1a:  // stdc
                WrMem(GetEa(), a_);
                y_--;
                UpdateStC(st_, y_);
                y_ &= 0x0f;
                zf_ = ZfFrom(y_);
                break;

            case 0x1b:  // xx
                arg = x_;
                x_ = a_;
                a_ = arg;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x1c:  // ror
                a_ |= static_cast<std::uint8_t>((cf_ & 1) << 4);
                UpdateStC(st_, static_cast<unsigned>(a_) << 4);
                cf_ = st_ ^ 1;
                a_ >>= 1;
                a_ &= 0x0f;
                zf_ = ZfFrom(a_);
                break;

            case 0x1d:  // st
                WrMem(GetEa(), a_);
                st_ = 1;
                break;

            case 0x1e:  // sbc
                arg = RdMem(GetEa());
                arg -= a_;
                arg -= cf_ & 1;
                UpdateStC(st_, arg);
                cf_ = st_ ^ 1;
                a_ = arg & 0x0f;
                zf_ = ZfFrom(a_);
                break;

            case 0x1f:  // or
                a_ |= RdMem(GetEa());
                zf_ = ZfFrom(a_);
                st_ = zf_ ^ 1;
                break;

            case 0x20:  // setR
                arg = (readR_[y_ >> 2] ? readR_[y_ >> 2]() : 0) & 0x0f;
                if (writeR_[y_ >> 2]) writeR_[y_ >> 2](static_cast<std::uint8_t>(arg | (1 << (y_ & 3))));
                st_ = 1;
                break;

            case 0x21:  // setc
                cf_ = 1;
                st_ = 1;
                break;

            case 0x22:  // rstR
                arg = (readR_[y_ >> 2] ? readR_[y_ >> 2]() : 0) & 0x0f;
                if (writeR_[y_ >> 2]) writeR_[y_ >> 2](static_cast<std::uint8_t>(arg & ~(1 << (y_ & 3))));
                st_ = 1;
                break;

            case 0x23:  // rstc
                cf_ = 0;
                st_ = 1;
                break;

            case 0x24:  // tstr
                arg = (readR_[y_ >> 2] ? readR_[y_ >> 2]() : 0) & 0x0f;
                st_ = (arg & (1 << (y_ & 3))) ? 0 : 1;
                break;

            case 0x25:  // tsti
                st_ = if_ ^ 1;
                break;

            case 0x26:  // tstv
                st_ = vf_ ^ 1;
                vf_ = 0;
                break;

            case 0x27:  // tsts
                st_ = sf_ ^ 1;
                if (sf_) {
                    // re-enable the timer if we disabled it previously
                    if (sbCount_ >= kSerialDisableThreshold) serialRunning_ = ((pio_ & 0x30) == 0x20);
                    sbCount_ = 0;
                }
                sf_ = 0;
                break;

            case 0x28:  // tstc
                st_ = cf_ ^ 1;
                break;

            case 0x29:  // tstz
                st_ = zf_ ^ 1;
                break;

            case 0x2a:  // sts
                WrMem(GetEa(), sb_);
                zf_ = ZfFrom(sb_);
                st_ = 1;
                break;

            case 0x2b:  // ls
                sb_ = RdMem(GetEa());
                zf_ = ZfFrom(sb_);
                st_ = 1;
                break;

            case 0x2c:  // rts
                si_ = (si_ - 1) & 3;
                pc_ = sp_[si_] & 0x3f;
                pa_ = (sp_[si_] >> 6) & 0x1f;
                st_ = 1;
                break;

            case 0x2d:  // neg
                a_ = static_cast<std::uint8_t>((~a_) + 1);
                a_ &= 0x0f;
                UpdateStZ(st_, a_);
                break;

            case 0x2e:  // c
                arg = RdMem(GetEa());
                arg -= a_;
                cf_ = CfFrom(arg);
                arg &= 0x0f;
                UpdateStZ(st_, arg);
                zf_ = st_ ^ 1;
                break;

            case 0x2f:  // eor
                a_ ^= RdMem(GetEa());
                UpdateStZ(st_, a_);
                zf_ = st_ ^ 1;
                break;

            case 0x30: case 0x31: case 0x32: case 0x33:  // sbit
                arg = RdMem(GetEa());
                WrMem(GetEa(), static_cast<std::uint8_t>(arg | (1 << (opcode & 3))));
                st_ = 1;
                break;

            case 0x34: case 0x35: case 0x36: case 0x37:  // rbit
                arg = RdMem(GetEa());
                WrMem(GetEa(), static_cast<std::uint8_t>(arg & ~(1 << (opcode & 3))));
                st_ = 1;
                break;

            case 0x38: case 0x39: case 0x3a: case 0x3b:  // tbit
                arg = RdMem(GetEa());
                st_ = (arg & (1 << (opcode & 3))) ? 0 : 1;
                break;

            case 0x3c:  // rti
                // restore address and saved state flags on the top bits of the stack
                inIrq_ = false;
                si_ = (si_ - 1) & 3;
                pc_ = sp_[si_] & 0x3f;
                pa_ = (sp_[si_] >> 6) & 0x1f;
                st_ = (sp_[si_] >> 13) & 1;
                zf_ = (sp_[si_] >> 14) & 1;
                cf_ = (sp_[si_] >> 15) & 1;
                break;

            case 0x3d:  // jpa imm
                pa_ = ReadOp(Pc()) & 0x1f;
                pc_ = a_ * 4;
                oc++;
                st_ = 1;
                break;

            case 0x3e:  // en imm
                PioEnable(pio_ | ReadOp(Pc()));
                IncPc();
                oc++;
                st_ = 1;
                break;

            case 0x3f:  // dis imm
                PioEnable(pio_ & ~ReadOp(Pc()));
                IncPc();
                oc++;
                st_ = 1;
                break;

            case 0x40: case 0x41: case 0x42: case 0x43:  // setD
                arg = (readR_[0] ? readR_[0]() : 0) & 0x0f;
                arg |= (1 << (opcode & 3));
                if (writeR_[0]) writeR_[0](arg);
                st_ = 1;
                break;

            case 0x44: case 0x45: case 0x46: case 0x47:  // rstD
                arg = (readR_[0] ? readR_[0]() : 0) & 0x0f;
                arg &= ~(1 << (opcode & 3));
                if (writeR_[0]) writeR_[0](arg);
                st_ = 1;
                break;

            case 0x48: case 0x49: case 0x4a: case 0x4b:  // tstD
                arg = (readR_[2] ? readR_[2]() : 0) & 0x0f;
                st_ = (arg & (1 << (opcode & 3))) ? 0 : 1;
                break;

            case 0x4c: case 0x4d: case 0x4e: case 0x4f:  // tba
                st_ = (a_ & (1 << (opcode & 3))) ? 0 : 1;
                break;

            case 0x50: case 0x51: case 0x52: case 0x53:  // xd
                arg = RdMem(opcode & 3);
                WrMem(opcode & 3, a_);
                a_ = arg;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0x54: case 0x55: case 0x56: case 0x57:  // xyd
                arg = RdMem((opcode & 3) + 4);
                WrMem((opcode & 3) + 4, y_);
                y_ = arg;
                zf_ = ZfFrom(y_);
                st_ = 1;
                break;

            case 0x58: case 0x59: case 0x5a: case 0x5b:
            case 0x5c: case 0x5d: case 0x5e: case 0x5f:  // lxi
                x_ = opcode & 7;
                zf_ = ZfFrom(x_);
                st_ = 1;
                break;

            case 0x60: case 0x61: case 0x62: case 0x63:
            case 0x64: case 0x65: case 0x66: case 0x67:  // call imm
                arg = ReadOp(Pc());
                IncPc();
                oc++;
                if (st_ & 1) {
                    sp_[si_] = Pc();
                    si_ = (si_ + 1) & 3;
                    pc_ = arg & 0x3f;
                    pa_ = static_cast<std::uint8_t>(((opcode & 7) << 2) | (arg >> 6));
                }
                st_ = 1;
                break;

            case 0x68: case 0x69: case 0x6a: case 0x6b:
            case 0x6c: case 0x6d: case 0x6e: case 0x6f:  // jpl imm
                arg = ReadOp(Pc());
                IncPc();
                oc++;
                if (st_ & 1) {
                    pc_ = arg & 0x3f;
                    pa_ = static_cast<std::uint8_t>(((opcode & 7) << 2) | (arg >> 6));
                }
                st_ = 1;
                break;

            case 0x70: case 0x71: case 0x72: case 0x73:
            case 0x74: case 0x75: case 0x76: case 0x77:
            case 0x78: case 0x79: case 0x7a: case 0x7b:
            case 0x7c: case 0x7d: case 0x7e: case 0x7f:  // ai
                arg = opcode & 0x0f;
                arg += a_;
                UpdateStC(st_, arg);
                cf_ = st_ ^ 1;
                a_ = arg & 0x0f;
                zf_ = ZfFrom(a_);
                break;

            case 0x80: case 0x81: case 0x82: case 0x83:
            case 0x84: case 0x85: case 0x86: case 0x87:
            case 0x88: case 0x89: case 0x8a: case 0x8b:
            case 0x8c: case 0x8d: case 0x8e: case 0x8f:  // lyi
                y_ = opcode & 0x0f;
                zf_ = ZfFrom(y_);
                st_ = 1;
                break;

            case 0x90: case 0x91: case 0x92: case 0x93:
            case 0x94: case 0x95: case 0x96: case 0x97:
            case 0x98: case 0x99: case 0x9a: case 0x9b:
            case 0x9c: case 0x9d: case 0x9e: case 0x9f:  // li
                a_ = opcode & 0x0f;
                zf_ = ZfFrom(a_);
                st_ = 1;
                break;

            case 0xa0: case 0xa1: case 0xa2: case 0xa3:
            case 0xa4: case 0xa5: case 0xa6: case 0xa7:
            case 0xa8: case 0xa9: case 0xaa: case 0xab:
            case 0xac: case 0xad: case 0xae: case 0xaf:  // cyi
                arg = static_cast<std::uint8_t>((opcode & 0x0f) - y_);
                cf_ = CfFrom(arg);
                arg &= 0x0f;
                UpdateStZ(st_, arg);
                zf_ = st_ ^ 1;
                break;

            case 0xb0: case 0xb1: case 0xb2: case 0xb3:
            case 0xb4: case 0xb5: case 0xb6: case 0xb7:
            case 0xb8: case 0xb9: case 0xba: case 0xbb:
            case 0xbc: case 0xbd: case 0xbe: case 0xbf:  // ci
                arg = static_cast<std::uint8_t>((opcode & 0x0f) - a_);
                cf_ = CfFrom(arg);
                arg &= 0x0f;
                UpdateStZ(st_, arg);
                zf_ = st_ ^ 1;
                break;

            default:  // jmp
                if (st_ & 1) pc_ = opcode & 0x3f;
                st_ = 1;
                break;
        }

        // update cycle count, also update interrupts, serial and timer flags
        BurnCycles(oc);
    }
    return cycles - icount_;
}

MameDerivedMb88xxAdapter::SavedState MameDerivedMb88xxAdapter::SaveState() const {
    SavedState s;
    s.ram = ram_;
    s.pc = pc_; s.pa = pa_; s.sp = sp_;
    s.si = si_; s.a = a_; s.x = x_; s.y = y_; s.st = st_; s.zf = zf_; s.cf = cf_; s.vf = vf_; s.sf = sf_; s.if_ = if_;
    s.pio = pio_; s.th = th_; s.tl = tl_; s.tp = tp_; s.ctr = ctr_; s.sb = sb_;
    s.sbCount = sbCount_; s.serialRunning = serialRunning_;
    s.oOutput = oOutput_; s.pendingIrq = pendingIrq_;
    s.inIrq = inIrq_; s.inReset = inReset_; s.icount = icount_;
    return s;
}

void MameDerivedMb88xxAdapter::RestoreState(const SavedState& s) {
    ram_ = s.ram;
    pc_ = s.pc; pa_ = s.pa; sp_ = s.sp;
    si_ = s.si; a_ = s.a; x_ = s.x; y_ = s.y; st_ = s.st; zf_ = s.zf; cf_ = s.cf; vf_ = s.vf; sf_ = s.sf; if_ = s.if_;
    pio_ = s.pio; th_ = s.th; tl_ = s.tl; tp_ = s.tp; ctr_ = s.ctr; sb_ = s.sb;
    sbCount_ = s.sbCount; serialRunning_ = s.serialRunning;
    oOutput_ = s.oOutput; pendingIrq_ = s.pendingIrq;
    inIrq_ = s.inIrq; inReset_ = s.inReset; icount_ = s.icount;
}
