// Varoom: drawing cars out of boxes.

I64 OX;          // car position
I64 OY;
I64 OC;          // cos and sin of the car heading (* 256)
I64 OS;

I64 LX0;         // corners of the current box in world coordinates
I64 LY0;
I64 LX1;
I64 LY1;
I64 LX2;
I64 LY2;
I64 LX3;
I64 LY3;

// a box: from "back" to "front" along the car, "l" to "r" across it
U0 CarBox(I64 back, I64 front, I64 r, I64 l, I64 z0, I64 z1, I64 color)
{
    LX0 = OX + (back * OC - r * OS) / 256;
    LY0 = OY + (back * OS + r * OC) / 256;
    LX1 = OX + (front * OC - r * OS) / 256;
    LY1 = OY + (front * OS + r * OC) / 256;
    LX2 = OX + (front * OC - l * OS) / 256;
    LY2 = OY + (front * OS + l * OC) / 256;
    LX3 = OX + (back * OC - l * OS) / 256;
    LY3 = OY + (back * OS + l * OC) / 256;

    Quad(LX0, LY0, LX1, LY1, LX2, LY2, LX3, LY3, z1, color);          // top
    Tri3D(LX0, LY0, z0, LX1, LY1, z0, LX1, LY1, z1, color);
    Tri3D(LX0, LY0, z0, LX1, LY1, z1, LX0, LY0, z1, color);
    Tri3D(LX1, LY1, z0, LX2, LY2, z0, LX2, LY2, z1, color);
    Tri3D(LX1, LY1, z0, LX2, LY2, z1, LX1, LY1, z1, color);
    Tri3D(LX2, LY2, z0, LX3, LY3, z0, LX3, LY3, z1, color);
    Tri3D(LX2, LY2, z0, LX3, LY3, z1, LX2, LY2, z1, color);
    Tri3D(LX3, LY3, z0, LX0, LY0, z0, LX0, LY0, z1, color);
    Tri3D(LX3, LY3, z0, LX0, LY0, z1, LX3, LY3, z1, color);
}

// a low sports car
U0 DrawCar(I64 x, I64 y, I64 heading, I64 color)
{
    OX = x;
    OY = y;
    OC = COSINE(heading);
    OS = SINE(heading);
    CarBox(-34, -18, -24, -16, 4, 18, TYRE);
    CarBox(-34, -18, 16, 24, 4, 18, TYRE);
    CarBox(18, 34, -24, -16, 4, 18, TYRE);
    CarBox(18, 34, 16, 24, 4, 18, TYRE);
    CarBox(-42, 44, -19, 19, 10, 24, color);        // body
    CarBox(-22, 8, -15, 15, 24, 36, CAR_GLASS);     // cabin
    CarBox(-18, 2, -14, 14, 36, 39, color);         // roof
    CarBox(-44, -38, -20, 20, 30, 34, color);       // spoiler
    CarBox(42, 45, -16, -8, 15, 20, YELLOW);        // headlights
    CarBox(42, 45, 8, 16, 15, 20, YELLOW);
}
