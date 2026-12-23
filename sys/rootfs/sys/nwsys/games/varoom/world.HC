// Varoom: the desert, the trees and the road (built once).

U0 Quad(I64 ax, I64 ay, I64 bx, I64 by, I64 cx, I64 cy, I64 dx, I64 dy, I64 z, I64 color)
{
    Tri3D(ax, ay, z, bx, by, z, cx, cy, z, color);
    Tri3D(ax, ay, z, cx, cy, z, dx, dy, z, color);
}

U0 BuildGround()
{
    I64 x;
    I64 y = -1200;
    I64 color;
    I64 n = 0;
    while (y < 8600)
    {
        x = -1200;
        while (x < 5400)
        {
            color = SAND;
            if ((n * 7 + n / 13) % 3 == 0)
                color = SAND_DARK;
            Quad(x, y, x + 440, y, x + 440, y + 440, x, y + 440, -6, color);
            x = x + 440;
            n = n + 1;
        }
        y = y + 440;
    }
}

// one short piece of the road with its two yellow edges
U0 RoadPiece(I64 from, I64 to)
{
    I64 ax;
    I64 ay;
    I64 anx;
    I64 any;
    I64 bx;
    I64 by;
    I64 bnx;
    I64 bny;
    TrackPoint(from);
    ax = TX;
    ay = TY;
    anx = -SINE(TDir);       // to the left of the travel direction
    any = COSINE(TDir);
    TrackPoint(to);
    bx = TX;
    by = TY;
    bnx = -SINE(TDir);
    bny = COSINE(TDir);
    Quad(ax + anx * ROAD_HALF / 256, ay + any * ROAD_HALF / 256,
         bx + bnx * ROAD_HALF / 256, by + bny * ROAD_HALF / 256,
         bx - bnx * ROAD_HALF / 256, by - bny * ROAD_HALF / 256,
         ax - anx * ROAD_HALF / 256, ay - any * ROAD_HALF / 256, 2, ASPHALT);
    Quad(ax + anx * ROAD_HALF / 256, ay + any * ROAD_HALF / 256,
         bx + bnx * ROAD_HALF / 256, by + bny * ROAD_HALF / 256,
         bx + bnx * (ROAD_HALF - 16) / 256, by + bny * (ROAD_HALF - 16) / 256,
         ax + anx * (ROAD_HALF - 16) / 256, ay + any * (ROAD_HALF - 16) / 256, 4, ROADLINE);
    Quad(ax - anx * ROAD_HALF / 256, ay - any * ROAD_HALF / 256,
         bx - bnx * ROAD_HALF / 256, by - bny * ROAD_HALF / 256,
         bx - bnx * (ROAD_HALF - 16) / 256, by - bny * (ROAD_HALF - 16) / 256,
         ax - anx * (ROAD_HALF - 16) / 256, ay - any * (ROAD_HALF - 16) / 256, 4, ROADLINE);
}

U0 BuildRoad()
{
    I64 i = 0;
    while (i < 120)
    {
        RoadPiece(i * TRACK / 120, (i + 1) * TRACK / 120);
        i = i + 1;
    }
    // start line under the first gate
    Quad(3776 - ROAD_HALF, 6240, 3776 + ROAD_HALF, 6240,
         3776 + ROAD_HALF, 6200, 3776 - ROAD_HALF, 6200, 5, WHITE);
}

U0 BuildTree(I64 x, I64 y, I64 tall)
{
    I64 w = 34;
    I64 base = 30;
    Tri3D(x - 8, y, -6, x + 8, y, -6, x, y, base + 20, TRUNK);
    Tri3D(x, y - 8, -6, x, y + 8, -6, x, y, base + 20, TRUNK);
    Tri3D(x - w, y - w, base, x + w, y - w, base, x, y, tall, LEAVES);
    Tri3D(x + w, y - w, base, x, y + w, base, x, y, tall, LEAVES);
    Tri3D(x, y + w, base, x - w, y - w, base, x, y, tall, LEAVES);
}

// scattered like the green dots on the map, never on the road
U0 BuildTrees()
{
    I64 i = 0;
    I64 x;
    I64 y;
    I64 seed = 12345;
    while (i < TREES)
    {
        seed = (seed * 25173 + 13849) % 65536;
        x = seed % 4900 - 300;
        seed = (seed * 25173 + 13849) % 65536;
        y = seed % 8000 - 300;
        if (OnRoad(x, y, ROAD_HALF + 90) == 0)
            BuildTree(x, y, 120 + seed % 90);
        i = i + 1;
    }
}

U0 BuildWorld()
{
    MeshBegin();
    BuildGround();
    BuildRoad();
    BuildTrees();
    MeshEnd();
}
