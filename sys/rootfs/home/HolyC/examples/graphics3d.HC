U0 main() {
    I64 a = 0;
    Cls();
    while (a < 360)
    {
        Cls();
        GrCube3D(320, 240, 80, a, a + 30, a + 60, 0x33AAFF);
        GrPyramid3D(500, 240, 60, a, a + 45, 0, 0xFFAA33);
        GrLine3D(20, 400, 0, 200, 400, 120, 0xFF1010);
        GrPrint(10, 10, 0xFFFFFF, "HolyC 3D");
        Flush();
        Sleep(20);
        a = a + 4;
    }
    WindowLoop;
}
main;
