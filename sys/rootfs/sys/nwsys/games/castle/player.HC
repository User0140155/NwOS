// CastleFrankenstein: moving, shooting, health and the chests.

I64 PX;                         // position * 16
I64 PY;
I64 Ang;                        // view direction, degrees * 16
I64 Health;
I64 Now;                        // ms
I64 Last;
I64 Start;
I64 Elapsed;
I64 NextShot;
I64 FlashEnd;                   // muzzle flash
I64 PainEnd;                    // red frame
I64 Running;
I64 Won;
I64 BestMs;
I64 ChestX[5];
I64 ChestY[5];
I64 ChestOn[5];

U0 Chest(I64 i, I64 cx, I64 cy)
{
    ChestX[i] = cx * CELL + 64;
    ChestY[i] = cy * CELL + 64;
    ChestOn[i] = 1;
}

U0 InitGame()
{
    PX = (11 * CELL + 20) * 16;
    PY = 11 * CELL * 16;
    Ang = 180 * 16;               // west
    Health = 100;
    SpawnAll();
    Chest(0, 8, 18);
    Chest(1, 1, 13);
    Chest(2, 15, 22);
    Chest(3, 21, 1);
    Chest(4, 11, 3);
    NextShot = 0;
    FlashEnd = 0;
    PainEnd = 0;
    Won = 0;
    Elapsed = 0;
    Now = TimeMs();
    Last = Now;
    Start = Now;
    Running = 1;
}

U0 Damage(I64 n)
{
    Health = Max(Health - n, 0);
    PainEnd = Now + 250;
    Snd(SND_HURT);
}

// the closest monster under the crosshair takes a bullet
U0 Shoot()
{
    I64 x = PX / 16;
    I64 y = PY / 16;
    I64 c = COSINE(Ang / 16);
    I64 s = SINE(Ang / 16);
    I64 i = 0;
    I64 hit = -1;
    I64 best = 100000;
    I64 dx;
    I64 dy;
    I64 ahead;

    if (Now < NextShot)
        return;
    NextShot = Now + SHOT_DELAY;
    FlashEnd = Now + 90;
    while (i < MONSTERS)
    {
        if (MHP[i] > 0)
        {
            dx = MX[i] / 16 - x;
            dy = MY[i] / 16 - y;
            ahead = (dx * c + dy * s) / 256;
            if (ahead > 0 && ahead < best && Abs(dx * s - dy * c) / 256 < 22)
            {
                if (CanSee(x, y, x + dx, y + dy) == 1)
                {
                    best = ahead;
                    hit = i;
                }
            }
        }
        i = i + 1;
    }
    if (hit < 0)
    {
        Snd(SND_SHOT);
        return;
    }
    MHP[hit]--;
    MFlash[hit] = Now + 160;
    MAwake[hit] = 1;
    MSeeX[hit] = x;
    MSeeY[hit] = y;
    if (MHP[hit] == 0)
    {
        Alive = Alive - 1;
        Snd(SND_DIE);
    }
    else
        Snd(SND_HIT);
}

U0 TryMove(I64 dx, I64 dy)
{
    if (Room((PX + dx) / 16, PY / 16, BODY))
        PX += dx;
    if (Room(PX / 16, (PY + dy) / 16, BODY))
        PY += dy;
}

U0 Control(I64 dt)
{
    I64 key = PollKey();
    I64 fire = 0;
    I64 go = 0;
    I64 side = 0;
    I64 turn = 0;
    I64 step = MOVE_SPEED * 16 * dt / 1000;
    I64 c;
    I64 s;

    while (key != 0)            // short taps of the space bar
    {
        if (key == ' ')
            fire = 1;
        if (key == KEY_ESC)
            Running = 0;
        key = PollKey();
    }
    if (KeyDown(' '))
        fire = 1;
    if (KeyDown(KEY_UP) || KeyDown('w'))
        go = 1;
    if (KeyDown(KEY_DOWN) || KeyDown('s'))
        go = -1;
    if (KeyDown(KEY_LEFT))
        turn = 1;
    if (KeyDown(KEY_RIGHT))
        turn = -1;
    if (KeyDown('a'))
        side = -1;
    if (KeyDown('d'))
        side = 1;

    Ang = (Ang + turn * TURN_SPEED * 16 * dt / 1000 + 360 * 16) % (360 * 16);
    c = COSINE(Ang / 16);
    s = SINE(Ang / 16);
    TryMove((go * c + side * s) * step / 256, (go * s - side * c) * step / 256);
    if (fire == 1)
        Shoot();
}

U0 PickUp()
{
    I64 i = 0;
    while (i < CHESTS)
    {
        if (ChestOn[i] == 1 && Health < 100)
        {
            if (Abs(ChestX[i] - PX / 16) < 44 && Abs(ChestY[i] - PY / 16) < 44)
            {
                ChestOn[i] = 0;
                Health = Min(Health + 30, 100);
                Snd(SND_PICKUP);
            }
        }
        i = i + 1;
    }
}

U0 Update()
{
    I64 dt;
    Now = TimeMs();
    dt = Clamp(Now - Last, 1, 100);
    Last = Now;
    Elapsed = Now - Start;
    Control(dt);
    if (Running == 0)
        return;
    PickUp();
    MoveMonsters(PX / 16, PY / 16, dt);
    if (Health == 0)
    {
        Running = 0;
        Snd(SND_LOSE);
    }
    else if (Alive == 0)
    {
        Won = 1;
        Running = 0;
        if (Elapsed < BestMs)
            BestMs = Elapsed;
        Snd(SND_WIN);
    }
}
