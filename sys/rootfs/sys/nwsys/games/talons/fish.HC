// Talons: ten fish swimming along the river.

I64 Caught;      // bit mask of caught fish
I64 FishCnt;

I64 FishAngle(I64 i)
{
    return Wrap(i * 36 + 20);
}

I64 FishR(I64 i)
{
    I64 ang = FishAngle(i);
    I64 x = CENTER + Cos(ang) * RIVER_R / 256;
    I64 y = CENTER + Sin(ang) * RIVER_R / 256;
    I64 r = RiverRadius(x, y);
    x = CENTER + Cos(ang) * r / 256;
    y = CENTER + Sin(ang) * r / 256;
    return RiverRadius(x, y);
}

I64 FishX(I64 i)
{
    return CENTER + Cos(FishAngle(i)) * FishR(i) / 256;
}

I64 FishY(I64 i)
{
    return CENTER + Sin(FishAngle(i)) * FishR(i) / 256;
}

I64 IsCaught(I64 i)
{
    return (Caught >> i) & 1;
}

// the fish and a bobbing arrow above it
U0 DrawOneFish(I64 x, I64 y, I64 bob)
{
    Tri3D(x - 45, y, 6, x, y - 20, 6, x + 30, y, 6, FISH_COLOR);
    Tri3D(x - 45, y, 6, x, y + 20, 6, x + 30, y, 6, FISH_COLOR);
    Tri3D(x + 30, y, 6, x + 60, y - 22, 6, x + 60, y + 22, 6, FISH_COLOR);
    Tri3D(x - 18, y, 100 + bob, x + 18, y, 100 + bob, x, y, 60 + bob, YELLOW);
    Tri3D(x, y - 18, 100 + bob, x, y + 18, 100 + bob, x, y, 60 + bob, YELLOW);
}

U0 DrawFish()
{
    I64 i = 0;
    while (i < FISH)
    {
        if (IsCaught(i) == 0)
            DrawOneFish(FishX(i), FishY(i), SINE(Frames * 12 + i * 40) * 12 / 256);
        i = i + 1;
    }
}

U0 CatchFish(I64 bx, I64 by, I64 alt)
{
    I64 i = 0;
    if (alt > 110)
        return;
    while (i < FISH)
    {
        if (IsCaught(i) == 0)
        {
            if (Abs(FishX(i) - bx) < 110)
            {
                if (Abs(FishY(i) - by) < 110)
                {
                    Caught = Caught | (1 << i);
                    FishCnt = FishCnt + 1;
                    SndFish();
                }
            }
        }
        i = i + 1;
    }
}
