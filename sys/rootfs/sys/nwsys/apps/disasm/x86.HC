// disasm: the common subset of x86-64. Unknown bytes are printed as "db".

I64 At;         // next byte to decode
I64 Base;       // file offset of the first code byte
I64 Rex;
I64 Wide;       // operand size: 8, 16, 32 or 64
I64 ModReg;     // reg field of the last ModRM
I64 ModMod;
I64 ModRm;
I64 ModBase;    // memory operand: base register, -1 none, 16 rip
I64 ModIndex;
I64 ModScale;
I64 ModDisp;

I64 Next()
{
    I64 b = FByte(At);
    At = At + 1;
    return b;
}

I64 Imm8()
{
    I64 v = Next();
    if (v > 127)
        v = v - 256;
    return v;
}

I64 Imm32()
{
    I64 v = U32At(At);     // VM integers are 32-bit: the sign is already there
    At = At + 4;
    return v;
}

U0 LowName(I64 r)
{
    if (r == 0) Print("ax");
    else if (r == 1) Print("cx");
    else if (r == 2) Print("dx");
    else if (r == 3) Print("bx");
    else if (r == 4) Print("sp");
    else if (r == 5) Print("bp");
    else if (r == 6) Print("si");
    else Print("di");
}

U0 Reg(I64 r, I64 bits)
{
    if (r >= 8)
    {
        Print("r%d", r);
        if (bits == 32) Print("d");
        if (bits == 16) Print("w");
        if (bits == 8) Print("b");
        return;
    }
    if (bits == 8)
    {
        if (r == 0) Print("al");
        else if (r == 1) Print("cl");
        else if (r == 2) Print("dl");
        else if (r == 3) Print("bl");
        else if (Rex == 0)
        {
            if (r == 4) Print("ah");
            else if (r == 5) Print("ch");
            else if (r == 6) Print("dh");
            else Print("bh");
        }
        else
        {
            LowName(r);
            Print("l");
        }
        return;
    }
    if (bits == 64) Print("r");
    if (bits == 32) Print("e");
    LowName(r);
}

U0 Signed(I64 v)
{
    if (v < 0)
    {
        Print("-");
        HexNum(-v);
    }
    else
        HexNum(v);
}

// read ModRM, SIB and displacement
U0 ModRM()
{
    I64 m = Next();
    I64 sib;
    ModMod = m >> 6;
    ModReg = ((m >> 3) & 7) + (Rex & 4) * 2;
    ModRm = (m & 7) + (Rex & 1) * 8;
    ModBase = ModRm;
    ModIndex = -1;
    ModScale = 1;
    ModDisp = 0;
    if (ModMod == 3)
        return;
    if ((m & 7) == 4)
    {
        sib = Next();
        ModScale = 1 << (sib >> 6);
        ModIndex = ((sib >> 3) & 7) + (Rex & 2) * 4;
        if (ModIndex == 4)
            ModIndex = -1;
        ModBase = (sib & 7) + (Rex & 1) * 8;
        if ((sib & 7) == 5 && ModMod == 0)
        {
            ModBase = -1;
            ModDisp = Imm32();
        }
    }
    else if ((m & 7) == 5 && ModMod == 0)
    {
        ModBase = 16;
        ModDisp = Imm32();
    }
    if (ModMod == 1)
        ModDisp = Imm8();
    if (ModMod == 2)
        ModDisp = Imm32();
}

// the r/m operand
U0 Rm(I64 bits)
{
    I64 some = 0;
    if (ModMod == 3)
    {
        Reg(ModRm, bits);
        return;
    }
    if (bits == 8) Print("byte ");
    if (bits == 16) Print("word ");
    Print("[");
    if (ModBase == 16)
    {
        Print("rip");
        some = 1;
    }
    else if (ModBase >= 0)
    {
        Reg(ModBase, 64);
        some = 1;
    }
    if (ModIndex >= 0)
    {
        if (some == 1) Print("+");
        Reg(ModIndex, 64);
        if (ModScale > 1) Print("*%d", ModScale);
        some = 1;
    }
    if (some == 0)
        HexNum(ModDisp);
    else if (ModDisp > 0)
    {
        Print("+");
        HexNum(ModDisp);
    }
    else if (ModDisp < 0)
    {
        Print("-");
        HexNum(-ModDisp);
    }
    Print("]");
}

