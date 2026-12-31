// FlopTxt - simple graphical text editor for NwOS.
// F2: insert picture (floppy image). F5: new/clear. Esc: quit.
// Arrows: move cursor. Backspace: delete. Enter: new line.

#define BUF_MAX 1800
#define COLS 56
#define ROWS 18

I64 Buf[1800];
I64 BufLen;
I64 Cursor;
I64 ViewLine;
I64 Dirty;

U0 BufClear()
{
    I64 i = 0;
    while (i < BUF_MAX)
    {
        Buf[i] = 0;
        i = i + 1;
    }
    BufLen = 0;
    Cursor = 0;
    ViewLine = 0;
    Dirty = 1;
}

U0 InsertChar(I64 ch)
{
    I64 i;
    if (BufLen >= BUF_MAX - 1) return;
    i = BufLen;
    while (i > Cursor)
    {
        Buf[i] = Buf[i - 1];
        i = i - 1;
    }
    Buf[Cursor] = ch;
    BufLen = BufLen + 1;
    Cursor = Cursor + 1;
    Dirty = 1;
}

U0 Backspace()
{
    I64 i;
    if (Cursor <= 0) return;
    i = Cursor - 1;
    while (i < BufLen - 1)
    {
        Buf[i] = Buf[i + 1];
        i = i + 1;
    }
    BufLen = BufLen - 1;
    Cursor = Cursor - 1;
    Buf[BufLen] = 0;
    Dirty = 1;
}

I64 CursorLine()
{
    I64 i = 0;
    I64 line = 0;
    I64 col = 0;
    while (i < Cursor && i < BufLen)
    {
        if (Buf[i] == 10)
        {
            line = line + 1;
            col = 0;
        }
        else if (Buf[i] == 1)
        {
            col = col + 8;
            if (col >= COLS)
            {
                line = line + 1;
                col = 0;
            }
        }
        else
        {
            col = col + 1;
            if (col >= COLS)
            {
                line = line + 1;
                col = 0;
            }
        }
        i = i + 1;
    }
    return line;
}

U0 EnsureCursorVisible()
{
    I64 line = CursorLine();
    if (line < ViewLine) ViewLine = line;
    if (line >= ViewLine + ROWS) ViewLine = line - ROWS + 1;
    if (ViewLine < 0) ViewLine = 0;
}

U0 MoveLeft()
{
    if (Cursor > 0)
    {
        Cursor = Cursor - 1;
        Dirty = 1;
    }
}

U0 MoveRight()
{
    if (Cursor < BufLen)
    {
        Cursor = Cursor + 1;
        Dirty = 1;
    }
}

U0 MoveUp()
{
    I64 col = 0;
    I64 i = Cursor;
    I64 target;
    while (i > 0 && Buf[i - 1] != 10)
    {
        i = i - 1;
        col = col + 1;
    }
    if (i == 0) return;
    i = i - 1;
    target = i;
    while (i > 0 && Buf[i - 1] != 10)
        i = i - 1;
    Cursor = i;
    while (col > 0 && Cursor < target && Buf[Cursor] != 10)
    {
        Cursor = Cursor + 1;
        col = col - 1;
    }
    Dirty = 1;
}

U0 MoveDown()
{
    I64 col = 0;
    I64 i = Cursor;
    I64 lineStart;
    I64 nextStart;
    I64 target;

    lineStart = Cursor;
    while (lineStart > 0 && Buf[lineStart - 1] != 10)
        lineStart = lineStart - 1;
    col = Cursor - lineStart;

    i = Cursor;
    while (i < BufLen && Buf[i] != 10)
        i = i + 1;
    if (i >= BufLen) return;
    nextStart = i + 1;
    i = nextStart;
    while (i < BufLen && Buf[i] != 10)
        i = i + 1;
    target = i;
    Cursor = nextStart;
    while (col > 0 && Cursor < target)
    {
        Cursor = Cursor + 1;
        col = col - 1;
    }
    Dirty = 1;
}

U0 DrawFloppyIcon(I64 x, I64 y, I64 scale)
{
    I64 s = scale;
    GrRect(x, y, 18 * s, 18 * s, 0x2E6FD8);
    GrRect(x + 2 * s, y + 1 * s, 10 * s, 6 * s, 0xD8E8FF);
    GrRect(x + 9 * s, y + 2 * s, 2 * s, 4 * s, 0x2E6FD8);
    GrRect(x + 2 * s, y + 10 * s, 14 * s, 7 * s, 0xF2F2F2);
    GrRect(x + 4 * s, y + 11 * s, 10 * s, 1 * s, 0xA0A0A0);
    GrRect(x + 4 * s, y + 13 * s, 10 * s, 1 * s, 0xA0A0A0);
    GrRect(x + 4 * s, y + 15 * s, 8 * s, 1 * s, 0xA0A0A0);
    GrRect(x + 14 * s, y, 4 * s, 3 * s, 0x0C1218);
}

