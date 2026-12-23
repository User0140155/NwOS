// Analog clock. Esc quits.

I64 CX;
I64 CY;

U0 Hand(I64 deg, I64 len, I64 color)
{
    I64 a = (deg + 270) % 360;
    I64 x = CX + Cos(a) * len / 256;
    I64 y = CY + Sin(a) * len / 256;
    GrLine(CX, CY, x, y, color);
    GrLine(CX + 1, CY, x + 1, y, color);
}

U0 Face()
{
    I64 i = 0;
    I64 a;
    I64 r;
    Cls();
    while (i < 60)
    {
        a = i * 6;
        r = 170;
        if (i % 5 == 0)
            r = 155;
        GrLine(CX + Cos(a) * r / 256, CY + Sin(a) * r / 256,
               CX + Cos(a) * 180 / 256, CY + Sin(a) * 180 / 256, 0xFFFFFF);
        i = i + 1;
    }
    GrPrint(CX - 36, CY + 200, 0x808080, "Esc: quit");
}

U0 main()
{
    I64 h;
    I64 m;
    I64 s;
    I64 last = -1;
    CX = GrWidth() / 2;
    CY = GrHeight() / 2;
    while (1)
    {
        if (PollKey() == 255)
            break;
        s = Second();
        if (s != last)
        {
            last = s;
            m = Minute();
            h = Hour();
            Face();
            Hand((h % 12) * 30 + m / 2, 90, 0xFFD020);
            Hand(m * 6, 135, 0x40C0FF);
            Hand(s * 6, 150, 0xFF4040);
            GrInt(CX - 30, CY + 60, 0xFFFFFF, h);
            GrPrint(CX - 6, CY + 60, 0xFFFFFF, ":");
            GrInt(CX + 6, CY + 60, 0xFFFFFF, m);
            Flush();
        }
        Sleep(100);
    }
    Cls();
}
main;