U0 AluName(I64 n)
{
    if (n == 0) Print("add ");
    else if (n == 1) Print("or ");
    else if (n == 2) Print("adc ");
    else if (n == 3) Print("sbb ");
    else if (n == 4) Print("and ");
    else if (n == 5) Print("sub ");
    else if (n == 6) Print("xor ");
    else Print("cmp ");
}

U0 ShiftName(I64 n)
{
    if (n == 0) Print("rol ");
    else if (n == 1) Print("ror ");
    else if (n == 4) Print("shl ");
    else if (n == 5) Print("shr ");
    else if (n == 7) Print("sar ");
    else Print("rcl ");
}

U0 CondName(I64 c)
{
    if (c == 0) Print("o ");
    else if (c == 1) Print("no ");
    else if (c == 2) Print("b ");
    else if (c == 3) Print("ae ");
    else if (c == 4) Print("e ");
    else if (c == 5) Print("ne ");
    else if (c == 6) Print("be ");
    else if (c == 7) Print("a ");
    else if (c == 8) Print("s ");
    else if (c == 9) Print("ns ");
    else if (c == 10) Print("p ");
    else if (c == 11) Print("np ");
    else if (c == 12) Print("l ");
    else if (c == 13) Print("ge ");
    else if (c == 14) Print("le ");
    else Print("g ");
}

U0 Target(I64 rel)
{
    Signed(At - Base + rel);
}

U0 RmReg(I64 bits)
{
    ModRM();
    Rm(bits);
    Print(", ");
    Reg(ModReg, bits);
}

U0 RegRm(I64 bits)
{
    ModRM();
    Reg(ModReg, bits);
    Print(", ");
    Rm(bits);
}

// two-byte opcodes (0F xx); returns 0 if unknown
I64 TwoByte()
{
    I64 op = Next();
    I64 rel;
    if (op == 0x05) Print("syscall");
    else if (op == 0x0B) Print("ud2");
    else if (op == 0x31) Print("rdtsc");
    else if (op == 0xA2) Print("cpuid");
    else if (op == 0x30) Print("wrmsr");
    else if (op == 0x32) Print("rdmsr");
    else if (op >= 0x80 && op <= 0x8F)
    {
        rel = Imm32();
        Print("j");
        CondName(op & 15);
        Target(rel);
    }
    else if (op >= 0x90 && op <= 0x9F)
    {
        ModRM();
        Print("set");
        CondName(op & 15);
        Rm(8);
    }
    else if (op >= 0x40 && op <= 0x4F)
    {
        Print("cmov");
        CondName(op & 15);
        RegRm(Wide);
    }
    else if (op == 0xAF)
    {
        Print("imul ");
        RegRm(Wide);
    }
    else if (op == 0xB6 || op == 0xB7 || op == 0xBE || op == 0xBF)
    {
        ModRM();
        if (op >= 0xBE) Print("movsx ");
        else Print("movzx ");
        Reg(ModReg, Wide);
        Print(", ");
        if ((op & 1) == 0) Rm(8);
        else Rm(16);
    }
    else if (op == 0x1F)
    {
        ModRM();
        Print("nop");
    }
    else
        return 0;
    return 1;
}