U0 DrawLoading()
{
    I64 w = GrWidth();
    I64 h = GrHeight();
    I64 bx = w / 2 - 180;
    I64 by = h / 2 + 60;
    I64 i = 0;
    I64 fill;

    while (i <= 100)
    {
        Cls();
        GrRect(0, 0, w, h, 0x0C1218);
        GrPrint(w / 2 - 40, h / 2 - 120, 0x66DDFF, "FlopTxt");
        GrPrint(w / 2 - 110, h / 2 - 96, 0xAAB4C0, "Simple text editor for NwOS");

        DrawFloppyIcon(w / 2 - 36, h / 2 - 60, 4);

        GrRect(bx, by, 360, 24, 0x101820);
        GrRect(bx, by, 360, 1, 0x406080);
        GrRect(bx, by + 23, 360, 1, 0x406080);
        GrRect(bx, by, 1, 24, 0x406080);
        GrRect(bx + 359, by, 1, 24, 0x406080);

        fill = 356 * i / 100;
        GrRect(bx + 2, by + 2, fill, 20, 0x30A0E0);
        GrRect(bx + 2, by + 2, fill, 6, 0x70D0FF);

        GrPrint(bx + 140, by + 5, 0xFFFFFF, "Loading...");
        GrInt(bx + 320, by + 5, 0xFFFFFF, i);
        GrPrint(bx + 340, by + 5, 0xFFFFFF, "%");

        GrPrint(w / 2 - 50, h - 60, 0xAAB4C0, "made by art");
        GrPrint(w / 2 - 64, h - 40, 0xAAB4C0, "powered by NWos");

        Flush();
        Sleep(30);
        i = i + 1;
    }
    Sleep(300);
}

