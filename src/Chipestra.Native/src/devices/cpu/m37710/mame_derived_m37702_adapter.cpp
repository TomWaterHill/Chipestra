// license:BSD-3-Clause
// copyright-holders:R. Belmont, Karl Stenerud
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/cpu/m37710/m37710.cpp
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill

#include "mame_derived_m37702_adapter.h"

#include "m37710_cm.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace {
constexpr std::uint64_t kNever = std::numeric_limits<std::uint64_t>::max();

bool Bit(unsigned value, int bit) { return ((value >> bit) & 1) != 0; }

// timer A0-A4 and B0-B2 prescaler in input-clock periods (m37710_recalc_timer)
constexpr int kTimerScale[4] = {2, 16, 64, 512};

// A program that restarts a running timer at the moment the timer would expire (a one-frame period restarted every frame
// from a frame interrupt) races with the expiry by a few cycles. The original always lets the restart win: when the timer
// is restarted within this many cycles after its expiry, the interrupt request of that expiry is dropped (0.6 us at 8 MHz).
constexpr std::uint64_t kTimerRestartRaceCycles = 8;

// interrupt control register address (0x70-0x7f) -> interrupt line
constexpr int kIntControlLine[16] = {
    MameDerivedM37702Adapter::M37710_LINE_ADC,       MameDerivedM37702Adapter::M37710_LINE_UART0XMIT,
    MameDerivedM37702Adapter::M37710_LINE_UART0RECV, MameDerivedM37702Adapter::M37710_LINE_UART1XMIT,
    MameDerivedM37702Adapter::M37710_LINE_UART1RECV, MameDerivedM37702Adapter::M37710_LINE_TIMERA0,
    MameDerivedM37702Adapter::M37710_LINE_TIMERA1,   MameDerivedM37702Adapter::M37710_LINE_TIMERA2,
    MameDerivedM37702Adapter::M37710_LINE_TIMERA3,   MameDerivedM37702Adapter::M37710_LINE_TIMERA4,
    MameDerivedM37702Adapter::M37710_LINE_TIMERB0,   MameDerivedM37702Adapter::M37710_LINE_TIMERB1,
    MameDerivedM37702Adapter::M37710_LINE_TIMERB2,   MameDerivedM37702Adapter::M37710_LINE_IRQ0,
    MameDerivedM37702Adapter::M37710_LINE_IRQ1,      MameDerivedM37702Adapter::M37710_LINE_IRQ2,
};

constexpr std::uint32_t kRamBase = 0x80;
constexpr std::uint32_t kRamEnd = 0x280;  // exclusive
constexpr std::uint32_t kRomBase = 0xc000;
constexpr std::uint32_t kRomEnd = 0x10000;
}  // namespace

const int MameDerivedM37702Adapter::m37710_irq_vectors[M37710_INTERRUPT_MAX] = {
    // maskable
    0xffce,  // DMA3
    0xffd0,  // DMA2
    0xffd2,  // DMA1
    0xffd4,  // DMA0
    0xffd6,  // A-D converter
    0xffd8,  // UART1 transmit
    0xffda,  // UART1 receive
    0xffdc,  // UART0 transmit
    0xffde,  // UART0 receive
    0xffe0,  // Timer B2
    0xffe2,  // Timer B1
    0xffe4,  // Timer B0
    0xffe6,  // Timer A4
    0xffe8,  // Timer A3
    0xffea,  // Timer A2
    0xffec,  // Timer A1
    0xffee,  // Timer A0
    0xfff0,  // external INT2 pin
    0xfff2,  // external INT1 pin
    0xfff4,  // external INT0 pin

    // non-maskable
    0xfff6,  // watchdog timer
    0xfff8,  // debugger control
    0xfffa,  // BRK
    0xfffc,  // divide by zero
    0xfffe,  // RESET
};

const MameDerivedM37702Adapter::opcode_func* const MameDerivedM37702Adapter::m37710i_opcodes[4] = {
    m37710i_opcodes_M0X0,
    m37710i_opcodes_M0X1,
    m37710i_opcodes_M1X0,
    m37710i_opcodes_M1X1,
};