// decode one instruction at At; returns 0 if unknown
I64 Decode()
{
    I64 op;
    I64 n;
    I64 v;
    Rex = 0;
    Wide = 32;
    op = Next();
    while (op == 0x66 || op == 0xF3 || op == 0xF2 || op == 0xF0 ||
           op == 0x2E || op == 0x3E || op == 0x64 || op == 0x65)
    {
        if (op == 0x66) Wide = 16;
        if (op == 0xF3) Print("rep ");
        if (op == 0xF0) Print("lock ");
        if (op == 0x64) Print("fs ");
        if (op == 0x65) Print("gs ");
        op = Next();
    }
    if (op >= 0x40 && op <= 0x4F)
    {
        Rex = op;
        if ((Rex & 8) != 0) Wide = 64;
        op = Next();
    }

    if (op < 0x40 && (op & 7) < 6)
    {
        AluName(op >> 3);
        n = op & 7;
        if (n == 0) RmReg(8);
        else if (n == 1) RmReg(Wide);
        else if (n == 2) RegRm(8);
        else if (n == 3) RegRm(Wide);
        else if (n == 4)
        {
            Print("al, ");
            Signed(Imm8());
        }
        else
        {
            Reg(0, Wide);
            Print(", ");
            Signed(Imm32());
        }
    }
    else if (op == 0x0F) return TwoByte();
    else if (op >= 0x50 && op <= 0x57)
    {
        Print("push ");
        Reg(op - 0x50 + (Rex & 1) * 8, 64);
    }
    else if (op >= 0x58 && op <= 0x5F)
    {
        Print("pop ");
        Reg(op - 0x58 + (Rex & 1) * 8, 64);
    }
    else if (op == 0x63)
    {
        ModRM();
        Print("movsxd ");
        Reg(ModReg, 64);
        Print(", ");
        Rm(32);
    }
    else if (op == 0x68)
    {
        Print("push ");
        Signed(Imm32());
    }
    else if (op == 0x6A)
    {
        Print("push ");
        Signed(Imm8());
    }
    else if (op == 0x69 || op == 0x6B)
    {
        Print("imul ");
        RegRm(Wide);
        Print(", ");
        if (op == 0x6B) Signed(Imm8());
        else Signed(Imm32());
    }
    else if (op >= 0x70 && op <= 0x7F)
    {
        v = Imm8();
        Print("j");
        CondName(op & 15);
        Target(v);
    }
    else if (op == 0x80 || op == 0x81 || op == 0x83)
    {
        ModRM();
        AluName(ModReg & 7);
        if (op == 0x80) Rm(8);
        else Rm(Wide);
        Print(", ");
        if (op == 0x81) Signed(Imm32());
        else Signed(Imm8());
    }
    else if (op == 0x84) { Print("test "); RmReg(8); }
    else if (op == 0x85) { Print("test "); RmReg(Wide); }
    else if (op == 0x86) { Print("xchg "); RmReg(8); }
    else if (op == 0x87) { Print("xchg "); RmReg(Wide); }
    else if (op == 0x88) { Print("mov "); RmReg(8); }
    else if (op == 0x89) { Print("mov "); RmReg(Wide); }
    else if (op == 0x8A) { Print("mov "); RegRm(8); }
    else if (op == 0x8B) { Print("mov "); RegRm(Wide); }
    else if (op == 0x8D) { Print("lea "); RegRm(Wide); }
    else if (op == 0x90) Print("nop");
    else if (op == 0x99)
    {
        if (Wide == 64) Print("cqo");
        else Print("cdq");
    }
    else if (op == 0x9C) Print("pushf");
    else if (op == 0x9D) Print("popf");
    else if (op == 0xA4) Print("movsb");
    else if (op == 0xA5) Print("movs");
    else if (op == 0xAA) Print("stosb");
    else if (op == 0xAB) Print("stos");
    else if (op >= 0xB0 && op <= 0xB7)
    {
        Print("mov ");
        Reg(op - 0xB0 + (Rex & 1) * 8, 8);
        Print(", ");
        HexNum(Next());
    }
    else if (op >= 0xB8 && op <= 0xBF)
    {
        Print("mov ");
        Reg(op - 0xB8 + (Rex & 1) * 8, Wide);
        Print(", ");
        if (Wide == 64)
        {
            v = U32At(At + 4);
            n = U32At(At);
            At = At + 8;
            if (v != 0)
            {
                HexNum(v);
                Hex8(n);
            }
            else
                HexNum(n);
        }
        else
            HexNum(Imm32());
    }
    else if (op == 0xC0 || op == 0xC1 || op == 0xD1 || op == 0xD3)
    {
        ModRM();
        ShiftName(ModReg & 7);
        if (op == 0xC0) Rm(8);
        else Rm(Wide);
        if (op == 0xD1) Print(", 1");
        else if (op == 0xD3) Print(", cl");
        else Print(", %d", Next());
    }
    else if (op == 0xC3) Print("ret");
    else if (op == 0xC6)
    {
        ModRM();
        Print("mov ");
        Rm(8);
        Print(", ");
        HexNum(Next());
    }
    else if (op == 0xC7)
    {
        ModRM();
        Print("mov ");
        Rm(Wide);
        Print(", ");
        Signed(Imm32());
    }
    else if (op == 0xC9) Print("leave");
    else if (op == 0xCC) Print("int3");
    else if (op == 0xCD)
    {
        Print("int ");
        HexNum(Next());
    }
    else if (op == 0xCF) Print("iret");
    else if (op == 0xE4 || op == 0xE5)
    {
        Print("in eax, ");
        HexNum(Next());
    }
    else if (op == 0xE6 || op == 0xE7)
    {
        Print("out ");
        HexNum(Next());
        Print(", eax");
    }
    else if (op == 0xE8)
    {
        v = Imm32();
        Print("call ");
        Target(v);
    }
    else if (op == 0xE9)
    {
        v = Imm32();
        Print("jmp ");
        Target(v);
    }
    else if (op == 0xEB)
    {
        v = Imm8();
        Print("jmp ");
        Target(v);
    }
    else if (op == 0xEC || op == 0xED) Print("in eax, dx");
    else if (op == 0xEE || op == 0xEF) Print("out dx, eax");
    else if (op == 0xF4) Print("hlt");
    else if (op == 0xF6 || op == 0xF7)
    {
        ModRM();
        n = ModReg & 7;
        if (n == 0) Print("test ");
        else if (n == 2) Print("not ");
        else if (n == 3) Print("neg ");
        else if (n == 4) Print("mul ");
        else if (n == 5) Print("imul ");
        else if (n == 6) Print("div ");
        else Print("idiv ");
        if (op == 0xF6) Rm(8);
        else Rm(Wide);
        if (n == 0)
        {
            Print(", ");
            if (op == 0xF6) HexNum(Next());
            else Signed(Imm32());
        }
    }
    else if (op == 0xFA) Print("cli");
    else if (op == 0xFB) Print("sti");
    else if (op == 0xFC) Print("cld");
    else if (op == 0xFF || op == 0xFE)
    {
        ModRM();
        n = ModReg & 7;
        if (n == 0) Print("inc ");
        else if (n == 1) Print("dec ");
        else if (n == 2) Print("call ");
        else if (n == 4) Print("jmp ");
        else Print("push ");
        if (op == 0xFE) Rm(8);
        else if (n >= 2) Rm(64);
        else Rm(Wide);
    }
    else
        return 0;
    return 1;
}

U0 X86Listing(I64 start, I64 length)
{
    I64 from;
    I64 i;
    I64 end = start + length;
    Base = start;
    At = start;
    while (At < end)
    {
        if (Quit == 1)
            return;
        from = At;
        Hex8(from - Base);
        Print("  ");
        if (Decode() == 0)
        {
            At = from + 1;
            Print("db ");
            HexNum(FByte(from));
        }
        Print("    ; ");
        i = from;
        while (i < At && i < from + 8)
        {
            Hex2(FByte(i));
            i = i + 1;
        }
        EndLine();
    }
}
