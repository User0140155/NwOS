U0 main()
{
    GrLine(150, 150, 650, 150, 0xFFFFFF);
    GrLine(650, 150, 650, 550, 0xFFFFFF);
    GrLine(650, 550, 150, 550, 0xFFFFFF);
    GrLine(150, 550, 150, 150, 0xFFFFFF);
    GrPrint(150,150,0xFFFFFF,"Window");
    WindowLoop;
}
main;