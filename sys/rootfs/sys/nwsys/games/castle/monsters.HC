// CastleFrankenstein: the pink monsters.

I64 MX[10];                     // position * 16
I64 MY[10];
I64 MHP[10];                    // 0 = dead
I64 MAwake[10];
I64 MSeeX[10];                  // where it saw you last
I64 MSeeY[10];
I64 MBite[10];                  // time of the next hit
I64 MFlash[10];                 // red until this time
I64 MDied[10];
I64 Alive;

U0 Spawn(I64 i, I64 cx, I64 cy)
{
    MX[i] = (cx * CELL + 64) * 16;
    MY[i] = (cy * CELL + 64) * 16;
    MSeeX[i] = MX[i] / 16;
    MSeeY[i] = MY[i] / 16;
    MHP[i] = 2;
    MAwake[i] = 0;
    MBite[i] = 0;
    MFlash[i] = 0;
    MDied[i] = 0;
}

U0 SpawnAll()
{
    Spawn(0, 4, 21);
    Spawn(1, 7, 19);
    Spawn(2, 16, 21);
    Spawn(3, 20, 18);
    Spawn(4, 21, 13);
    Spawn(5, 19, 9);
    Spawn(6, 3, 9);
    Spawn(7, 6, 2);
    Spawn(8, 17, 3);
    Spawn(9, 20, 2);
    Alive = MONSTERS;
}

// would monster i stand inside another one at (x, y)?
I64 Crowded(I64 i, I64 x, I64 y)
{
    I64 k = 0;
    while (k < MONSTERS)
    {
        if (k != i && MHP[k] > 0)
        {
            if (Abs(MX[k] / 16 - x) < 40 && Abs(MY[k] / 16 - y) < 40)
            {
                // moving away is always allowed
                if (Abs(MX[k] - x * 16) + Abs(MY[k] - y * 16) <
                    Abs(MX[k] - MX[i]) + Abs(MY[k] - MY[i]))
                    return 1;
            }
        }
        k = k + 1;
    }
    return 0;
}

U0 Walk(I64 i, I64 dx, I64 dy)
{
    I64 x = (MX[i] + dx) / 16;
    if (Room(x, MY[i] / 16, 18) && Crowded(i, x, MY[i] / 16) == 0)
        MX[i] += dx;
    x = (MY[i] + dy) / 16;
    if (Room(MX[i] / 16, x, 18) && Crowded(i, MX[i] / 16, x) == 0)
        MY[i] += dy;
}

U0 MoveMonster(I64 i, I64 px, I64 py, I64 dt)
{
    I64 x = MX[i] / 16;
    I64 y = MY[i] / 16;
    I64 dx = px - x;
    I64 dy = py - y;
    I64 far = ToI64(Sqrt(dx * dx + dy * dy));
    I64 step = MON_SPEED * 16 * dt / 1000;
    I64 sees = 0;

    if (far < 1100)
        sees = CanSee(x, y, px, py);
    if (sees == 1)
    {
        MAwake[i] = 1;
        MSeeX[i] = px;
        MSeeY[i] = py;
    }
    if (MAwake[i] == 0)
        return;
    if (sees == 1 && far < 62)
    {
        if (Now >= MBite[i])
        {
            MBite[i] = Now + BITE_DELAY;
            Damage(BITE);
        }
        return;
    }
    dx = MSeeX[i] - x;
    dy = MSeeY[i] - y;
    far = ToI64(Sqrt(dx * dx + dy * dy));
    if (far < 12)
        return;
    Walk(i, dx * step / far, dy * step / far);
}

U0 MoveMonsters(I64 px, I64 py, I64 dt)
{
    I64 i = 0;
    while (i < MONSTERS)
    {
        if (MHP[i] > 0)
            MoveMonster(i, px, py, dt);
        i = i + 1;
    }
}

// ---- drawing: every monster is made of turned boxes --------------------

I64 BX;                         // monster being drawn
I64 BY;
I64 BC;                         // its direction, cos and sin * 256
I64 BS;
I64 BFront;                     // colours
I64 BSide;

// corner k (0..3) of a rectangle f0..f1 (forward) x s0..s1 (left)
I64 CornerX(I64 f, I64 s)
{
    return BX + (f * BC - s * BS) / 256;
}

I64 CornerY(I64 f, I64 s)
{
    return BY + (f * BS + s * BC) / 256;
}

U0 Side(I64 ax, I64 ay, I64 bx, I64 by, I64 z0, I64 z1, I64 color)
{
    Tri3D(ax, ay, z0, bx, by, z0, bx, by, z1, color);
    Tri3D(ax, ay, z0, bx, by, z1, ax, ay, z1, color);
}

U0 Box(I64 f0, I64 f1, I64 s0, I64 s1, I64 z0, I64 z1)
{
    I64 ax = CornerX(f0, s0);
    I64 ay = CornerY(f0, s0);
    I64 bx = CornerX(f1, s0);
    I64 by = CornerY(f1, s0);
    I64 cx = CornerX(f1, s1);
    I64 cy = CornerY(f1, s1);
    I64 dx = CornerX(f0, s1);
    I64 dy = CornerY(f0, s1);
    Side(bx, by, cx, cy, z0, z1, BFront);       // front
    Side(dx, dy, ax, ay, z0, z1, BFront);       // back
    Side(ax, ay, bx, by, z0, z1, BSide);        // right
    Side(cx, cy, dx, dy, z0, z1, BSide);        // left
    Tri3D(ax, ay, z1, bx, by, z1, cx, cy, z1, BFront);
    Tri3D(ax, ay, z1, cx, cy, z1, dx, dy, z1, BFront);
}

// direction from monster to player in 45 degree steps
I64 Heading(I64 dx, I64 dy)
{
    if (Abs(dx) > Abs(dy) * 2)
    {
        if (dx > 0)
            return 0;
        return 180;
    }
    if (Abs(dy) > Abs(dx) * 2)
    {
        if (dy > 0)
            return 90;
        return 270;
    }
    if (dx > 0)
    {
        if (dy > 0)
            return 45;
        return 315;
    }
    if (dy > 0)
        return 135;
    return 225;
}

U0 DrawMonster(I64 i, I64 px, I64 py)
{
    I64 a;
    I64 swing = 0;
    BX = MX[i] / 16;
    BY = MY[i] / 16;
    a = Heading(px - BX, py - BY) + 25;
    BC = COSINE(a);
    BS = SINE(a);
    BFront = SKIN;
    BSide = SHADE;
    if (Now < MFlash[i])
    {
        BFront = HURT;
        BSide = HURT;
    }
    if (MHP[i] == 0)            // a body on the floor
    {
        Box(-40, 30, -13, 13, 2, 12);
        Box(32, 48, -8, 8, 2, 16);
        return;
    }
    if (MAwake[i] == 1)
        swing = SINE(Now / 2 + i * 70) * 10 / 256;
    Box(swing - 5, swing + 5, -12, -3, 0, 44);      // legs
    Box(-swing - 5, -swing + 5, 3, 12, 0, 44);
    Box(-7, 7, -13, 13, 44, 80);                    // body
    Box(-swing - 4, -swing + 4, -20, -14, 42, 78);  // arms
    Box(swing - 4, swing + 4, 14, 20, 42, 78);
    Box(-8, 8, -8, 8, 83, 101);                     // head
}

U0 DrawMonsters(I64 px, I64 py)
{
    I64 i = 0;
    while (i < MONSTERS)
    {
        DrawMonster(i, px, py);
        i = i + 1;
    }
}