const MameDerivedM37702Adapter::opcode_func* const MameDerivedM37702Adapter::m37710i_opcodes2[4] = {
    m37710i_opcodes42_M0X0,
    m37710i_opcodes42_M0X1,
    m37710i_opcodes42_M1X0,
    m37710i_opcodes42_M1X1,
};

const MameDerivedM37702Adapter::opcode_func* const MameDerivedM37702Adapter::m37710i_opcodes3[4] = {
    m37710i_opcodes89_M0X0,
    m37710i_opcodes89_M0X1,
    m37710i_opcodes89_M1X0,
    m37710i_opcodes89_M1X1,
};

const MameDerivedM37702Adapter::get_reg_func MameDerivedM37702Adapter::m37710i_get_reg[4] = {
    &MameDerivedM37702Adapter::m37710i_get_reg_M0X0,
    &MameDerivedM37702Adapter::m37710i_get_reg_M0X1,
    &MameDerivedM37702Adapter::m37710i_get_reg_M1X0,
    &MameDerivedM37702Adapter::m37710i_get_reg_M1X1,
};

const MameDerivedM37702Adapter::set_reg_func MameDerivedM37702Adapter::m37710i_set_reg[4] = {
    &MameDerivedM37702Adapter::m37710i_set_reg_M0X0,
    &MameDerivedM37702Adapter::m37710i_set_reg_M0X1,
    &MameDerivedM37702Adapter::m37710i_set_reg_M1X0,
    &MameDerivedM37702Adapter::m37710i_set_reg_M1X1,
};

const MameDerivedM37702Adapter::execute_func MameDerivedM37702Adapter::m37710i_execute[4] = {
    &MameDerivedM37702Adapter::m37710i_execute_M0X0,
    &MameDerivedM37702Adapter::m37710i_execute_M0X1,
    &MameDerivedM37702Adapter::m37710i_execute_M1X0,
    &MameDerivedM37702Adapter::m37710i_execute_M1X1,
};

MameDerivedM37702Adapter::MameDerivedM37702Adapter() {
    m37710i_set_execution_mode(EXECUTION_MODE_M0X0);
}

void MameDerivedM37702Adapter::SetExternalCallbacks(ExternalReadFn read, ExternalWriteFn write) {
    externalRead_ = std::move(read);
    externalWrite_ = std::move(write);
}

void MameDerivedM37702Adapter::SetInternalRom(std::vector<std::uint8_t> rom) {
    internalRom_ = std::move(rom);
}

void MameDerivedM37702Adapter::SetPortCallbacks(int port, PortReadFn read, PortWriteFn write) {
    if (port < 0 || port >= 11) return;
    portRead_[port] = std::move(read);
    portWrite_[port] = std::move(write);
}

void MameDerivedM37702Adapter::SetAnalogCallback(int channel, AnalogReadFn read) {
    if (channel < 0 || channel >= 8) return;
    analogRead_[channel] = std::move(read);
}

void MameDerivedM37702Adapter::ClearInternalRam() {
    std::fill(std::begin(internalRam_), std::end(internalRam_), std::uint8_t{0});
}

MameDerivedM37702Adapter::RegisterSnapshot MameDerivedM37702Adapter::Snapshot() const {
    RegisterSnapshot s;
    s.pc = m_pg | m_pc;
    s.a = m_a | m_b;
    s.b = m_ba | m_bb;
    s.x = m_x;
    s.y = m_y;
    s.s = m_s;
    s.dpr = m_dpr;
    s.dt = m_dt;
    s.pendingIrq = m_line_irq;
    s.stopped = m_stopped != 0;
    return s;
}

// ---------------------------------------------------------------------------
// bus
// ---------------------------------------------------------------------------

std::uint8_t MameDerivedM37702Adapter::ReadByteBus(std::uint32_t address) {
    address &= 0xffffff;
    if (address < kRamBase) { ++bus_effects_; return ReadRegister(address); }
    if (address < kRamEnd) return internalRam_[address - kRamBase];
    if (!internalRom_.empty() && address >= kRomBase && address < kRomEnd) {
        const std::uint32_t offset = address - kRomBase;
        return offset < internalRom_.size() ? internalRom_[offset] : std::uint8_t{0};
    }
    ++bus_effects_;
    if (!externalRead_) return 0;
    const std::uint16_t word = externalRead_(address & ~1u, (address & 1) ? 0xff00 : 0x00ff);
    return static_cast<std::uint8_t>((address & 1) ? (word >> 8) : word);
}

