// CastleFrankenstein: the castle plan and its 3D walls (built once).

I64 MAP[24];                    // one bit per open cell
I64 TreeX[9];
I64 TreeY[9];

U0 LoadMap()
{
    MAP[0] = 0x000000;   // ########################
    MAP[1] = 0x3F8FF0;   // ####........###.......##
    MAP[2] = 0x3FFFF0;   // ####..................##
    MAP[3] = 0x3FFFF0;   // ####..................##
    MAP[4] = 0x3F8FF0;   // ####........###.......##
    MAP[5] = 0x3F8FF0;   // ####........###.......##
    MAP[6] = 0x3F8C00;   // ##########..###.......##
    MAP[7] = 0x180C00;   // ##########..#######..###
    MAP[8] = 0x7E0C3E;   // #.....####..#####......#
    MAP[9] = 0x7E7E3E;   // #.....###......##......#
    MAP[10] = 0x7E7FFE;   // #..............##......#
    MAP[11] = 0x7FFFFE;   // #......................#
    MAP[12] = 0x7FFFFE;   // #......................#
    MAP[13] = 0x7E7FFE;   // #..............##......#
    MAP[14] = 0x7E7EC0;   // ######..#......##......#
    MAP[15] = 0x1800C0;   // ######..###########..###
    MAP[16] = 0x1800C0;   // ######..###########..###
    MAP[17] = 0x1F81F8;   // ###......######......###
    MAP[18] = 0x1F81F8;   // ###......######......###
    MAP[19] = 0x1FFFF8;   // ###..................###
    MAP[20] = 0x19FFF8;   // ###..............##..###
    MAP[21] = 0x1F81F8;   // ###......######......###
    MAP[22] = 0x1F81F8;   // ###......######......###
    MAP[23] = 0x000000;   // ########################
}

I64 IsOpen(I64 cx, I64 cy)
{
    if (cx < 0 || cy < 0 || cx >= SIZE || cy >= SIZE)
        return 0;
    return (MAP[cy] >> cx) & 1;
}

// is there room for a body of radius r at (x, y)?
I64 Room(I64 x, I64 y, I64 r)
{
    return IsOpen((x - r) / CELL, (y - r) / CELL) && IsOpen((x + r) / CELL, (y - r) / CELL)
        && IsOpen((x - r) / CELL, (y + r) / CELL) && IsOpen((x + r) / CELL, (y + r) / CELL);
}

// no wall on the straight line between two points
I64 CanSee(I64 ax, I64 ay, I64 bx, I64 by)
{
    I64 n = Max(Abs(bx - ax), Abs(by - ay)) / 24 + 1;
    I64 i = 1;
    while (i < n)
    {
        if (IsOpen((ax + (bx - ax) * i / n) / CELL, (ay + (by - ay) * i / n) / CELL) == 0)
            return 0;
        i = i + 1;
    }
    return 1;
}

U0 Flat(I64 x0, I64 y0, I64 x1, I64 y1, I64 z, I64 color)
{
    Tri3D(x0, y0, z, x1, y0, z, x1, y1, z, color);
    Tri3D(x0, y0, z, x1, y1, z, x0, y1, z, color);
}

U0 Wall(I64 x0, I64 y0, I64 x1, I64 y1, I64 color)
{
    Tri3D(x0, y0, 0, x1, y1, 0, x1, y1, WALL_H, color);
    Tri3D(x0, y0, 0, x1, y1, WALL_H, x0, y0, WALL_H, color);
}

U0 BuildCell(I64 cx, I64 cy)
{
    I64 x = cx * CELL;
    I64 y = cy * CELL;
    Flat(x, y, x + CELL, y + CELL, 0, FLOOR);
    if (IsOpen(cx - 1, cy) == 0)
        Wall(x, y, x, y + CELL, WALL_X);
    if (IsOpen(cx + 1, cy) == 0)
        Wall(x + CELL, y, x + CELL, y + CELL, WALL_X);
    if (IsOpen(cx, cy - 1) == 0)
        Wall(x, y, x + CELL, y, WALL_Y);
    if (IsOpen(cx, cy + 1) == 0)
        Wall(x, y + CELL, x + CELL, y + CELL, WALL_Y);
    if (cx == 12)               // the stream that crosses the castle
        Flat(x + 50, y, x + 78, y + CELL, 2, RIVER);
}

U0 Tree(I64 i, I64 cx, I64 cy)
{
    I64 x = cx * CELL + 64;
    I64 y = cy * CELL + 64;
    TreeX[i] = x;
    TreeY[i] = y;
    Flat(x - 56, y - 56, x + 56, y + 56, 1, GRASS);
    Tri3D(x - 7, y, 0, x + 7, y, 0, x, y, 40, TRUNK);
    Tri3D(x, y - 7, 0, x, y + 7, 0, x, y, 40, TRUNK);
    Tri3D(x - 28, y, 30, x + 28, y, 30, x, y, 92, LEAVES);
    Tri3D(x, y - 28, 30, x, y + 28, 30, x, y, 92, LEAVES);
    Tri3D(x - 24, y - 24, 46, x + 24, y + 24, 46, x, y, 80, LEAVES);
    Tri3D(x - 24, y + 24, 46, x + 24, y - 24, 46, x, y, 80, LEAVES);
}

U0 BuildCastle()
{
    I64 cx;
    I64 cy = 0;
    LoadMap();
    MeshBegin();
    while (cy < SIZE)
    {
        cx = 0;
        while (cx < SIZE)
        {
            if (IsOpen(cx, cy) == 1)
                BuildCell(cx, cy);
            cx = cx + 1;
        }
        cy = cy + 1;
    }
    // world cells (x, y), y grows to the north
    Tree(0, 3, 21);
    Tree(1, 8, 21);
    Tree(2, 3, 17);
    Tree(3, 22, 14);
    Tree(4, 22, 8);
    Tree(5, 4, 5);
    Tree(6, 11, 1);
    Tree(7, 15, 1);
    Tree(8, 21, 6);
    MeshEnd();
}