U0 DrawChar(I64 x, I64 y, I64 color, I64 ch)
{
    if (ch == 32) { GrPrint(x, y, color, " "); return; }
    if (ch == 33) { GrPrint(x, y, color, "!"); return; }
    if (ch == 34) { GrPrint(x, y, color, "\""); return; }
    if (ch == 35) { GrPrint(x, y, color, "#"); return; }
    if (ch == 36) { GrPrint(x, y, color, "$"); return; }
    if (ch == 37) { GrPrint(x, y, color, "%"); return; }
    if (ch == 38) { GrPrint(x, y, color, "&"); return; }
    if (ch == 39) { GrPrint(x, y, color, "'"); return; }
    if (ch == 40) { GrPrint(x, y, color, "("); return; }
    if (ch == 41) { GrPrint(x, y, color, ")"); return; }
    if (ch == 42) { GrPrint(x, y, color, "*"); return; }
    if (ch == 43) { GrPrint(x, y, color, "+"); return; }
    if (ch == 44) { GrPrint(x, y, color, ","); return; }
    if (ch == 45) { GrPrint(x, y, color, "-"); return; }
    if (ch == 46) { GrPrint(x, y, color, "."); return; }
    if (ch == 47) { GrPrint(x, y, color, "/"); return; }
    if (ch == 48) { GrPrint(x, y, color, "0"); return; }
    if (ch == 49) { GrPrint(x, y, color, "1"); return; }
    if (ch == 50) { GrPrint(x, y, color, "2"); return; }
    if (ch == 51) { GrPrint(x, y, color, "3"); return; }
    if (ch == 52) { GrPrint(x, y, color, "4"); return; }
    if (ch == 53) { GrPrint(x, y, color, "5"); return; }
    if (ch == 54) { GrPrint(x, y, color, "6"); return; }
    if (ch == 55) { GrPrint(x, y, color, "7"); return; }
    if (ch == 56) { GrPrint(x, y, color, "8"); return; }
    if (ch == 57) { GrPrint(x, y, color, "9"); return; }
    if (ch == 58) { GrPrint(x, y, color, ":"); return; }
    if (ch == 59) { GrPrint(x, y, color, ";"); return; }
    if (ch == 60) { GrPrint(x, y, color, "<"); return; }
    if (ch == 61) { GrPrint(x, y, color, "="); return; }
    if (ch == 62) { GrPrint(x, y, color, ">"); return; }
    if (ch == 63) { GrPrint(x, y, color, "?"); return; }
    if (ch == 64) { GrPrint(x, y, color, "@"); return; }
    if (ch == 65) { GrPrint(x, y, color, "A"); return; }
    if (ch == 66) { GrPrint(x, y, color, "B"); return; }
    if (ch == 67) { GrPrint(x, y, color, "C"); return; }
    if (ch == 68) { GrPrint(x, y, color, "D"); return; }
    if (ch == 69) { GrPrint(x, y, color, "E"); return; }
    if (ch == 70) { GrPrint(x, y, color, "F"); return; }
    if (ch == 71) { GrPrint(x, y, color, "G"); return; }
    if (ch == 72) { GrPrint(x, y, color, "H"); return; }
    if (ch == 73) { GrPrint(x, y, color, "I"); return; }
    if (ch == 74) { GrPrint(x, y, color, "J"); return; }
    if (ch == 75) { GrPrint(x, y, color, "K"); return; }
    if (ch == 76) { GrPrint(x, y, color, "L"); return; }
    if (ch == 77) { GrPrint(x, y, color, "M"); return; }
    if (ch == 78) { GrPrint(x, y, color, "N"); return; }
    if (ch == 79) { GrPrint(x, y, color, "O"); return; }
    if (ch == 80) { GrPrint(x, y, color, "P"); return; }
    if (ch == 81) { GrPrint(x, y, color, "Q"); return; }
    if (ch == 82) { GrPrint(x, y, color, "R"); return; }
    if (ch == 83) { GrPrint(x, y, color, "S"); return; }
    if (ch == 84) { GrPrint(x, y, color, "T"); return; }
    if (ch == 85) { GrPrint(x, y, color, "U"); return; }
    if (ch == 86) { GrPrint(x, y, color, "V"); return; }
    if (ch == 87) { GrPrint(x, y, color, "W"); return; }
    if (ch == 88) { GrPrint(x, y, color, "X"); return; }
    if (ch == 89) { GrPrint(x, y, color, "Y"); return; }
    if (ch == 90) { GrPrint(x, y, color, "Z"); return; }
    if (ch == 91) { GrPrint(x, y, color, "["); return; }
    if (ch == 92) { GrPrint(x, y, color, "\\"); return; }
    if (ch == 93) { GrPrint(x, y, color, "]"); return; }
    if (ch == 94) { GrPrint(x, y, color, "^"); return; }
    if (ch == 95) { GrPrint(x, y, color, "_"); return; }
    if (ch == 96) { GrPrint(x, y, color, "`"); return; }
    if (ch == 97) { GrPrint(x, y, color, "a"); return; }
    if (ch == 98) { GrPrint(x, y, color, "b"); return; }
    if (ch == 99) { GrPrint(x, y, color, "c"); return; }
    if (ch == 100) { GrPrint(x, y, color, "d"); return; }
    if (ch == 101) { GrPrint(x, y, color, "e"); return; }
    if (ch == 102) { GrPrint(x, y, color, "f"); return; }
    if (ch == 103) { GrPrint(x, y, color, "g"); return; }
    if (ch == 104) { GrPrint(x, y, color, "h"); return; }
    if (ch == 105) { GrPrint(x, y, color, "i"); return; }
    if (ch == 106) { GrPrint(x, y, color, "j"); return; }
    if (ch == 107) { GrPrint(x, y, color, "k"); return; }
    if (ch == 108) { GrPrint(x, y, color, "l"); return; }
    if (ch == 109) { GrPrint(x, y, color, "m"); return; }
    if (ch == 110) { GrPrint(x, y, color, "n"); return; }
    if (ch == 111) { GrPrint(x, y, color, "o"); return; }
    if (ch == 112) { GrPrint(x, y, color, "p"); return; }
    if (ch == 113) { GrPrint(x, y, color, "q"); return; }
    if (ch == 114) { GrPrint(x, y, color, "r"); return; }
    if (ch == 115) { GrPrint(x, y, color, "s"); return; }
    if (ch == 116) { GrPrint(x, y, color, "t"); return; }
    if (ch == 117) { GrPrint(x, y, color, "u"); return; }
    if (ch == 118) { GrPrint(x, y, color, "v"); return; }
    if (ch == 119) { GrPrint(x, y, color, "w"); return; }
    if (ch == 120) { GrPrint(x, y, color, "x"); return; }
    if (ch == 121) { GrPrint(x, y, color, "y"); return; }
    if (ch == 122) { GrPrint(x, y, color, "z"); return; }
    if (ch == 123) { GrPrint(x, y, color, "{"); return; }
    if (ch == 124) { GrPrint(x, y, color, "|"); return; }
    if (ch == 125) { GrPrint(x, y, color, "}"); return; }
    if (ch == 126) { GrPrint(x, y, color, "~"); return; }
}

