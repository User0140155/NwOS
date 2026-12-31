// NwOS Media Player: WAV files.
//   MediaPlayer [file.wav]
// Space: play/pause, Left/Right: 5 seconds, Up/Down: choose, Enter: play,
// mouse wheel or +/-: volume, Esc: quit.

#define ROWS 18

I64 Files[128];
I64 Count;
I64 Sel;
I64 Now;
I64 Top;
I64 Len;
I64 Active;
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
        if (StrEnds(DirName(i), ".wav") || StrEnds(DirName(i), ".WAV"))
        {
            if (DirIndex() == i)
                Sel = Count;
            Files[Count] = i;
            Count = Count + 1;
        }
        i = i + 1;
    }
}

U0 Play(I64 k)
{
    if (k < 0 || k >= Count)
        return;
    Sel = k;
    Now = k;
    Len = AudioOpen(DirPath(Files[k]));
    Active = Len > 0;
    Dirty = 1;
}

U0 Toggle()
{
    if (AudioCtl(5, 0) == 0)
        Play(Sel);
    else
        AudioCtl(1, 0);
    Dirty = 1;
}

U0 StopIt()
{
    Active = 0;
    AudioCtl(2, 0);
    Dirty = 1;
}

U0 Prev()   { if (Count > 0) Play((Now + Count - 1) % Count); }
U0 Next()   { if (Count > 0) Play((Now + 1) % Count); }
U0 Back()   { AudioCtl(3, AudioCtl(4, 0) - 5000); Dirty = 1; }
U0 Ahead()  { AudioCtl(3, AudioCtl(4, 0) + 5000); Dirty = 1; }
U0 Louder() { AudioCtl(6, AudioCtl(7, 0) + 5); Dirty = 1; }
U0 Softer() { AudioCtl(6, AudioCtl(7, 0) - 5); Dirty = 1; }

U0 Clock(I64 x, I64 y, I64 ms)
{
    I64 s = ms / 1000;
    GrInt(x, y, 0x40FF60, s / 600);
    GrInt(x + 8, y, 0x40FF60, s / 60 % 10);
    GrPrint(x + 16, y, 0x40FF60, ":");
    GrInt(x + 24, y, 0x40FF60, s % 60 / 10);
    GrInt(x + 32, y, 0x40FF60, s % 10);
}

U0 Screen()
{
    I64 i, k, y;
    GrRect(0, 0, 1280, 720, 0xC0C0C0);
    GrRect(20, 20, 760, 600, 0x000000);
    GrPrint(40, 34, 0x80C0FF, "Playlist");
    if (Count == 0)
        GrPrint(40, 80, 0xFFFFFF, "No .wav files in this folder.");
    i = 0;
    while (i < ROWS && Top + i < Count)
    {
        k = Top + i;
        y = 70 + i * 30;
        if (k == Sel)
            GrRect(28, y - 8, 744, 28, 0x000080);
        if (k == Now && Active)
            GrPrint(40, y, 0x40FF60, ">");
        GrPrint(64, y, 0xFFFFFF, DirName(Files[k]));
        i = i + 1;
    }
}

U0 Status()
{
    I64 pos = AudioCtl(4, 0);
    I64 state = AudioCtl(5, 0);
    GrRect(800, 20, 460, 280, 0x000000);
    if (Count > 0)
        GrPrint(820, 44, 0xFFFFFF, DirName(Files[Now]));
    if (state == 1) GrPrint(820, 90, 0x40FF60, "Playing");
    else if (state == 2) GrPrint(820, 90, 0xFFDD40, "Paused");
    else GrPrint(820, 90, 0x808080, "Stopped");
    Clock(820, 130, pos);
    GrPrint(872, 130, 0x808080, "/");
    Clock(892, 130, Len);
    GrRect(820, 180, 420, 18, 0x404040);
    if (Len > 0)
        GrRect(820, 180, 420 * pos / Len, 18, 0x1084D0);
    GrPrint(820, 240, 0xFFFFFF, "Volume");
    GrRect(900, 238, 300, 14, 0x404040);
    GrRect(900, 238, 3 * AudioCtl(7, 0), 14, 0x40C060);
    GrInt(1214, 240, 0xFFFFFF, AudioCtl(7, 0));
}

U0 Buttons()
{
    GrButton(800, 320, 110, 60, Prev, 0x404858, "|<");
    GrButton(916, 320, 110, 60, Toggle, 0x000080, "Play/Pause");
    GrButton(1032, 320, 110, 60, StopIt, 0x404858, "Stop");
    GrButton(1148, 320, 110, 60, Next, 0x404858, ">|");
    GrButton(800, 396, 110, 50, Back, 0x404858, "-5 sec");
    GrButton(916, 396, 110, 50, Ahead, 0x404858, "+5 sec");
    GrButton(1032, 396, 110, 50, Softer, 0x404858, "Vol -");
    GrButton(1148, 396, 110, 50, Louder, 0x404858, "Vol +");
}

U0 main()
{
    I64 k, wheel, mx, my, down, last, tick, row;
    Scan();
    Cls();
    Dirty = 1;
    // started on a file, not just on its folder
    if (ArgCount() > 1 && DirIndex() >= 0)
        Play(Sel);
    while (1)
    {
        if (Sel < Top) Top = Sel;
        if (Sel >= Top + ROWS) Top = Sel - ROWS + 1;
        if (Dirty)
            Screen();
        Buttons();
        if (Dirty || TimeMs() - tick > 200)
        {
            Status();
            tick = TimeMs();
            Dirty = 0;
            Flush();
        }

        // a track that ran out: take the next one
        if (Active && AudioCtl(5, 0) == 0)
        {
            if (Now + 1 < Count) Play(Now + 1);
            else { Active = 0; Dirty = 1; }
        }

        mx = MouseX();
        my = MouseY();
        down = MouseButtons() & 1;
        if (down && !last)
        {
            if (mx >= 28 && mx < 772 && my >= 62 && my < 62 + ROWS * 30)
            {
                row = Top + (my - 62) / 30;
                if (row < Count)
                    Play(row);
            }
            if (mx >= 820 && mx < 1240 && my >= 174 && my < 204 && Len > 0)
            {
                AudioCtl(3, (mx - 820) * Len / 420);
                Dirty = 1;
            }
            if (mx >= 900 && mx <= 1204 && my >= 230 && my < 262)
            {
                AudioCtl(6, (mx - 900) / 3);
                Dirty = 1;
            }
        }
        last = down;

        wheel = MouseWheel();
        if (wheel > 0) Louder();
        if (wheel < 0) Softer();

        k = PollKey();
        if (k == 255) break;
        if (k == ' ') Toggle();
        if (k == 261) Back();
        if (k == 262) Ahead();
        if (k == 259 && Sel > 0) { Sel = Sel - 1; Dirty = 1; }
        if (k == 260 && Sel + 1 < Count) { Sel = Sel + 1; Dirty = 1; }
        if (k == 256) Play(Sel);
        if (k == '+' || k == '=') Louder();
        if (k == '-') Softer();
        Sleep(15);
    }
    AudioCtl(2, 0);
    Cls();
}
main;