void MameDerivedM37702Adapter::WriteByteBus(std::uint32_t address, std::uint8_t data) {
    address &= 0xffffff;
    ++bus_effects_;
    if (address < kRamBase) {
        WriteRegister(address, data);
        return;
    }
    if (address < kRamEnd) {
        internalRam_[address - kRamBase] = data;
        return;
    }
    if (!internalRom_.empty() && address >= kRomBase && address < kRomEnd) return;
    if (!externalWrite_) return;
    if (address & 1)
        externalWrite_(address & ~1u, static_cast<std::uint16_t>(data << 8), 0xff00);
    else
        externalWrite_(address & ~1u, data, 0x00ff);
}

std::uint16_t MameDerivedM37702Adapter::ReadWordBus(std::uint32_t address) {
    address &= 0xfffffe;
    if (address < kRamBase) {
        ++bus_effects_;
        bool handled = false;
        const std::uint16_t v = ReadRegister16(address, handled);
        if (handled) return v;
        return static_cast<std::uint16_t>(ReadRegister(address) | (ReadRegister(address + 1) << 8));
    }
    if (address < kRamEnd) {
        const std::uint32_t o = address - kRamBase;
        return static_cast<std::uint16_t>(internalRam_[o] | (internalRam_[o + 1] << 8));
    }
    if (!internalRom_.empty() && address >= kRomBase && address < kRomEnd) {
        const std::uint32_t o = address - kRomBase;
        const std::uint8_t lo = o < internalRom_.size() ? internalRom_[o] : 0;
        const std::uint8_t hi = o + 1 < internalRom_.size() ? internalRom_[o + 1] : 0;
        return static_cast<std::uint16_t>(lo | (hi << 8));
    }
    ++bus_effects_;
    return externalRead_ ? externalRead_(address, 0xffff) : std::uint16_t{0};
}

std::uint32_t MameDerivedM37702Adapter::ReadWordUnaligned(std::uint32_t address) {
    if (WORD_ALIGNED(address)) return ReadWordBus(address);
    return ReadByteBus(address) | (static_cast<std::uint32_t>(ReadByteBus(address + 1)) << 8);
}

void MameDerivedM37702Adapter::WriteWordUnaligned(std::uint32_t address, std::uint32_t data) {
    address &= 0xffffff;
    ++bus_effects_;
    if (!WORD_ALIGNED(address)) {
        WriteByteBus(address, static_cast<std::uint8_t>(data));
        WriteByteBus(address + 1, static_cast<std::uint8_t>(data >> 8));
        return;
    }
    if (address < kRamBase) {
        if (!WriteRegister16(address, static_cast<std::uint16_t>(data))) {
            WriteRegister(address, static_cast<std::uint8_t>(data));
            WriteRegister(address + 1, static_cast<std::uint8_t>(data >> 8));
        }
        return;
    }
    if (address < kRamEnd) {
        internalRam_[address - kRamBase] = static_cast<std::uint8_t>(data);
        internalRam_[address - kRamBase + 1] = static_cast<std::uint8_t>(data >> 8);
        return;
    }
    if (!internalRom_.empty() && address >= kRomBase && address < kRomEnd) return;
    if (externalWrite_) externalWrite_(address, static_cast<std::uint16_t>(data), 0xffff);
}

// ---------------------------------------------------------------------------
// on-chip registers (m37702m2_device::map and the handlers in m37710.cpp)
// ---------------------------------------------------------------------------

std::uint8_t MameDerivedM37702Adapter::GetPortReg(int p) {
    const std::uint8_t d = m_port_dir[p];
    if (d != 0xff) {
        const std::uint8_t in = portRead_[p] ? portRead_[p]() : std::uint8_t{0xff};
        return static_cast<std::uint8_t>((in & ~d) | (m_port_regs[p] & d));
    }
    return m_port_regs[p];
}

