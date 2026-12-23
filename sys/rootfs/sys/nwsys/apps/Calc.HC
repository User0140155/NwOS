// Calculator with buttons (integers). Keyboard works too: 0-9 + - * / = c, Esc.

I64 Acc;
I64 Cur;
I64 Op;
I64 Typed;
I64 Error;
I64 Changed;

U0 Press(I64 d)
{
    if (Typed == 0)
        Cur = 0;
    if (Cur < 100000000000)
        Cur = Cur * 10 + d;
    Typed = 1;
    Changed = 1;
}

U0 Apply()
{
    if (Op == '+') Cur = Acc + Cur;
    if (Op == '-') Cur = Acc - Cur;
    if (Op == '*') Cur = Acc * Cur;
    if (Op == '/')
    {
        if (Cur == 0)
            Error = 1;
        else
            Cur = Acc / Cur;
    }
    Op = 0;
}

U0 Operator(I64 o)
{
    if (Op != 0 && Typed == 1)
        Apply();
    Acc = Cur;
    Op = o;
    Typed = 0;
    Changed = 1;
}

U0 Equals()
{
    if (Op != 0)
        Apply();
    Typed = 0;
    Changed = 1;
}

U0 ClearAll()
{
    Acc = 0;
    Cur = 0;
    Op = 0;
    Typed = 0;
    Error = 0;
    Changed = 1;
}

U0 B0() { Press(0); }
U0 B1() { Press(1); }
U0 B2() { Press(2); }
U0 B3() { Press(3); }
U0 B4() { Press(4); }
U0 B5() { Press(5); }
U0 B6() { Press(6); }
U0 B7() { Press(7); }
U0 B8() { Press(8); }
U0 B9() { Press(9); }
U0 BAdd() { Operator('+'); }
U0 BSub() { Operator('-'); }
U0 BMul() { Operator('*'); }
U0 BDiv() { Operator('/'); }

U0 Buttons(I64 x, I64 y)
{
    GrButton(x, y, 70, 50, B7, 0x404858, "7");
    GrButton(x + 80, y, 70, 50, B8, 0x404858, "8");
    GrButton(x + 160, y, 70, 50, B9, 0x404858, "9");
    GrButton(x + 240, y, 70, 50, BDiv, 0x2060C0, "/");
    GrButton(x, y + 60, 70, 50, B4, 0x404858, "4");
    GrButton(x + 80, y + 60, 70, 50, B5, 0x404858, "5");
    GrButton(x + 160, y + 60, 70, 50, B6, 0x404858, "6");
    GrButton(x + 240, y + 60, 70, 50, BMul, 0x2060C0, "*");
    GrButton(x, y + 120, 70, 50, B1, 0x404858, "1");
    GrButton(x + 80, y + 120, 70, 50, B2, 0x404858, "2");
    GrButton(x + 160, y + 120, 70, 50, B3, 0x404858, "3");
    GrButton(x + 240, y + 120, 70, 50, BSub, 0x2060C0, "-");
    GrButton(x, y + 180, 70, 50, ClearAll, 0xC03030, "C");
    GrButton(x + 80, y + 180, 70, 50, B0, 0x404858, "0");
    GrButton(x + 160, y + 180, 70, 50, Equals, 0x209040, "=");
    GrButton(x + 240, y + 180, 70, 50, BAdd, 0x2060C0, "+");
}

U0 main()
{
    I64 x = GrWidth() / 2 - 155;
    I64 y = GrHeight() / 2 - 110;
    I64 k;
    ClearAll();
    Cls();
    GrPrint(x, y - 90, 0xFFFFFF, "Calculator     Esc: quit");
    while (1)
    {
        Buttons(x, y);
        k = PollKey();
        if (k == 255)
            break;
        if (k >= '0' && k <= '9') Press(k - '0');
        if (k == '+' || k == '-' || k == '*' || k == '/') Operator(k);
        if (k == '=' || k == 256) Equals();
        if (k == 'c') ClearAll();
        if (Changed == 1)
        {
            GrRect(x, y - 60, 310, 44, 0xFFFFFF);
            if (Error == 1)
                GrPrint(x + 12, y - 46, 0xC03030, "cannot divide by zero");
            else
                GrInt(x + 12, y - 46, 0x000000, Cur);
            if (Op != 0)
            {
                if (Op == '+') GrPrint(x + 290, y - 46, 0x2060C0, "+");
                if (Op == '-') GrPrint(x + 290, y - 46, 0x2060C0, "-");
                if (Op == '*') GrPrint(x + 290, y - 46, 0x2060C0, "*");
                if (Op == '/') GrPrint(x + 290, y - 46, 0x2060C0, "/");
            }
            Flush();
            Changed = 0;
        }
        Sleep(15);
    }
    Cls();
}
main;