U0 DrawEditor()
{
    I64 w = GrWidth();
    I64 h = GrHeight();
    I64 x = 20;
    I64 y = 70;
    I64 i = 0;
    I64 line = 0;
    I64 col = 0;
    I64 drawX;
    I64 drawY;
    I64 ch;
    I64 cursorDrawn = 0;
    I64 cl;

    GrRect(0, 0, w, h, 0x101418);
    GrRect(0, 0, w, 48, 0x1E2A34);
    GrRect(0, 46, w, 2, 0x3FA9C8);
    DrawFloppyIcon(10, 6, 2);
    GrPrint(56, 10, 0x66DDFF, "FlopTxt");
    GrPrint(130, 10, 0xAAB4C0, "- NwOS text editor");
    GrPrint(56, 28, 0x8090A0, "F2: insert picture  F5: clear  Arrows: move  Esc: quit");

    GrRect(x - 6, y - 6, COLS * 8 + 12, ROWS * 16 + 12, 0xF4F4EC);
    GrRect(x - 6, y - 6, COLS * 8 + 12, 1, 0x808080);
    GrRect(x - 6, y - 6, 1, ROWS * 16 + 12, 0x808080);

    drawX = x;
    drawY = y;

    while (i <= BufLen)
    {
        if (i == Cursor && line >= ViewLine && line < ViewLine + ROWS)
        {
            GrRect(drawX, drawY, 2, 14, 0x202020);
            cursorDrawn = 1;
        }

        if (i == BufLen) break;
        ch = Buf[i];

        if (ch == 10)
        {
            line = line + 1;
            col = 0;
            drawX = x;
            drawY = y + (line - ViewLine) * 16;
        }
        else if (ch == 1)
        {
            if (line >= ViewLine && line < ViewLine + ROWS)
            {
                DrawFloppyIcon(drawX, drawY - 2, 1);
                GrPrint(drawX + 20, drawY, 0x2E6FD8, "[IMG]");
            }
            col = col + 8;
            drawX = drawX + 8 * 8;
            if (col >= COLS)
            {
                line = line + 1;
                col = 0;
                drawX = x;
                drawY = y + (line - ViewLine) * 16;
            }
        }
        else
        {
            if (line >= ViewLine && line < ViewLine + ROWS)
            {
                DrawChar(drawX, drawY, 0x101010, ch);
            }
            col = col + 1;
            drawX = drawX + 8;
            if (col >= COLS)
            {
                line = line + 1;
                col = 0;
                drawX = x;
                drawY = y + (line - ViewLine) * 16;
            }
        }

        i = i + 1;
    }

    if (cursorDrawn == 0)
    {
        cl = CursorLine();
        if (cl >= ViewLine && cl < ViewLine + ROWS)
            GrRect(x, y + (cl - ViewLine) * 16, 2, 14, 0x202020);
    }

    GrRect(0, h - 28, w, 28, 0x1E2A34);
    GrPrint(10, h - 20, 0xAAB4C0, "Chars:");
    GrInt(66, h - 20, 0xFFFFFF, BufLen);
    GrPrint(130, h - 20, 0xAAB4C0, "Line:");
    GrInt(176, h - 20, 0xFFFFFF, CursorLine() + 1);
    GrPrint(240, h - 20, 0x8090A0, "made by art | powered by NWos");
}

U0 InsertPicture()
{
    InsertChar(1);
}

U0 main()
{
    I64 k;

    BufClear();
    DrawLoading();
    Dirty = 1;

    while (1)
    {
        k = PollKey();
        if (k == 255) break;
        if (k == 27) break;

        if (k == 259) MoveUp();
        else if (k == 260) MoveDown();
        else if (k == 261) MoveLeft();
        else if (k == 262) MoveRight();
        else if (k == 8 || k == 127) Backspace();
        else if (k == 10 || k == 13) InsertChar(10);
        else if (k == 269) InsertPicture();
        else if (k == 264) BufClear();
        else if (k >= 32 && k <= 126) InsertChar(k);

        if (Dirty == 1)
        {
            EnsureCursorVisible();
            DrawEditor();
            Flush();
            Dirty = 0;
        }
        Sleep(15);
    }

    Cls();
}
main;
