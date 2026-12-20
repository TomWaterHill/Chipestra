// license:BSD-3-Clause
// copyright-holders:Olivier Galibert
// Ported and adapted for Chipestra from MAME (https://github.com/mamedev/mame, tag mame0289):
//   src/devices/cpu/m6502/om6502.lst, ow65c02.lst, dr65c02.lst  [copyright-holders:Olivier Galibert]
// See THIRD-PARTY-NOTICES.md.
// Changes for Chipestra: Copyright (C) 2026 Tom Water Hill
//
// The instruction bodies below are the sequences of the .lst files, in order: every Read/Write/
// ReadPc/ReadArg costs one cycle, and Prefetch() is the opcode fetch that ends an instruction.
// The R65C02 dispatch table takes each instruction from ow65c02.lst where it is defined there and
// from om6502.lst otherwise. (Included once by mame_derived_r65c02_adapter.cpp.)

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)  // mod-2^N register arithmetic, as in the original
#endif

void MameDerivedR65c02Adapter::Op_brk_c_imp() {
    if(irqTaken_ || nmiPending_) {
        ReadPc();
    } else {
        ReadPc();
        pc_++;
    }
    Write(sp_, pc_ >> 8);
    DecSp();
    Write(sp_, pc_);
    DecSp();
    Write(sp_, irqTaken_ || nmiPending_ ? p_ & ~kFlagB : p_);
    DecSp();
    if(irqTaken_ && nmiPending_) {
        ++nmiServiceCount_;
        pc_ = ReadArg(0xfffa);
        pc_ = SetH(pc_, ReadArg(0xfffb));
        nmiPending_ = false;
    } else {
        if(irqTaken_)
        ++irqServiceCount_;
        pc_ = ReadArg(0xfffe);
        pc_ = SetH(pc_, ReadArg(0xffff));
    }
    irqTaken_ = false;
    p_ = (p_ | kFlagI) & ~kFlagD; // Do *not* move after the prefetch
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_imm() {
    ReadPc();
    pc_++;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_c_imp() {
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tsb_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    if(a_ & tmp2_)
    p_ &= ~kFlagZ;
    else
    p_ |= kFlagZ;
    tmp2_ |= a_;
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_asl_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoAsl(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rmb_bzp() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ &= ~(1 << ((ir_ >> 4) & 7));
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_php_imp() {
    ReadPc();
    Write(sp_, p_);
    DecSp();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_imm() {
    tmp_ = ReadPc();
    pc_++;
    a_ |= tmp_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_asl_acc() {
    ReadPc();
    a_ = DoAsl(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tsb_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    if(a_ & tmp2_)
    p_ &= ~kFlagZ;
    else
    p_ |= kFlagZ;
    tmp2_ |= a_;
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_asl_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoAsl(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bbr_zpb() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp_ = ReadPc();
    pc_++;
    if(!(tmp2_ & (1 << ((ir_ >> 4) & 7)))) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bpl_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(!(p_ & kFlagN)) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_trb_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    if(a_ & tmp2_)
    p_ &= ~kFlagZ;
    else
    p_ |= kFlagZ;
    tmp2_ &= ~a_;
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_asl_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoAsl(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_clc_imp() {
    ReadPc();
    p_ &= ~kFlagC;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inc_acc() {
    ReadPc();
    a_++;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_trb_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    if(a_ & tmp2_)
    p_ &= ~kFlagZ;
    else
    p_ |= kFlagZ;
    tmp2_ &= ~a_;
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ora_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    a_ |= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_asl_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoAsl(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_jsr_adr() {
    tmp_ = ReadPc();
    pc_++;
    Read(sp_);
    Write(sp_, pc_>>8);
    DecSp();
    Write(sp_, pc_);
    DecSp();
    tmp_ = SetH(tmp_, ReadPc());
    pc_ = tmp_;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bit_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoBit(tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rol_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRol(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_plp_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    tmp_ = Read(sp_) | (kFlagB|kFlagE);
    Prefetch();
    p_ = tmp_; // Do *not* move it before the prefetch
}

void MameDerivedR65c02Adapter::Op_and_imm() {
    tmp_ = ReadPc();
    pc_++;
    a_ &= tmp_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rol_acc() {
    ReadPc();
    a_ = DoRol(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bit_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoBit(tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rol_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRol(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bmi_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(p_ & kFlagN) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bit_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    DoBit(tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rol_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRol(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sec_imp() {
    ReadPc();
    p_ |= kFlagC;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dec_acc() {
    ReadPc();
    a_--;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bit_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    DoBit(tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_and_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    a_ &= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rol_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRol(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rti_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    p_ = Read(sp_) | (kFlagB|kFlagE);
    IncSp();
    pc_ = Read(sp_);
    IncSp();
    pc_ = SetH(pc_, Read(sp_));
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_zpg() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lsr_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoLsr(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_pha_imp() {
    ReadPc();
    Write(sp_, a_);
    DecSp();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_imm() {
    tmp_ = ReadPc();
    pc_++;
    a_ ^= tmp_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lsr_acc() {
    ReadPc();
    a_ = DoLsr(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_jmp_adr() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_ = tmp_;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lsr_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoLsr(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bvc_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(!(p_ & kFlagV)) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Read(std::uint8_t(tmp_+x_));
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lsr_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoLsr(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cli_imp() {
    ReadPc();
    Prefetch();
    p_ &= ~kFlagI; // Do *not* move it before the prefetch
}

void MameDerivedR65c02Adapter::Op_eor_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_phy_imp() {
    ReadPc();
    Write(sp_, y_);
    DecSp();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_c_aba() {
    ReadPc();
    pc_++;
    ReadPc();
    pc_++;
    ReadPc();
    ReadPc();
    ReadPc();
    ReadPc();
    ReadPc();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_eor_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    a_ ^= tmp2_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lsr_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoLsr(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_rts_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    pc_ = Read(sp_);
    IncSp();
    pc_ = SetH(pc_, Read(sp_));
    ReadPc();
    pc_++;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stz_zpg() {
    tmp_ = ReadPc();
    pc_++;
    Write(tmp_, 0x00);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ror_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRor(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_pla_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    a_ = Read(sp_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_imm() {
    tmp_ = ReadPc();
    pc_++;
    DoAdc(tmp_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ror_acc() {
    ReadPc();
    a_ = DoRor(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_jmp_c_ind() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    pc_ = Read(tmp_);
    Read(SetL(tmp_, tmp_+1));
    pc_ = SetH(pc_, Read(tmp_+1));
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ror_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRor(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bvs_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(p_ & kFlagV) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stz_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Write(std::uint8_t(tmp_+x_), 0x00);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ror_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRor(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sei_imp() {
    ReadPc();
    Prefetch();
    p_ |= kFlagI; // Do *not* move it before the prefetch
}

void MameDerivedR65c02Adapter::Op_adc_c_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ply_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    y_ = Read(sp_);
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_jmp_iax() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    pc_ = Read(tmp_);
    pc_ = SetH(pc_, Read(tmp_+1));
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_adc_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    DoAdc(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ror_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ = DoRor(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bra_rel() {
    tmp_ = ReadPc();
    pc_++;
    ReadPc();
    if(PageChanging(pc_, std::int8_t(tmp_))) {
        ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
    }
    pc_ += std::int8_t(tmp_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    Write(tmp_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sty_zpg() {
    tmp_ = ReadPc();
    pc_++;
    Write(tmp_, y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_zpg() {
    tmp_ = ReadPc();
    pc_++;
    Write(tmp_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stx_zpg() {
    tmp_ = ReadPc();
    pc_++;
    Write(tmp_, x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_smb_bzp() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_ |= 1 << ((ir_ >> 4) & 7);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dey_imp() {
    ReadPc();
    y_--;
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bit_imm() {
    tmp_ = ReadPc();
    pc_++;
    if(a_ & tmp_)
    p_ &= ~kFlagZ;
    else
    p_ |= kFlagZ;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_txa_imp() {
    ReadPc();
    a_ = x_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sty_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Write(tmp_, y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Write(tmp_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stx_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Write(tmp_, x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bbs_zpb() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp_ = ReadPc();
    pc_++;
    if(tmp2_ & (1 << ((ir_ >> 4) & 7))) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bcc_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(!(p_ & kFlagC)) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    Read(SetL(tmp_, tmp_+y_));
    Write(tmp_+y_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    Write(tmp_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sty_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Write(std::uint8_t(tmp_+x_), y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Write(std::uint8_t(tmp_+x_), a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stx_zpy() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    Write(std::uint8_t(tmp_+y_), x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tya_imp() {
    ReadPc();
    a_ = y_;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+y_));
    Write(tmp_+y_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_txs_imp() {
    ReadPc();
    sp_ = SetL(sp_, x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stz_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Write(tmp_, 0x00);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sta_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    Write(tmp_+x_, a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_stz_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    Write(tmp_+x_, 0x00);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldy_imm() {
    y_ = ReadPc();
    pc_++;
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    a_ = Read(tmp_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldx_imm() {
    x_ = ReadPc();
    pc_++;
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldy_zpg() {
    tmp_ = ReadPc();
    pc_++;
    y_ = Read(tmp_);
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_zpg() {
    tmp_ = ReadPc();
    pc_++;
    a_ = Read(tmp_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldx_zpg() {
    tmp_ = ReadPc();
    pc_++;
    x_ = Read(tmp_);
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tay_imp() {
    ReadPc();
    y_ = a_;
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_imm() {
    a_ = ReadPc();
    pc_++;
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tax_imp() {
    ReadPc();
    x_ = a_;
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldy_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    y_ = Read(tmp_);
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    a_ = Read(tmp_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldx_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    x_ = Read(tmp_);
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bcs_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(p_ & kFlagC) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    a_ = Read(tmp_+y_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    a_ = Read(tmp_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldy_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    y_ = Read(std::uint8_t(tmp_+x_));
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    a_ = Read(std::uint8_t(tmp_+x_));
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldx_zpy() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    x_ = Read(std::uint8_t(tmp_+y_));
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_clv_imp() {
    ReadPc();
    p_ &= ~kFlagV;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    a_ = Read(tmp_ + y_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_tsx_imp() {
    ReadPc();
    x_ = sp_;
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldy_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    y_ = Read(tmp_);
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_lda_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    a_ = Read(tmp_ + x_);
    SetNz(a_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_ldx_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    x_ = Read(tmp_ + y_);
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpy_imm() {
    tmp_ = ReadPc();
    pc_++;
    DoCmp(y_, tmp_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpy_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(y_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dec_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_--;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_iny_imp() {
    ReadPc();
    y_++;
    SetNz(y_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_imm() {
    tmp_ = ReadPc();
    pc_++;
    DoCmp(a_, tmp_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dex_imp() {
    ReadPc();
    x_--;
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpy_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(y_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dec_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_--;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_bne_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(!(p_ & kFlagZ)) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dec_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_--;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cld_imp() {
    ReadPc();
    p_ &= ~kFlagD;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_phx_imp() {
    ReadPc();
    Write(sp_, x_);
    DecSp();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cmp_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    DoCmp(a_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_dec_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_--;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpx_imm() {
    tmp_ = ReadPc();
    pc_++;
    DoCmp(x_, tmp_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_idx() {
    tmp2_ = ReadPc();
    pc_++;
    Read(tmp2_);
    tmp2_ += x_;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpx_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(x_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inc_c_zpg() {
    tmp_ = ReadPc();
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_++;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inx_imp() {
    ReadPc();
    x_++;
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_imm() {
    tmp_ = ReadPc();
    pc_++;
    DoSbcC(tmp_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_nop_imp() {
    ReadPc();
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_cpx_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoCmp(x_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inc_c_aba() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_++;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_beq_rel() {
    tmp_ = ReadPc();
    pc_++;
    if(p_ & kFlagZ) {
        ReadPc();
        if(PageChanging(pc_, std::int8_t(tmp_))) {
            ReadArg(SetL(pc_, pc_+std::int8_t(tmp_)));
        }
        pc_ += std::int8_t(tmp_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_idy() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp2_ = Read(tmp_+y_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_zpi() {
    tmp2_ = ReadPc();
    pc_++;
    tmp_ = Read(tmp2_ & 0xff);
    tmp_ = SetH(tmp_, Read((tmp2_+1) & 0xff));
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp2_ = Read(std::uint8_t(tmp_+x_));
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inc_c_zpx() {
    tmp_ = ReadPc();
    pc_++;
    Read(tmp_);
    tmp_ = std::uint8_t(tmp_+x_);
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_++;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sed_imp() {
    ReadPc();
    p_ |= kFlagD;
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_aby() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, y_)) {
        Read(SetL(tmp_, tmp_+y_));
    }
    tmp_ += y_;
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_plx_imp() {
    ReadPc();
    Read(sp_);
    IncSp();
    x_ = Read(sp_);
    SetNz(x_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_sbc_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    if(PageChanging(tmp_, x_)) {
        Read(SetL(tmp_, tmp_+x_));
    }
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    DoSbcC(tmp2_);
    if(p_ & kFlagD) {
        ReadPc();
        SetNz(a_);
    }
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_inc_c_abx() {
    tmp_ = ReadPc();
    pc_++;
    tmp_ = SetH(tmp_, ReadPc());
    pc_++;
    Read(SetL(tmp_, tmp_+x_));
    tmp_ += x_;
    tmp2_ = Read(tmp_);
    Read(tmp_);
    tmp2_++;
    SetNz(tmp2_);
    Write(tmp_, tmp2_);
    Prefetch();
}

void MameDerivedR65c02Adapter::Op_wai_imp() {
    ReadPc();
    ReadPc();
    // The original loops eating cycles until an interrupt is pending; Execute() does that wait.
    waiting_ = true;
}

void MameDerivedR65c02Adapter::Op_stp_imp() {
    stopped_ = true;
}

void MameDerivedR65c02Adapter::Op_reset() {
    ReadArg(0xffff);
    ReadPc();
    Read(sp_);
    DecSp();
    Read(sp_);
    DecSp();
    Read(sp_);
    DecSp();
    p_ = (p_ | kFlagI) & ~kFlagD;
    pc_ = ReadArg(0xfffc);
    pc_ = SetH(pc_, ReadArg(0xfffd));
    Prefetch();
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif

const MameDerivedR65c02Adapter::OpFn MameDerivedR65c02Adapter::kOpTable[256] = {
    &MameDerivedR65c02Adapter::Op_brk_c_imp,  // 00
    &MameDerivedR65c02Adapter::Op_ora_idx,  // 01
    &MameDerivedR65c02Adapter::Op_nop_imm,  // 02
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 03
    &MameDerivedR65c02Adapter::Op_tsb_zpg,  // 04
    &MameDerivedR65c02Adapter::Op_ora_zpg,  // 05
    &MameDerivedR65c02Adapter::Op_asl_c_zpg,  // 06
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 07
    &MameDerivedR65c02Adapter::Op_php_imp,  // 08
    &MameDerivedR65c02Adapter::Op_ora_imm,  // 09
    &MameDerivedR65c02Adapter::Op_asl_acc,  // 0A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 0B
    &MameDerivedR65c02Adapter::Op_tsb_aba,  // 0C
    &MameDerivedR65c02Adapter::Op_ora_aba,  // 0D
    &MameDerivedR65c02Adapter::Op_asl_c_aba,  // 0E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 0F
    &MameDerivedR65c02Adapter::Op_bpl_rel,  // 10
    &MameDerivedR65c02Adapter::Op_ora_idy,  // 11
    &MameDerivedR65c02Adapter::Op_ora_zpi,  // 12
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 13
    &MameDerivedR65c02Adapter::Op_trb_zpg,  // 14
    &MameDerivedR65c02Adapter::Op_ora_zpx,  // 15
    &MameDerivedR65c02Adapter::Op_asl_c_zpx,  // 16
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 17
    &MameDerivedR65c02Adapter::Op_clc_imp,  // 18
    &MameDerivedR65c02Adapter::Op_ora_aby,  // 19
    &MameDerivedR65c02Adapter::Op_inc_acc,  // 1A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 1B
    &MameDerivedR65c02Adapter::Op_trb_aba,  // 1C
    &MameDerivedR65c02Adapter::Op_ora_abx,  // 1D
    &MameDerivedR65c02Adapter::Op_asl_c_abx,  // 1E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 1F
    &MameDerivedR65c02Adapter::Op_jsr_adr,  // 20
    &MameDerivedR65c02Adapter::Op_and_idx,  // 21
    &MameDerivedR65c02Adapter::Op_nop_imm,  // 22
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 23
    &MameDerivedR65c02Adapter::Op_bit_zpg,  // 24
    &MameDerivedR65c02Adapter::Op_and_zpg,  // 25
    &MameDerivedR65c02Adapter::Op_rol_c_zpg,  // 26
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 27
    &MameDerivedR65c02Adapter::Op_plp_imp,  // 28
    &MameDerivedR65c02Adapter::Op_and_imm,  // 29
    &MameDerivedR65c02Adapter::Op_rol_acc,  // 2A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 2B
    &MameDerivedR65c02Adapter::Op_bit_aba,  // 2C
    &MameDerivedR65c02Adapter::Op_and_aba,  // 2D
    &MameDerivedR65c02Adapter::Op_rol_c_aba,  // 2E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 2F
    &MameDerivedR65c02Adapter::Op_bmi_rel,  // 30
    &MameDerivedR65c02Adapter::Op_and_idy,  // 31
    &MameDerivedR65c02Adapter::Op_and_zpi,  // 32
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 33
    &MameDerivedR65c02Adapter::Op_bit_zpx,  // 34
    &MameDerivedR65c02Adapter::Op_and_zpx,  // 35
    &MameDerivedR65c02Adapter::Op_rol_c_zpx,  // 36
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 37
    &MameDerivedR65c02Adapter::Op_sec_imp,  // 38
    &MameDerivedR65c02Adapter::Op_and_aby,  // 39
    &MameDerivedR65c02Adapter::Op_dec_acc,  // 3A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 3B
    &MameDerivedR65c02Adapter::Op_bit_abx,  // 3C
    &MameDerivedR65c02Adapter::Op_and_abx,  // 3D
    &MameDerivedR65c02Adapter::Op_rol_c_abx,  // 3E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 3F
    &MameDerivedR65c02Adapter::Op_rti_imp,  // 40
    &MameDerivedR65c02Adapter::Op_eor_idx,  // 41
    &MameDerivedR65c02Adapter::Op_nop_imm,  // 42
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 43
    &MameDerivedR65c02Adapter::Op_nop_zpg,  // 44
    &MameDerivedR65c02Adapter::Op_eor_zpg,  // 45
    &MameDerivedR65c02Adapter::Op_lsr_c_zpg,  // 46
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 47
    &MameDerivedR65c02Adapter::Op_pha_imp,  // 48
    &MameDerivedR65c02Adapter::Op_eor_imm,  // 49
    &MameDerivedR65c02Adapter::Op_lsr_acc,  // 4A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 4B
    &MameDerivedR65c02Adapter::Op_jmp_adr,  // 4C
    &MameDerivedR65c02Adapter::Op_eor_aba,  // 4D
    &MameDerivedR65c02Adapter::Op_lsr_c_aba,  // 4E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 4F
    &MameDerivedR65c02Adapter::Op_bvc_rel,  // 50
    &MameDerivedR65c02Adapter::Op_eor_idy,  // 51
    &MameDerivedR65c02Adapter::Op_eor_zpi,  // 52
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 53
    &MameDerivedR65c02Adapter::Op_nop_zpx,  // 54
    &MameDerivedR65c02Adapter::Op_eor_zpx,  // 55
    &MameDerivedR65c02Adapter::Op_lsr_c_zpx,  // 56
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 57
    &MameDerivedR65c02Adapter::Op_cli_imp,  // 58
    &MameDerivedR65c02Adapter::Op_eor_aby,  // 59
    &MameDerivedR65c02Adapter::Op_phy_imp,  // 5A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 5B
    &MameDerivedR65c02Adapter::Op_nop_c_aba,  // 5C
    &MameDerivedR65c02Adapter::Op_eor_abx,  // 5D
    &MameDerivedR65c02Adapter::Op_lsr_c_abx,  // 5E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 5F
    &MameDerivedR65c02Adapter::Op_rts_imp,  // 60
    &MameDerivedR65c02Adapter::Op_adc_c_idx,  // 61
    &MameDerivedR65c02Adapter::Op_nop_imm,  // 62
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 63
    &MameDerivedR65c02Adapter::Op_stz_zpg,  // 64
    &MameDerivedR65c02Adapter::Op_adc_c_zpg,  // 65
    &MameDerivedR65c02Adapter::Op_ror_c_zpg,  // 66
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 67
    &MameDerivedR65c02Adapter::Op_pla_imp,  // 68
    &MameDerivedR65c02Adapter::Op_adc_c_imm,  // 69
    &MameDerivedR65c02Adapter::Op_ror_acc,  // 6A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 6B
    &MameDerivedR65c02Adapter::Op_jmp_c_ind,  // 6C
    &MameDerivedR65c02Adapter::Op_adc_c_aba,  // 6D
    &MameDerivedR65c02Adapter::Op_ror_c_aba,  // 6E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 6F
    &MameDerivedR65c02Adapter::Op_bvs_rel,  // 70
    &MameDerivedR65c02Adapter::Op_adc_c_idy,  // 71
    &MameDerivedR65c02Adapter::Op_adc_c_zpi,  // 72
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 73
    &MameDerivedR65c02Adapter::Op_stz_zpx,  // 74
    &MameDerivedR65c02Adapter::Op_adc_c_zpx,  // 75
    &MameDerivedR65c02Adapter::Op_ror_c_zpx,  // 76
    &MameDerivedR65c02Adapter::Op_rmb_bzp,  // 77
    &MameDerivedR65c02Adapter::Op_sei_imp,  // 78
    &MameDerivedR65c02Adapter::Op_adc_c_aby,  // 79
    &MameDerivedR65c02Adapter::Op_ply_imp,  // 7A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 7B
    &MameDerivedR65c02Adapter::Op_jmp_iax,  // 7C
    &MameDerivedR65c02Adapter::Op_adc_c_abx,  // 7D
    &MameDerivedR65c02Adapter::Op_ror_c_abx,  // 7E
    &MameDerivedR65c02Adapter::Op_bbr_zpb,  // 7F
    &MameDerivedR65c02Adapter::Op_bra_rel,  // 80
    &MameDerivedR65c02Adapter::Op_sta_idx,  // 81
    &MameDerivedR65c02Adapter::Op_nop_imm,  // 82
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 83
    &MameDerivedR65c02Adapter::Op_sty_zpg,  // 84
    &MameDerivedR65c02Adapter::Op_sta_zpg,  // 85
    &MameDerivedR65c02Adapter::Op_stx_zpg,  // 86
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // 87
    &MameDerivedR65c02Adapter::Op_dey_imp,  // 88
    &MameDerivedR65c02Adapter::Op_bit_imm,  // 89
    &MameDerivedR65c02Adapter::Op_txa_imp,  // 8A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 8B
    &MameDerivedR65c02Adapter::Op_sty_aba,  // 8C
    &MameDerivedR65c02Adapter::Op_sta_aba,  // 8D
    &MameDerivedR65c02Adapter::Op_stx_aba,  // 8E
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // 8F
    &MameDerivedR65c02Adapter::Op_bcc_rel,  // 90
    &MameDerivedR65c02Adapter::Op_sta_idy,  // 91
    &MameDerivedR65c02Adapter::Op_sta_zpi,  // 92
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 93
    &MameDerivedR65c02Adapter::Op_sty_zpx,  // 94
    &MameDerivedR65c02Adapter::Op_sta_zpx,  // 95
    &MameDerivedR65c02Adapter::Op_stx_zpy,  // 96
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // 97
    &MameDerivedR65c02Adapter::Op_tya_imp,  // 98
    &MameDerivedR65c02Adapter::Op_sta_aby,  // 99
    &MameDerivedR65c02Adapter::Op_txs_imp,  // 9A
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // 9B
    &MameDerivedR65c02Adapter::Op_stz_aba,  // 9C
    &MameDerivedR65c02Adapter::Op_sta_abx,  // 9D
    &MameDerivedR65c02Adapter::Op_stz_abx,  // 9E
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // 9F
    &MameDerivedR65c02Adapter::Op_ldy_imm,  // A0
    &MameDerivedR65c02Adapter::Op_lda_idx,  // A1
    &MameDerivedR65c02Adapter::Op_ldx_imm,  // A2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // A3
    &MameDerivedR65c02Adapter::Op_ldy_zpg,  // A4
    &MameDerivedR65c02Adapter::Op_lda_zpg,  // A5
    &MameDerivedR65c02Adapter::Op_ldx_zpg,  // A6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // A7
    &MameDerivedR65c02Adapter::Op_tay_imp,  // A8
    &MameDerivedR65c02Adapter::Op_lda_imm,  // A9
    &MameDerivedR65c02Adapter::Op_tax_imp,  // AA
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // AB
    &MameDerivedR65c02Adapter::Op_ldy_aba,  // AC
    &MameDerivedR65c02Adapter::Op_lda_aba,  // AD
    &MameDerivedR65c02Adapter::Op_ldx_aba,  // AE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // AF
    &MameDerivedR65c02Adapter::Op_bcs_rel,  // B0
    &MameDerivedR65c02Adapter::Op_lda_idy,  // B1
    &MameDerivedR65c02Adapter::Op_lda_zpi,  // B2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // B3
    &MameDerivedR65c02Adapter::Op_ldy_zpx,  // B4
    &MameDerivedR65c02Adapter::Op_lda_zpx,  // B5
    &MameDerivedR65c02Adapter::Op_ldx_zpy,  // B6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // B7
    &MameDerivedR65c02Adapter::Op_clv_imp,  // B8
    &MameDerivedR65c02Adapter::Op_lda_aby,  // B9
    &MameDerivedR65c02Adapter::Op_tsx_imp,  // BA
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // BB
    &MameDerivedR65c02Adapter::Op_ldy_abx,  // BC
    &MameDerivedR65c02Adapter::Op_lda_abx,  // BD
    &MameDerivedR65c02Adapter::Op_ldx_aby,  // BE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // BF
    &MameDerivedR65c02Adapter::Op_cpy_imm,  // C0
    &MameDerivedR65c02Adapter::Op_cmp_idx,  // C1
    &MameDerivedR65c02Adapter::Op_nop_imm,  // C2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // C3
    &MameDerivedR65c02Adapter::Op_cpy_zpg,  // C4
    &MameDerivedR65c02Adapter::Op_cmp_zpg,  // C5
    &MameDerivedR65c02Adapter::Op_dec_c_zpg,  // C6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // C7
    &MameDerivedR65c02Adapter::Op_iny_imp,  // C8
    &MameDerivedR65c02Adapter::Op_cmp_imm,  // C9
    &MameDerivedR65c02Adapter::Op_dex_imp,  // CA
    &MameDerivedR65c02Adapter::Op_wai_imp,  // CB
    &MameDerivedR65c02Adapter::Op_cpy_aba,  // CC
    &MameDerivedR65c02Adapter::Op_cmp_aba,  // CD
    &MameDerivedR65c02Adapter::Op_dec_c_aba,  // CE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // CF
    &MameDerivedR65c02Adapter::Op_bne_rel,  // D0
    &MameDerivedR65c02Adapter::Op_cmp_idy,  // D1
    &MameDerivedR65c02Adapter::Op_cmp_zpi,  // D2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // D3
    &MameDerivedR65c02Adapter::Op_nop_zpx,  // D4
    &MameDerivedR65c02Adapter::Op_cmp_zpx,  // D5
    &MameDerivedR65c02Adapter::Op_dec_c_zpx,  // D6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // D7
    &MameDerivedR65c02Adapter::Op_cld_imp,  // D8
    &MameDerivedR65c02Adapter::Op_cmp_aby,  // D9
    &MameDerivedR65c02Adapter::Op_phx_imp,  // DA
    &MameDerivedR65c02Adapter::Op_stp_imp,  // DB
    &MameDerivedR65c02Adapter::Op_nop_c_abx,  // DC
    &MameDerivedR65c02Adapter::Op_cmp_abx,  // DD
    &MameDerivedR65c02Adapter::Op_dec_c_abx,  // DE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // DF
    &MameDerivedR65c02Adapter::Op_cpx_imm,  // E0
    &MameDerivedR65c02Adapter::Op_sbc_c_idx,  // E1
    &MameDerivedR65c02Adapter::Op_nop_imm,  // E2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // E3
    &MameDerivedR65c02Adapter::Op_cpx_zpg,  // E4
    &MameDerivedR65c02Adapter::Op_sbc_c_zpg,  // E5
    &MameDerivedR65c02Adapter::Op_inc_c_zpg,  // E6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // E7
    &MameDerivedR65c02Adapter::Op_inx_imp,  // E8
    &MameDerivedR65c02Adapter::Op_sbc_c_imm,  // E9
    &MameDerivedR65c02Adapter::Op_nop_imp,  // EA
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // EB
    &MameDerivedR65c02Adapter::Op_cpx_aba,  // EC
    &MameDerivedR65c02Adapter::Op_sbc_c_aba,  // ED
    &MameDerivedR65c02Adapter::Op_inc_c_aba,  // EE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // EF
    &MameDerivedR65c02Adapter::Op_beq_rel,  // F0
    &MameDerivedR65c02Adapter::Op_sbc_c_idy,  // F1
    &MameDerivedR65c02Adapter::Op_sbc_c_zpi,  // F2
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // F3
    &MameDerivedR65c02Adapter::Op_nop_zpx,  // F4
    &MameDerivedR65c02Adapter::Op_sbc_c_zpx,  // F5
    &MameDerivedR65c02Adapter::Op_inc_c_zpx,  // F6
    &MameDerivedR65c02Adapter::Op_smb_bzp,  // F7
    &MameDerivedR65c02Adapter::Op_sed_imp,  // F8
    &MameDerivedR65c02Adapter::Op_sbc_c_aby,  // F9
    &MameDerivedR65c02Adapter::Op_plx_imp,  // FA
    &MameDerivedR65c02Adapter::Op_nop_c_imp,  // FB
    &MameDerivedR65c02Adapter::Op_nop_c_abx,  // FC
    &MameDerivedR65c02Adapter::Op_sbc_c_abx,  // FD
    &MameDerivedR65c02Adapter::Op_inc_c_abx,  // FE
    &MameDerivedR65c02Adapter::Op_bbs_zpb,  // FF
};
