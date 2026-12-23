// Varoom: the seven other cars, placed where the map shows them.

I64 Frames;

I64 StartS(I64 i)
{
    if (i == 0) return 1080;
    if (i == 1) return 3120;
    if (i == 2) return 5120;
    if (i == 3) return 7620;
    if (i == 4) return 9640;
    if (i == 5) return 13650;
    return 15810;
}

I64 CarColor(I64 i)
{
    if (i % 3 == 0) return 0xFF40FF;
    if (i % 3 == 1) return 0xE040E0;
    return 0xFF70D0;
}

// all drive the same way in the right lane; leaves position in TX, TY, TDir
U0 TrafficPoint(I64 i)
{
    TrackPoint(StartS(i) + Frames * (9 + i % 3) );
    TX = TX + SINE(TDir) * 55 / 256;
    TY = TY - COSINE(TDir) * 55 / 256;
}

I64 HitsTraffic(I64 x, I64 y)
{
    I64 i = 0;
    while (i < CARS)
    {
        TrafficPoint(i);
        if (Abs(TX - x) < 70 && Abs(TY - y) < 70)
        {
            if ((TX - x) * (TX - x) + (TY - y) * (TY - y) < 3400)
                return 1;
        }
        i = i + 1;
    }
    return 0;
}

U0 DrawTraffic(I64 x, I64 y)
{
    I64 i = 0;
    while (i < CARS)
    {
        TrafficPoint(i);
        if (Abs(TX - x) + Abs(TY - y) < 3500)
            DrawCar(TX, TY, TDir, CarColor(i));
        i = i + 1;
    }
}
