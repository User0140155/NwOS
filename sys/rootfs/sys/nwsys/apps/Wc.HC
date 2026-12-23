// wc <file>: lines, words and bytes

U0 main()
{
    I64 size;
    I64 i = 0;
    I64 lines = 0;
    I64 words = 0;
    I64 inword = 0;
    I64 c;
    if (ArgCount() < 1)
    {
        Print("Usage: wc <file>\n");
        return;
    }
    size = FOpen(ArgStr(0));
    if (size < 0)
    {
        Print("wc: no such file: %s\n", ArgStr(0));
        return;
    }
    while (i < size)
    {
        c = FByte(i);
        if (c == 10)
            lines = lines + 1;
        if (c == ' ' || c == 10 || c == 13 || c == 9)
            inword = 0;
        else if (inword == 0)
        {
            inword = 1;
            words = words + 1;
        }
        i = i + 1;
    }
    Print("lines: %d  words: %d  bytes: %d\n", lines, words, size);
}
main;
