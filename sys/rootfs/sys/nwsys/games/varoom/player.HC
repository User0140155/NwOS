// Varoom: the blue car, drifting and the chase camera.

I64 PX;          // position * 16
I64 PY;
I64 VX;          // velocity * 16
I64 VY;
I64 Head;        // heading in degrees
I64 CamYaw;      // camera direction, lags behind the car
I64 Road;        // 1 while on the road
I64 Drift;       // 1 while sliding
I64 Speed;
I64 Gates;       // bit per checkpoint passed on the road
I64 GateCnt;
I64 Running;
I64 Won;
I64 Crash;
I64 Start;
I64 Seconds;
I64 BestSec;

// -180..179
I64 AngleDiff(I64 a, I64 b)
{
    I64 d = Wrap(a - b);
    if (d >= 180)
        d = d - 360;
    return d;
}

U0 InitGame()
{
    PX = 3160 * 16;          // the cyan square on the map
    PY = 4920 * 16;
    VX = 0;
    VY = 0;
    Head = 0;
    CamYaw = 0;
    Speed = 0;
    Drift = 0;
    Road = 0;
    Gates = 0;
    GateCnt = 0;
    Frames = 0;
    Won = 0;
    Crash = 0;
    Seconds = 0;
    Start = Uptime();
    Running = 1;
}

U0 Drive()
{
    I64 c;
    I64 s;
    I64 fwd;
    I64 side;
    I64 gas = 0;
    I64 turn = 0;
    I64 brake = 0;
    I64 top = MAX_SPEED * 16;
    I64 key = PollKey();

    while (key != 0)
    {
        if (key == KEY_ESC)
            Running = 0;
        key = PollKey();
    }
    if (KeyDown(KEY_UP) || KeyDown('w'))
        gas = 1;
    if (KeyDown(KEY_DOWN) || KeyDown('s'))
        gas = -1;
    if (KeyDown(KEY_LEFT) || KeyDown('a'))
        turn = 1;
    if (KeyDown(KEY_RIGHT) || KeyDown('d'))
        turn = -1;
    if (KeyDown(' '))
        brake = 1;

    // velocity split into "along the car" and "sideways"
    c = COSINE(Head);
    s = SINE(Head);
    fwd = (VX * c + VY * s) / 256;
    side = (VY * c - VX * s) / 256;

    if (gas == 1)
        fwd = fwd + 14;
    if (gas == -1)
        fwd = fwd - 14;
    if (gas == 0)
        fwd = fwd * 31 / 32;

    if (brake == 1)
    {
        fwd = fwd * 63 / 64;
        side = side * 15 / 16;       // the rear tyres let go
    }
    else
        side = side * 5 / 8;         // grip

    if (Road == 0)
        top = SAND_SPEED * 16;
    if (fwd > top)
        fwd = fwd - (fwd - top) / 4 - 1;
    fwd = Clamp(fwd, -8 * 16, MAX_SPEED * 16);

    // steering needs some speed; reversing turns the other way
    if (fwd < -16)
        turn = -turn;
    if (Abs(fwd) > 48 || Abs(side) > 48)
    {
        if (brake == 1)
            Head = Wrap(Head + turn * 7);
        else
            Head = Wrap(Head + turn * 4);
    }
    else if (Abs(fwd) > 8)
        Head = Wrap(Head + turn * 2);

    // the old velocity keeps its world direction: that is the drift
    VX = (fwd * c - side * s) / 256;
    VY = (fwd * s + side * c) / 256;
    PX = PX + VX;
    PY = PY + VY;
    PX = Clamp(PX, -900 * 16, 5100 * 16);
    PY = Clamp(PY, -900 * 16, 8300 * 16);

    Speed = Abs(fwd) / 16;
    Drift = 0;
    side = (VY * COSINE(Head) - VX * SINE(Head)) / 256;
    if (Abs(side) > 70)
        Drift = 1;
}

// checkpoints count only while the car is on the road
U0 CheckGates(I64 x, I64 y)
{
    I64 i = 0;
    if (Road == 0)
        return;
    while (i < GATES)
    {
        if (((Gates >> i) & 1) == 0)
        {
            TrackPoint(i * TRACK / GATES);
            if (Abs(TX - x) < 310 && Abs(TY - y) < 310)
            {
                Gates = Gates | (1 << i);
                GateCnt = GateCnt + 1;
            }
        }
        i = i + 1;
    }
}

U0 Update()
{
    I64 x;
    I64 y;
    Drive();
    if (Running == 0)
        return;
    Frames = Frames + 1;
    Seconds = Uptime() - Start;
    x = PX / 16;
    y = PY / 16;
    Road = OnRoad(x, y, ROAD_HALF);
    CheckGates(x, y);
    if (HitsTraffic(x, y) == 1)
    {
        Crash = 1;
        Running = 0;
        return;
    }
    if (GateCnt >= GATES)
    {
        Won = 1;
        Running = 0;
        if (Seconds < BestSec)
            BestSec = Seconds;
    }
}

// third person view: behind and above the car
U0 DrawScene()
{
    I64 x = PX / 16;
    I64 y = PY / 16;
    I64 d = AngleDiff(Head, CamYaw);
    I64 step = d / 5;
    if (step == 0)
        step = Sgn(d);
    CamYaw = Wrap(CamYaw + step);
    Camera3D(x - COSINE(CamYaw) * 210 / 256, y - SINE(CamYaw) * 210 / 256, 120,
             CamYaw, -17, 0);
    Clear3D(SKY);
    DrawMesh();
    DrawTraffic(x, y);
    DrawCar(x, y, Head, CAR_BLUE);
    Show3D();
}