void MameDerivedM37702Adapter::SetPortReg(int p, std::uint8_t data) {
    const std::uint8_t d = m_port_dir[p];
    if (d != 0 && portWrite_[p]) portWrite_[p](static_cast<std::uint8_t>(data & d));
    m_port_regs[p] = data;
}

std::uint8_t MameDerivedM37702Adapter::ReadRegister(std::uint32_t a) {
    if (a >= 0x02 && a <= 0x15 && !(a & 1)) {
        const int w = static_cast<int>((a - 2) >> 1);
        const int p = (w & ~1) + 0;
        return (w & 1) ? m_port_dir[p] : GetPortReg(p);
    }
    if (a >= 0x03 && a <= 0x11 && (a & 1)) {
        const int w = static_cast<int>((a - 2) >> 1);
        const int p = (w & ~1) + 1;
        return (w & 1) ? m_port_dir[p] : GetPortReg(p);
    }
    if (a >= 0x20 && a <= 0x2f) {
        const std::uint16_t v = m_ad_result[(a - 0x20) >> 1];
        return static_cast<std::uint8_t>((a & 1) ? (v >> 8) : v);
    }
    if (a >= 0x46 && a <= 0x55) {
        const std::uint16_t v = m_timer_reg[(a - 0x46) >> 1];
        return static_cast<std::uint8_t>((a & 1) ? (v >> 8) : v);
    }
    if (a >= 0x56 && a <= 0x5d) return m_timer_mode[a - 0x56];
    if (a >= 0x70 && a <= 0x7f) return GetIntControl(kIntControlLine[a - 0x70]);
    switch (a) {
        case 0x1e: return m_ad_control;
        case 0x1f: return m_ad_sweep;
        case 0x30: return m_uart_mode[0];
        case 0x34: return m_uart_ctrl_reg0[0];
        case 0x35: return m_uart_ctrl_reg1[0];
        case 0x38: return m_uart_mode[1];
        case 0x3c: return m_uart_ctrl_reg0[1];
        case 0x3d: return m_uart_ctrl_reg1[1];
        case 0x40: return m_count_start;
        case 0x44: return m_up_down_reg & 0x1f;  // bits 7-5 read back as 0
        case 0x5e: return m_proc_mode & 0xf7;
        case 0x61: return m_watchdog_freq;
        default: return 0;
    }
}

std::uint16_t MameDerivedM37702Adapter::ReadRegister16(std::uint32_t a, bool& handled) {
    handled = true;
    if (a >= 0x20 && a <= 0x2e) return m_ad_result[(a - 0x20) >> 1];
    if (a >= 0x46 && a <= 0x54) return m_timer_reg[(a - 0x46) >> 1];
    if (a == 0x36 || a == 0x3e) return 0;  // UART receive buffers
    handled = false;
    return 0;
}

bool MameDerivedM37702Adapter::WriteRegister16(std::uint32_t a, std::uint16_t data) {
    if (a >= 0x46 && a <= 0x54) {
        m_timer_reg[(a - 0x46) >> 1] = data;
        return true;
    }
    if (a == 0x32 || a == 0x3a) return true;  // UART transmit buffers (nothing is transmitted)
    return false;
}

void MameDerivedM37702Adapter::SetIntControl(int level, std::uint8_t data) {
    m_int_control[level] = data;
    m37710i_update_irqs();
}

void MameDerivedM37702Adapter::CountStartWrite(std::uint8_t data) {
    const std::uint8_t prev = m_count_start;
    m_count_start = data;
    for (int i = 0; i < 8; i++)
        if (Bit(data, i) && !Bit(prev, i)) RecalcTimer(i);
}

void MameDerivedM37702Adapter::AdControlWrite(std::uint8_t data) {
    if (Bit(data, 6) && !Bit(m_ad_control, 6)) {
        // A-D conversion clock may be selected as f2/4 or f2/2
        m_ad_left = 57 * (Bit(data, 7) ? 2 : 4);
        if (Bit(data, 4)) data &= 0xf8;
    } else if (!Bit(data, 6)) {
        m_ad_left = 0;
    }
    m_ad_control = data;
}

