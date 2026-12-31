// Talons: the valley. A river runs in a ring between the hills.

I64 RiverRadius(I64 x, I64 y)
{
    return RIVER_R + SINE(x * 360 / 1900) * 260 / 256
                   + COSINE(y * 360 / 1500) * 240 / 256;
}

I64 Height(I64 x, I64 y)
{
    I64 dx = x - CENTER;
    I64 dy = y - CENTER;
    I64 r = ToI64(Sqrt(dx * dx + dy * dy));
    I64 d = Abs(r - RiverRadius(x, y));
    I64 h;
    I64 bump;
    if (d < RIVER_HALF)
        return -60;
    h = (d - RIVER_HALF) * 3 / 4;
    if (h > 250)
        h = 250;
    bump = SINE(x * 360 / 1100) * COSINE(y * 360 / 800) / 256 * 130 / 256;
    bump = bump + SINE((x + y) * 360 / 620) * 55 / 256;
    if (h < 120)
        bump = bump * h / 120;
    h = h + bump + 12;
    return h;
}

// height of the landscape mesh under (x, y): interpolate the grid cell
I64 GroundAt(I64 x, I64 y)
{
    I64 cx = x / CELL * CELL;
    I64 cy = y / CELL * CELL;
    I64 fx = x - cx;
    I64 fy = y - cy;
    I64 a = Height(cx, cy);
    I64 c = Height(cx + CELL, cy + CELL);
    I64 b;
    I64 h;
    if (fx > fy)
    {
        b = Height(cx + CELL, cy);
        h = a + (b - a) * fx / CELL + (c - b) * fy / CELL;
    }
    else
    {
        b = Height(cx, cy + CELL);
        h = a + (b - a) * fy / CELL + (c - b) * fx / CELL;
    }
    if (h < 0)
        h = 0;
    return h;
}

U0 BuildGround()
{
    I64 i;
    I64 j = 0;
    I64 x;
    I64 y;
    I64 a;
    I64 b;
    I64 c;
    I64 d;
    I64 col;
    while (j < CELLS)
    {
        i = 0;
        while (i < CELLS)
        {
            x = i * CELL;
            y = j * CELL;
            a = Height(x, y);
            b = Height(x + CELL, y);
            c = Height(x + CELL, y + CELL);
            d = Height(x, y + CELL);
            col = GRASS;
            if (a < 60)
                col = GRASS_LOW;
            if (a > 220)
                col = ROCK;
            Tri3D(x, y, a, x + CELL, y, b, x + CELL, y + CELL, c, col);
            Tri3D(x, y, a, x + CELL, y + CELL, c, x, y + CELL, d, col);
            i = i + 1;
        }
        j = j + 1;
    }
}

// trees grow along both banks; their places follow from the index
I64 TreeAngle(I64 i)
{
    return Wrap(i * 360 / TREES + i * 7 % 5);
}

I64 TreeSide(I64 i)
{
    I64 off = 260 + i * 131 % 420;
    if (i % 2 == 0)
        return -off;
    return off;
}

U0 BuildTree(I64 x, I64 y, I64 z, I64 tall)
{
    I64 w = 22;
    I64 top = z + tall;
    Tri3D(x - w, y - w, z, x + w, y - w, z, x, y, top, LEAVES);
    Tri3D(x + w, y - w, z, x, y + w, z, x, y, top, LEAVES);
    Tri3D(x, y + w, z, x - w, y - w, z, x, y, top, LEAVES);
}

U0 BuildTrees()
{
    I64 i = 0;
    I64 ang;
    I64 r;
    I64 x;
    I64 y;
    while (i < TREES)
    {
        ang = TreeAngle(i);
        r = RIVER_R + TreeSide(i);
        x = CENTER + Cos(ang) * r / 256;
        y = CENTER + Sin(ang) * r / 256;
        r = RiverRadius(x, y) + TreeSide(i);
        x = CENTER + Cos(ang) * r / 256;
        y = CENTER + Sin(ang) * r / 256;
        BuildTree(x, y, GroundAt(x, y) - 10, 150 + i * 53 % 170);
        i = i + 1;
    }
}

U0 BuildWorld()
{
    MeshBegin();
    // water: one big sheet at sea level, the hills stick out of it
    Tri3D(-4000, -4000, 0, 10000, -4000, 0, 10000, 10000, 0, WATER);
    Tri3D(-4000, -4000, 0, 10000, 10000, 0, -4000, 10000, 0, WATER);
    BuildGround();
    BuildTrees();
    MeshEnd();
}
