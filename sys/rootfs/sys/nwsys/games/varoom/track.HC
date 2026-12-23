// Varoom: the road loop from the map.
// S is the distance along the loop, starting at the top of the right straight
// and going south (clockwise).

I64 TX;          // results of TrackPoint()
I64 TY;
I64 TDir;        // direction of travel in degrees

U0 Arc(I64 cx, I64 cy, I64 from, I64 turn, I64 along)
{
    // turn = +1 counterclockwise, -1 clockwise
    I64 a = from + turn * (along * 731 / 10000);
    TX = cx + COSINE(a) * RADIUS / 256;
    TY = cy + SINE(a) * RADIUS / 256;
    TDir = Wrap(a + turn * 90);
}

U0 Straight(I64 x, I64 y, I64 dir, I64 along)
{
    TX = x;
    TY = y + dir * along;
    if (dir > 0)
        TDir = 90;
    else
        TDir = 270;
}

U0 TrackPoint(I64 s)
{
    s = s % TRACK;
    if (s < 0)
        s = s + TRACK;
    if (s < 5080)
        Straight(3776, 6240, -1, s);
    else if (s < 7543)
        Arc(2992, 1160, 0, -1, s - 5080);
    else if (s < 8487)
        Straight(2208, 1160, 1, s - 7543);
    else if (s < 9719)
        Arc(1424, 2104, 0, 1, s - 8487);
    else if (s < 12182)
        Arc(1424, 3672, 270, -1, s - 9719);
    else if (s < 13414)
        Arc(1424, 5240, 270, 1, s - 12182);
    else if (s < 14414)
        Straight(2208, 5240, 1, s - 13414);
    else
        Arc(2992, 6240, 180, -1, s - 14414);
}

I64 NearRing(I64 x, I64 y, I64 cx, I64 cy, I64 width)
{
    I64 dx = x - cx;
    I64 dy = y - cy;
    if (Abs(dx) > RADIUS + width)
        return 0;
    if (Abs(dy) > RADIUS + width)
        return 0;
    if (Abs(ToI64(Sqrt(dx * dx + dy * dy)) - RADIUS) <= width)
        return 1;
    return 0;
}

// is (x, y) within "width" of the middle of the road?
I64 OnRoad(I64 x, I64 y, I64 width)
{
    if (Abs(x - 3776) <= width)
    {
        if (y >= 1160 && y <= 6240)
            return 1;
    }
    if (Abs(x - 2208) <= width)
    {
        if (y >= 1160 && y <= 2104)
            return 1;
        if (y >= 5240 && y <= 6240)
            return 1;
    }
    if (y <= 1160)
    {
        if (NearRing(x, y, 2992, 1160, width))
            return 1;
    }
    if (y >= 6240)
    {
        if (NearRing(x, y, 2992, 6240, width))
            return 1;
    }
    if (x >= 1424 && y >= 2104)
    {
        if (y <= 2888 + width && NearRing(x, y, 1424, 2104, width))
            return 1;
    }
    if (x <= 1424 + width)
    {
        if (NearRing(x, y, 1424, 3672, width) && x <= 1424)
            return 1;
    }
    if (x >= 1424 && y <= 5240)
    {
        if (y >= 4456 - width && NearRing(x, y, 1424, 5240, width))
            return 1;
    }
    return 0;
}
