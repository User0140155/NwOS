#define CANVAS_X 20
#define CANVAS_Y 60
#define CANVAS_W 600
#define CANVAS_H 420

#define WHITE  0xFFFFFF
#define BLACK  0x000000
#define RED    0xFF2222
#define GREEN  0x22CC44
#define BLUE   0x2266FF
#define YELLOW 0xFFDD22
#define CYAN   0x22DDDD
#define MAGENTA 0xDD22DD
#define ORANGE 0xFF8822
#define GRAY   0x666666

I64 ClampX(I64 x)
{
    if (x < CANVAS_X) x = CANVAS_X;
    if (x >= CANVAS_X + CANVAS_W) x = CANVAS_X + CANVAS_W - 1;
    return x;
}

I64 ClampY(I64 y)
{
    if (y < CANVAS_Y) y = CANVAS_Y;
    if (y >= CANVAS_Y + CANVAS_H) y = CANVAS_Y + CANVAS_H - 1;
    return y;
}

U0 PaletteColor(I64 i)
{
    if (i == 0) return WHITE;
    if (i == 1) return BLACK;
    if (i == 2) return RED;
    if (i == 3) return GREEN;
    if (i == 4) return BLUE;
    if (i == 5) return YELLOW;
    if (i == 6) return CYAN;
    if (i == 7) return MAGENTA;
    if (i == 8) return ORANGE;
    return GRAY;
}

U0 ToolName(I64 tool)
{
    if (tool == 2) GrPrint(154, 8, WHITE, "LINE  ");
    else if (tool == 3) GrPrint(154, 8, WHITE, "RECT  ");
    else if (tool == 4) GrPrint(154, 8, WHITE, "CIRCLE");
    else if (tool == 5) GrPrint(154, 8, WHITE, "ERASE ");
    else GrPrint(154, 8, WHITE, "BRUSH ");
}

U0 DrawDot(I64 x, I64 y, I64 size, I64 color)
{
    I64 half = size / 2;
    GrRect(x - half, y - half, size, size, color);
}

U0 DrawShape(I64 tool, I64 x0, I64 y0, I64 x1, I64 y1, I64 size, I64 color)
{
    if (tool == 2) {
        GrLine(x0, y0, x1, y1, color);
    } else if (tool == 3) {
        I64 rx = x0, ry = y0, rw = x1 - x0, rh = y1 - y0;
        if (rw < 0) { rx = x1; rw = -rw; }
        if (rh < 0) { ry = y1; rh = -rh; }
        GrRect(rx, ry, rw + 1, rh + 1, color);
    } else if (tool == 4) {
        I64 dx = x1 - x0, dy = y1 - y0;
        I64 r = dx, t = dy;
        if (t < 0) t = -t;
        if (t > r) r = t;
        if (r < 1) r = 1;
        GrCircle(x0, y0, r, color);
    } else {
        DrawDot(x1, y1, size, color);
    }
}

U0 DrawChrome(I64 tool, I64 color_idx, I64 size, I64 status)
{
    GrRect(0, 0, 640, 56, 0x202830);
    GrRect(0, 54, 640, 2, 0x3FA9C8);
    GrPrint(12, 8, 0x66DDFF, "NwOS Paint   Tool: ");
    ToolName(tool);
    GrPrint(214, 8, WHITE, "Color: ");
    GrInt(274, 8, WHITE, color_idx);
    GrPrint(310, 8, WHITE, "  Size: ");
    GrInt(374, 8, WHITE, size);
    GrPrint(12, 28, 0xBBBBBB, "1-9/0 color  B/L/R/O/E tool  [ ] size  C clear  P PNG  J JPG  Q quit");
    GrPrint(12, 40, 0x55FF99, status);

    GrRect(0, 482, 640, 40, 0x202830);
    for (I64 i = 0; i < 10; i++) {
        I64 px = 20 + i * 44;
        GrRect(px, 490, 30, 22, PaletteColor(i));
        if (i == color_idx)
            GrRect(px - 2, 488, 34, 26, 0x3FA9C8);
    }
}

