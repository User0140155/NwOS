// GrButton demo: click with the mouse, Esc leaves.
U0 Hello()
{
    GrPrint(100, 180, 0xFFFFFF, "Hello from a button!");
    Flush();
}

U0 Quit()
{
    CloseWindow;
}

U0 main()
{
    Cls();
    GrButton(100, 100, 160, 40, Hello, 0xFFCC33, "Hello");
    GrButton(280, 100, 160, 40, Quit, 0xCC3030, "Quit");
    WindowLoop;
    Cls();
}
main;
