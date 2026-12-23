// disasm <file>: disassemble NWO bytecode, NWO64 native programs,
// ELF64 files or raw x86-64 machine code.
//
// Compile (in this folder): holyc Disasm.HC -o bin/Disasm.nwo

#include "disasm/out.HC"
#include "disasm/nwob.HC"
#include "disasm/x86.HC"

// ELF64: list the first executable loadable segment
U0 ElfListing(I64 size)
{
    I64 table = U32At(32);
    I64 entry = FByte(54) + FByte(55) * 256;
    I64 count = FByte(56) + FByte(57) * 256;
    I64 i = 0;
    I64 at;
    while (i < count)
    {
        at = table + i * entry;
        if (U32At(at) == 1 && (FByte(at + 4) & 1) != 0)
        {
            Print("ELF64, code segment of %d bytes", U32At(at + 32));
            EndLine();
            X86Listing(U32At(at + 8), U32At(at + 32));
            return;
        }
        i = i + 1;
    }
    Print("ELF64 without an executable segment\n");
}

U0 main()
{
    I64 size;
    Lines = 0;
    Quit = 0;
    if (ArgCount() < 1)
    {
        Print("Usage: disasm <file>\n");
        return;
    }
    size = FOpen(ArgStr(0));
    if (size < 0)
    {
        Print("disasm: no such file: %s\n", ArgStr(0));
        return;
    }
    if (size == 0)
    {
        Print("disasm: empty file\n");
        return;
    }
    if (FByte(0) == 'N' && FByte(1) == 'W' && FByte(2) == 'O' && FByte(3) == 'B')
        NwobListing(size);
    else if (FByte(0) == 'N' && FByte(1) == 'W' && FByte(2) == 'O' && FByte(3) == '6')
    {
        Print("NWO64 native x86-64, code %d bytes", U32At(40));
        EndLine();
        X86Listing(U32At(32), U32At(40));
    }
    else if (FByte(0) == 0x7F && FByte(1) == 'E' && FByte(2) == 'L' && FByte(3) == 'F')
        ElfListing(size);
    else
    {
        Print("raw x86-64 code, %d bytes", size);
        EndLine();
        X86Listing(0, size);
    }
}
main;