U0 ClearCanvas(void)
{
    GrRect(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, WHITE);
}

U0 BuildPath(I64 n, I64 ext)
{
    I64 digit = "0";
    n = n % 10;
    if (n == 1) digit = "1";
    else if (n == 2) digit = "2";
    else if (n == 3) digit = "3";
    else if (n == 4) digit = "4";
    else if (n == 5) digit = "5";
    else if (n == 6) digit = "6";
    else if (n == 7) digit = "7";
    else if (n == 8) digit = "8";
    else if (n == 9) digit = "9";
    return StrCat(StrCat("/home/user/paint", digit), ext);
}

U0 main()
{
    I64 tool = 1;
    I64 color_idx = 1;
    I64 size = 4;
    I64 save_num = 1;
    I64 down = 0;
    I64 prev_down = 0;
    I64 sx = 0, sy = 0, px = 0, py = 0;
    I64 key;
    I64 status = "Left mouse button: draw   Right mouse button: pick colour";
    I64 path;

    Cls();
    ClearCanvas();

    while (1) {
        key = PollKey();
        if (key == 'q' || key == 'Q' || key == 255) break;

        if (key >= '1' && key <= '9') color_idx = key - '1' + 1;
        else if (key == '0') color_idx = 0;
        else if (key == 'b' || key == 'B') tool = 1;
        else if (key == 'l' || key == 'L') tool = 2;
        else if (key == 'r' || key == 'R') tool = 3;
        else if (key == 'o' || key == 'O') tool = 4;
        else if (key == 'e' || key == 'E') tool = 5;
        else if (key == '[') { size = size - 1; if (size < 1) size = 1; }
        else if (key == ']') { size = size + 1; if (size > 32) size = 32; }
        else if (key == 'c' || key == 'C') {
            ClearCanvas();
            status = "Canvas cleared";
        } else if (key == 'p' || key == 'P') {
            path = BuildPath(save_num, ".png");
            if (GrSavePNG(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, path)) {
                status = "Saved PNG";
                save_num = save_num + 1;
            } else {
                status = "PNG save failed";
            }
        } else if (key == 'j' || key == 'J') {
            path = BuildPath(save_num, ".jpg");
            if (GrSaveJPG(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, path)) {
                status = "Saved JPG";
                save_num = save_num + 1;
            } else {
                status = "JPG save failed";
            }
        }

        I64 mx = MouseX();
        I64 my = MouseY();
        I64 buttons = MouseButtons();
        down = buttons & 1;

        if (down && !prev_down) {
            sx = ClampX(mx);
            sy = ClampY(my);
            px = sx;
            py = sy;
            if (my >= 490 && my <= 512 && mx >= 20 && mx < 460) {
                I64 picked = (mx - 20) / 44;
                if (picked >= 0 && picked <= 9) color_idx = picked;
                down = 0;
            } else if (tool == 1 || tool == 5) {
                I64 c = PaletteColor(color_idx);
                if (tool == 5) c = WHITE;
                DrawDot(sx, sy, size, c);
            }
        } else if (down && prev_down) {
            I64 cx = ClampX(mx), cy = ClampY(my);
            if (tool == 1 || tool == 5) {
                I64 c = PaletteColor(color_idx);
                if (tool == 5) c = WHITE;
                GrLine(px, py, cx, cy, c);
                DrawDot(cx, cy, size, c);
            }
            px = cx;
            py = cy;
        } else if (!down && prev_down && (tool == 2 || tool == 3 || tool == 4)) {
            DrawShape(tool, sx, sy, ClampX(mx), ClampY(my), size, PaletteColor(color_idx));
        }

        /* Right button picks the colour under the pointer. */
        if (buttons & 2) {
            I64 picked = (mx - 20) / 44;
            if (my >= 490 && my <= 512 && picked >= 0 && picked <= 9)
                color_idx = picked;
        }

        prev_down = down;
        DrawChrome(tool, color_idx, size, status);
        Flush();
        Sleep(10);
    }

    Cls();
}
main;
