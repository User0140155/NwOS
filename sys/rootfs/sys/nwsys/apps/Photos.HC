// NwOS Photos: PNG and JPEG viewer.
//   Photos [picture]
// Left/Right: other pictures, mouse wheel or +/-: zoom, drag: move,
// r: rotate, f: fit, p: edit in Paint, Esc: quit.

I64 Files[128];
I64 Count;
I64 Cur;
I64 Zoom;
I64 Rot;
I64 PanX;
I64 PanY;
I64 Dirty;

U0 Scan()
{
    I64 n, i;
    // ArgStr(0) is the program itself
    if (ArgCount() > 1)
        n = DirOpen(ArgStr(ArgCount() - 1));
    else
        n = DirOpen("~");
    Count = 0;
    i = 0;
    while (i < n)
    {
        if (StrEnds(DirName(i), ".png") || StrEnds(DirName(i), ".jpg") ||
            StrEnds(DirName(i), ".jpeg") || StrEnds(DirName(i), ".PNG") ||
            StrEnds(DirName(i), ".JPG"))
        {
            if (DirIndex() == i)
                Cur = Count;
            Files[Count] = i;
            Count = Count + 1;
        }
        i = i + 1;
    }
}

U0 Fit()    { Zoom = 100; PanX = 0; PanY = 0; Dirty = 1; }
U0 Prev()   { if (Count > 0) Cur = (Cur + Count - 1) % Count; Rot = 0; Fit(); }
U0 Next()   { if (Count > 0) Cur = (Cur + 1) % Count; Rot = 0; Fit(); }
U0 ZoomIn() { if (Zoom < 800) Zoom = Zoom * 5 / 4; Dirty = 1; }
U0 ZoomOut(){ if (Zoom > 20) Zoom = Zoom * 4 / 5; Dirty = 1; }
U0 Turn()   { Rot = (Rot + 1) % 4; Fit(); }
U0 InPaint(){ if (Count > 0) OpenWith("Paint", DirPath(Files[Cur])); }

U0 Screen()
{
    GrRect(0, 0, 1280, 60, 0xC0C0C0);
    GrRect(0, 650, 1280, 70, 0xC0C0C0);
    if (Count == 0)
    {
        GrRect(0, 60, 1280, 590, 0x181818);
        GrPrint(40, 100, 0xFFFFFF, "No pictures in this folder.");
        return;
    }
    GrPrint(20, 24, 0x000000, DirName(Files[Cur]));
    GrInt(1120, 24, 0x000000, Cur + 1);
    GrPrint(1160, 24, 0x000000, "of");
    GrInt(1190, 24, 0x000000, Count);
    if (!ImageView(DirPath(Files[Cur]), 0, 60, 1280, 590, Zoom, Rot, PanX, PanY))
        GrPrint(40, 100, 0xFF8080,
                "Cannot show this picture (PNG or baseline JPEG up to 2048x2048).");
}

U0 Buttons()
{
    GrButton(200, 662, 110, 46, Prev, 0x404858, "< Prev");
    GrButton(320, 662, 110, 46, Next, 0x404858, "Next >");
    GrButton(450, 662, 90, 46, ZoomOut, 0x404858, "Zoom -");
    GrButton(550, 662, 90, 46, ZoomIn, 0x404858, "Zoom +");
    GrButton(650, 662, 90, 46, Fit, 0x404858, "Fit");
    GrButton(750, 662, 90, 46, Turn, 0x404858, "Rotate");
    GrButton(870, 662, 180, 46, InPaint, 0x000080, "Edit in Paint");
}

U0 main()
{
    I64 k, wheel, mx, my, down, drag, ox, oy;
    Zoom = 100;
    Scan();
    Cls();
    Dirty = 1;
    while (1)
    {
        if (Dirty)
        {
            Screen();
            Buttons();
            Flush();
            Dirty = 0;
        }
        else
            Buttons();

        mx = MouseX();
        my = MouseY();
        down = MouseButtons() & 1;
        if (down && drag == 0 && my > 60 && my < 650)
        {
            drag = 1;
            ox = mx - PanX;
            oy = my - PanY;
        }
        if (!down)
            drag = 0;
        if (drag && (mx - ox != PanX || my - oy != PanY))
        {
            PanX = mx - ox;
            PanY = my - oy;
            Dirty = 1;
        }

        wheel = MouseWheel();
        if (wheel > 0) ZoomIn();
        if (wheel < 0) ZoomOut();

        k = PollKey();
        if (k == 255) break;
        if (k == 261) Prev();
        if (k == 262 || k == ' ') Next();
        if (k == '+' || k == '=') ZoomIn();
        if (k == '-') ZoomOut();
        if (k == 'r') Turn();
        if (k == 'f') Fit();
        if (k == 'p') InPaint();
        Sleep(15);
    }
    Cls();
}
main;
