// Talons: flight model, controls and camera.

I64 PX;          // position * 16
I64 PY;
I64 PZ;
I64 PitchV;      // turn speeds, degrees * 16 per frame
I64 RollV;       // + right wing down
I64 YawV;        // + left
I64 TapPitch;    // frames left after a short key press (sign = direction)
I64 TapRoll;
I64 TapYaw;
I64 Frames;
I64 Running;
I64 Won;
I64 Crash;
I64 Start;
I64 Seconds;
I64 BestSec;
I64 FOV;

// move a quarter of the way to the target, and always arrive
I64 Ease(I64 cur, I64 target)
{
    I64 step = (target - cur) / 4;
    if (step == 0)
        step = Sgn(target - cur);
    return cur + step;
}

U0 InitGame()
{
    I64 r = RiverRadius(CENTER + RIVER_R, CENTER);
    PX = (CENTER + r) * 16;
    PY = CENTER * 16;
    PZ = 460 * 16;
    PitchV = 0;
    RollV = 0;
    YawV = 0;
    TapPitch = 0;
    TapRoll = 0;
    TapYaw = 0;
    Camera3D(PX / 16, PY / 16, PZ / 16, 92, 0, 0);   // level, heading north
    FOV = FOV_DEFAULT;
    Fov3D(FOV);
    Frames = 0;
    Caught = 0;
    FishCnt = 0;
    Won = 0;
    Crash = 0;
    Seconds = 0;
    Start = Uptime();
    Running = 1;
}

// key events catch short taps, KeyDown() follows held keys
U0 HandleInput()
{
    I64 key = PollKey();
    while (key != 0)
    {
        if (key == KEY_UP)
            TapPitch = -3;
        if (key == KEY_DOWN)
            TapPitch = 3;
        if (key == KEY_RIGHT)
            TapRoll = 3;
        if (key == KEY_LEFT)
            TapRoll = -3;
        if (key == 'a' || key == 'A')
            TapYaw = 3;
        if (key == 'd' || key == 'D')
            TapYaw = -3;
        if (key == '[' && FOV > FOV_MIN)
        {
            FOV = FOV - 2;
            if (FOV < FOV_MIN) FOV = FOV_MIN;
            Fov3D(FOV);
        }
        if (key == ']' && FOV < FOV_MAX)
        {
            FOV = FOV + 2;
            if (FOV > FOV_MAX) FOV = FOV_MAX;
            Fov3D(FOV);
        }
        if (key == KEY_ESC)
            Running = 0;
        key = PollKey();
    }
}

// The camera stays exactly as you leave it: nothing levels it back.
U0 Steer()
{
    I64 pitch = Sgn(TapPitch);
    I64 roll = Sgn(TapRoll);
    I64 yaw = Sgn(TapYaw);
    TapPitch = TapPitch - pitch;
    TapRoll = TapRoll - roll;
    TapYaw = TapYaw - yaw;

    if (KeyDown(KEY_UP))
        pitch = -1;
    if (KeyDown(KEY_DOWN))
        pitch = 1;
    if (KeyDown(KEY_RIGHT))
        roll = 1;
    if (KeyDown(KEY_LEFT))
        roll = -1;
    if (KeyDown('a'))
        yaw = 1;
    if (KeyDown('d'))
        yaw = -1;

    PitchV = Ease(PitchV, pitch * PITCH_RATE * 16);
    RollV = Ease(RollV, roll * ROLL_RATE * 16);
    YawV = Ease(YawV, yaw * YAW_RATE * 16);
    Rotate3D(PitchV, RollV, YawV);
}

U0 Update()
{
    I64 x;
    I64 y;
    I64 z;
    if (Running == 0)
        return;
    Steer();
    PX = PX + Forward3D(0) * SPEED / 64;
    PY = PY + Forward3D(1) * SPEED / 64;
    PZ = PZ + Forward3D(2) * SPEED / 64;
    PX = Clamp(PX, 100 * 16, (WORLD - 100) * 16);
    PY = Clamp(PY, 100 * 16, (WORLD - 100) * 16);
    PZ = Clamp(PZ, 25 * 16, MAX_ALT * 16);
    Frames = Frames + 1;
    Seconds = Uptime() - Start;

    x = PX / 16;
    y = PY / 16;
    z = PZ / 16;
    if (z < GroundAt(x, y) + 15)
    {
        SndCrash();
        Crash = 1;
        Running = 0;
        return;
    }
    CatchFish(x, y, z);
    if (FishCnt >= FISH)
    {
        Won = 1;
        Running = 0;
        if (Seconds < BestSec)
            BestSec = Seconds;
    }
}

U0 DrawScene()
{
    Fov3D(FOV);
    Camera3D(PX / 16, PY / 16, PZ / 16);
    Clear3D(SKY);
    DrawMesh();
    DrawFish();
    Show3D();
}