void MameDerivedM37702Adapter::WriteRegister(std::uint32_t a, std::uint8_t data) {
    if (a >= 0x02 && a <= 0x15 && !(a & 1)) {
        const int w = static_cast<int>((a - 2) >> 1);
        const int p = (w & ~1) + 0;
        if (w & 1) m_port_dir[p] = data; else SetPortReg(p, data);
        return;
    }
    if (a >= 0x03 && a <= 0x11 && (a & 1)) {
        const int w = static_cast<int>((a - 2) >> 1);
        const int p = (w & ~1) + 1;
        if (w & 1) m_port_dir[p] = data; else SetPortReg(p, data);
        return;
    }
    if (a >= 0x46 && a <= 0x55) {
        std::uint16_t& r = m_timer_reg[(a - 0x46) >> 1];
        r = (a & 1) ? static_cast<std::uint16_t>((r & 0x00ff) | (data << 8)) : static_cast<std::uint16_t>((r & 0xff00) | data);
        return;
    }
    if (a >= 0x56 && a <= 0x5d) {
        m_timer_mode[a - 0x56] = data;
        return;
    }
    if (a >= 0x70 && a <= 0x7f) {
        SetIntControl(kIntControlLine[a - 0x70], data);
        return;
    }
    switch (a) {
        case 0x1e: AdControlWrite(data); break;
        case 0x1f: m_ad_sweep = data; break;
        case 0x30: m_uart_mode[0] = data; break;
        case 0x31: m_uart_baud[0] = data; break;
        case 0x34: m_uart_ctrl_reg0[0] = static_cast<std::uint8_t>((data & ~8) | (m_uart_ctrl_reg0[0] & 8)); break;
        case 0x35: m_uart_ctrl_reg1[0] = static_cast<std::uint8_t>((m_uart_ctrl_reg1[0] & (Bit(data, 2) ? 0xfa : 0x0a)) | (data & 0x05)); break;
        case 0x38: m_uart_mode[1] = data; break;
        case 0x39: m_uart_baud[1] = data; break;
        case 0x3c: m_uart_ctrl_reg0[1] = static_cast<std::uint8_t>((data & ~8) | (m_uart_ctrl_reg0[1] & 8)); break;
        case 0x3d: m_uart_ctrl_reg1[1] = static_cast<std::uint8_t>((m_uart_ctrl_reg1[1] & (Bit(data, 2) ? 0xfa : 0x0a)) | (data & 0x05)); break;
        case 0x40: CountStartWrite(data); break;
        case 0x42: m_one_shot_start = data; break;
        case 0x44: m_up_down_reg = data; break;
        case 0x5e: m_proc_mode = data; break;
        case 0x60: break;  // watchdog timer reset
        case 0x61: m_watchdog_freq = data; break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// timers (m37710_recalc_timer / m37710_timer_cb / ad_timer_cb)
// ---------------------------------------------------------------------------

void MameDerivedM37702Adapter::RecalcTimer(int timer) {
    if (!Bit(m_count_start, timer)) return;
    const int tval = m_timer_reg[timer];

    // MAME ignores a timer running at the full input clock with a zero count
    if (tval == 0 && (m_timer_mode[timer] & 0xc0) == 0) return;

    // only timer mode (mode bits 0-1 = 0) is generated; the other modes need external pins
    if ((m_timer_mode[timer] & 0x3) == 0) {
        const std::uint64_t clocks = static_cast<std::uint64_t>(kTimerScale[m_timer_mode[timer] >> 6]) * (tval + 1);
        const std::uint64_t cycles = std::max<std::uint64_t>(1, clocks / 2);
        if (m_timer_has_expired[timer] && totalCycles_ >= m_timer_expired_at[timer] &&
            totalCycles_ - m_timer_expired_at[timer] <= kTimerRestartRaceCycles) {
            m37710_set_irq_line(M37710_LINE_TIMERA0 - timer, CLEAR_LINE);
        }
        m_timer_left[timer] = cycles;
        m_timer_reload[timer] = cycles;
    }
}

std::uint64_t MameDerivedM37702Adapter::CyclesToNextEvent() const {
    std::uint64_t next = kNever;
    for (int i = 0; i < 8; i++)
        if (m_timer_left[i] != 0) next = std::min(next, m_timer_left[i]);
    if (m_ad_left != 0) next = std::min(next, m_ad_left);
    return next;
}

void MameDerivedM37702Adapter::AdvanceTime(std::uint64_t cycles) {
    totalCycles_ += cycles;
    for (int i = 0; i < 8; i++) {
        if (m_timer_left[i] == 0) continue;
        std::uint64_t c = cycles;
        while (m_timer_left[i] != 0 && c >= m_timer_left[i]) {
            c -= m_timer_left[i];
            m_timer_left[i] = m_timer_reload[i];
            m_timer_expired_at[i] = totalCycles_ - c;
            m_timer_has_expired[i] = true;
            m37710_set_irq_line(M37710_LINE_TIMERA0 - i, ASSERT_LINE);
        }
        if (m_timer_left[i] != 0) m_timer_left[i] -= c;
    }
    if (m_ad_left != 0) {
        if (cycles >= m_ad_left) {
            m_ad_left = 0;
            const int line = m_ad_control & 0x07;
            m_ad_result[line] = analogRead_[line] ? analogRead_[line]() : std::uint16_t{0};
            if (Bit(m_ad_control, 4)) m_ad_control = static_cast<std::uint8_t>((m_ad_control & 0xf8) | ((line + 1) & 0x07));
            // repeat or sweep conversion
            if (Bit(m_ad_control, 3) || (Bit(m_ad_control, 4) && line != (m_ad_sweep & 0x03) * 2 + 1)) {
                m_ad_left = 57 * (Bit(m_ad_control, 7) ? 2 : 4);
            } else {
                // interrupt occurs only when conversion stops
                m37710_set_irq_line(M37710_LINE_ADC, ASSERT_LINE);
                m_ad_control &= 0xbf;
            }
        } else {
            m_ad_left -= cycles;
        }
    }
}

// ---------------------------------------------------------------------------
// interrupts and execution
// ---------------------------------------------------------------------------

void MameDerivedM37702Adapter::m37710i_update_irqs() {
    int curirq, pending = LINE_IRQ;
    int wantedIRQ = -1;
    int curpri = 0;

    for (curirq = M37710_INTERRUPT_MAX - 1; curirq >= 0; curirq--) {
        if ((pending & (1 << curirq))) {
            // this IRQ is set
            if (curirq < M37710_MASKABLE_INTERRUPTS) {
                int control = m_int_control[curirq];
                int thispri = control & 7;
                // it's maskable, check if the level works, also make sure it's acceptable for the current CPU level
                if (!FLAG_I && thispri > curpri && thispri > static_cast<int>(m_ipl)) {
                    // mark us as the best candidate
                    wantedIRQ = curirq;
                    curpri = thispri;
                }
            } else {
                // non-maskable
                wantedIRQ = curirq;
                curpri = 7;
                break;  // no more processing, NMIs always win
            }
        }
    }

    if (wantedIRQ != -1) {
        // make sure we're running to service the interrupt
        CPU_STOPPED &= ~STOP_LEVEL_WAI;

        // auto-clear line
        m37710_set_irq_line(wantedIRQ, CLEAR_LINE);

        // let's do it...
        // push PB, then PC, then status
        CLK(13);
        m37710i_push_8(REG_PG >> 16);
        m37710i_push_16(REG_PC);
        m37710i_push_8(m_ipl);
        m37710i_push_8(m37710i_get_reg_ps());

        // set I to 1, set IPL to the interrupt we're taking
        FLAG_I = IFLAG_SET;
        m_ipl = curpri;
        // then PG=0, PC=(vector)
        REG_PG = 0;
        REG_PC = m37710_read_16(m37710_irq_vectors[wantedIRQ]);
    }
}

void MameDerivedM37702Adapter::m37710_set_irq_line(int line, int state) {
    switch (line) {
        // maskable interrupts
        case M37710_LINE_ADC:
        case M37710_LINE_UART1XMIT:
        case M37710_LINE_UART1RECV:
        case M37710_LINE_UART0XMIT:
        case M37710_LINE_UART0RECV:
        case M37710_LINE_TIMERB2:
        case M37710_LINE_TIMERB1:
        case M37710_LINE_TIMERB0:
        case M37710_LINE_TIMERA4:
        case M37710_LINE_TIMERA3:
        case M37710_LINE_TIMERA2:
        case M37710_LINE_TIMERA1:
        case M37710_LINE_TIMERA0:
        case M37710_LINE_IRQ2:
        case M37710_LINE_IRQ1:
        case M37710_LINE_IRQ0:
        case M37710_LINE_DMA0:
        case M37710_LINE_DMA1:
        case M37710_LINE_DMA2:
        case M37710_LINE_DMA3:
            switch (state) {
                case CLEAR_LINE:
                    LINE_IRQ &= ~(1u << line);
                    m_int_control[line] &= ~8;
                    break;

                case ASSERT_LINE:
                case HOLD_LINE:
                    LINE_IRQ |= (1u << line);
                    m_int_control[line] |= 8;
                    break;

                default: break;
            }
            break;

        default: break;
    }
}

void MameDerivedM37702Adapter::SetIrqLine(int line, bool asserted) {
    m37710_set_irq_line(line, asserted ? ASSERT_LINE : CLEAR_LINE);
}

void MameDerivedM37702Adapter::m37710i_set_execution_mode(std::uint32_t mode) {
    m_opcodes = m37710i_opcodes[mode];
    m_opcodes42 = m37710i_opcodes2[mode];
    m_opcodes89 = m37710i_opcodes3[mode];
    FTABLE_GET_REG = m37710i_get_reg[mode];
    FTABLE_SET_REG = m37710i_set_reg[mode];
    m_execute = m37710i_execute[mode];
}

void MameDerivedM37702Adapter::m37710i_interrupt_software(std::uint32_t vector) {
    CLK(13);
    m37710i_push_8(REG_PG >> 16);
    m37710i_push_16(REG_PC);
    m37710i_push_8(m_ipl);
    m37710i_push_8(m37710i_get_reg_ps());
    FLAG_I = IFLAG_SET;
    REG_PG = 0;
    REG_PC = m37710_read_16(vector);
}

void MameDerivedM37702Adapter::Reset() {
    // timers stop
    for (int i = 0; i < 8; i++) {
        m_timer_left[i] = 0;
        m_timer_reload[i] = 0;
        m_timer_has_expired[i] = false;
    }
    m_ad_left = 0;

    /* Start the CPU */
    CPU_STOPPED = 0;

    /* Reset internal registers */
    std::fill(std::begin(m_port_dir), std::end(m_port_dir), std::uint8_t{0});

    // A-D
    m_ad_control &= 7;
    m_ad_sweep = static_cast<std::uint8_t>((m_ad_sweep & ~0xdc) | 3);

    // UARTs
    for (int i = 0; i < 2; i++) {
        m_uart_mode[i] = 0;
        m_uart_ctrl_reg0[i] = static_cast<std::uint8_t>((m_uart_ctrl_reg0[i] & 0xe0) | 8);
        m_uart_ctrl_reg1[i] = 2;
    }

    // timers
    m_count_start = 0;
    m_one_shot_start &= ~0x1f;
    m_up_down_reg = 0;
    for (int i = 0; i < 8; i++) m_timer_mode[i] = 0;

    m_proc_mode = 0;        // processor mode
    m_watchdog_freq &= ~1;  // watchdog timer frequency

    // interrupt control
    for (int i = 0; i <= M37710_LINE_TIMERA0; i++) m_int_control[i] &= ~0xf;
    for (int i = M37710_LINE_IRQ2; i <= M37710_LINE_IRQ0; i++) m_int_control[i] &= ~0x3f;

    /* Clear IPL, m, x, D and set I */
    m_ipl = 0;
    FLAG_M = MFLAG_CLEAR;
    FLAG_X = XFLAG_CLEAR;
    FLAG_D = DFLAG_CLEAR;
    FLAG_I = IFLAG_SET;

    /* Clear all pending interrupts */
    LINE_IRQ = 0;
    IRQ_DELAY = 0;

    /* 37710 boots in full native mode */
    REG_DPR = 0;
    REG_PG = 0;
    REG_DT = 0;
    REG_S = (REG_S & 0xff) | 0x100;
    REG_XH = REG_X & 0xff00; REG_X &= 0xff;
    REG_YH = REG_Y & 0xff00; REG_Y &= 0xff;
    REG_B = REG_A & 0xff00; REG_A &= 0xff;
    REG_BB = REG_BA & 0xff00; REG_BA &= 0xff;

    /* Set the function tables to emulation mode */
    m37710i_set_execution_mode(EXECUTION_MODE_M0X0);

    /* Fetch the reset vector */
    REG_PC = m37710_read_16(0xfffe);
}

std::uint64_t MameDerivedM37702Adapter::Execute(std::uint64_t cycles) {
    std::uint64_t used = 0;
    probe_valid_ = false;
    while (used < cycles) {
        m_ICount = 0;
        m37710i_update_irqs();
        std::uint64_t step = static_cast<std::uint64_t>(-m_ICount);  // cycles spent entering an interrupt
        if (step != 0) {
            AdvanceTime(step);
            used += step;
            continue;
        }

        if (CPU_STOPPED) {
            // WAI/STP: idle until the next timer event or the end of the slice
            std::uint64_t idle = std::min(cycles - used, CyclesToNextEvent());
            if (idle == 0) idle = 1;
            AdvanceTime(idle);
            used += idle;
            continue;
        }

        int spent = (this->*m_execute)(1);
        if (spent <= 0) spent = 1;
        AdvanceTime(static_cast<std::uint64_t>(spent));
        used += static_cast<std::uint64_t>(spent);
        if (idle_skip_ && used < cycles) used += TrySkipIdleLoop(cycles - used);
    }
    return used;
}

MameDerivedM37702Adapter::LoopProbe MameDerivedM37702Adapter::CaptureProbe() const {
    return LoopProbe{m_a, m_b, m_ba, m_bb, m_x, m_y, m_xh, m_yh, m_s, m_pc, m_pg, m_dt, m_dpr,
                     m_flag_e, m_flag_m, m_flag_x, m_flag_n, m_flag_v, m_flag_d, m_flag_i, m_flag_z, m_flag_c,
                     m_line_irq, m_ipl, m_irq_delay, m_source, m_destination, totalCycles_, bus_effects_};
}

bool MameDerivedM37702Adapter::ProbeMatches(const LoopProbe& p) const {
    return m_pc == p.pc && m_pg == p.pg && m_a == p.a && m_b == p.b && m_ba == p.ba && m_bb == p.bb && m_x == p.x &&
           m_y == p.y && m_xh == p.xh && m_yh == p.yh && m_s == p.s && m_dt == p.dt && m_dpr == p.dpr &&
           m_flag_e == p.e && m_flag_m == p.m && m_flag_x == p.xf && m_flag_n == p.n && m_flag_v == p.v &&
           m_flag_d == p.d && m_flag_i == p.i && m_flag_z == p.z && m_flag_c == p.c && m_line_irq == p.lineIrq &&
           m_ipl == p.ipl && m_irq_delay == p.irqDelay && m_source == p.source && m_destination == p.destination;
}

std::uint64_t MameDerivedM37702Adapter::TrySkipIdleLoop(std::uint64_t budget) {
    if (probe_valid_ && bus_effects_ == probe_.effects && ProbeMatches(probe_)) {
        const std::uint64_t period = totalCycles_ - probe_.cycles;
        probe_.cycles = totalCycles_;
        if (period == 0) return 0;
        const std::uint64_t next = CyclesToNextEvent();
        const std::uint64_t byEvent = next == kNever ? kNever : (next - 1) / period;
        const std::uint64_t passes = std::min(budget / period, byEvent);
        if (passes == 0) return 0;
        AdvanceTime(passes * period);
        probe_.cycles = totalCycles_;
        return passes * period;
    }
    if (!probe_valid_ || bus_effects_ != probe_.effects) {
        probe_ = CaptureProbe();
        probe_valid_ = true;
        probe_count_ = 0;
        probe_limit_ = 1;
        return 0;
    }
    // Compare against a state that is renewed after 1, 2, 4 ... 64 instructions, so loops of up to 64 instructions are found.
    if (++probe_count_ >= probe_limit_) {
        probe_ = CaptureProbe();
        probe_count_ = 0;
        if (probe_limit_ < 64) probe_limit_ *= 2;
    }
    return 0;
}
