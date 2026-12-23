// disasm: hex printing and the pager

I64 Lines;
I64 Quit;

U0 Digit(I64 d)
{
    if (d < 10) Print("%d", d);
    else if (d == 10) Print("A");
    else if (d == 11) Print("B");
    else if (d == 12) Print("C");
    else if (d == 13) Print("D");
    else if (d == 14) Print("E");
    else Print("F");
}

U0 Hex2(I64 v)
{
    Digit((v >> 4) & 15);
    Digit(v & 15);
}

U0 Hex8(I64 v)
{
    Hex2(v >> 24);
    Hex2(v >> 16);
    Hex2(v >> 8);
    Hex2(v);
}

U0 HexNum(I64 v)
{
    I64 shift = 28;
    Print("0x");
    while (shift > 0)
    {
        if (((v >> shift) & 15) != 0)
            break;
        shift = shift - 4;
    }
    while (shift >= 0)
    {
        Digit((v >> shift) & 15);
        shift = shift - 4;
    }
}

// end of a listing line; stops every screenful
U0 EndLine()
{
    I64 k;
    Print("\n");
    Lines = Lines + 1;
    if (Lines >= 20)
    {
        Print("-- Enter: more, q: quit --\n");
        k = GetKey();
        if (k == 'q') Quit = 1;
        if (k == 'Q') Quit = 1;
        if (k == 255) Quit = 1;
        Lines = 0;
    }
}

// little-endian values from the opened file
I64 U32At(I64 at)
{
    return FByte(at) | (FByte(at + 1) << 8) | (FByte(at + 2) << 16) | (FByte(at + 3) << 24);
}
