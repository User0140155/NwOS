// Slot Machine (HolyC)
// Compile: holyc Slots.HC -o bin/Slots.nwo

U0 PrintSym(I64 s)
{
    if (s == 0)
        "7";
    else if (s == 1)
        "$";
    else if (s == 2)
        "*";
    else if (s == 3)
        "#";
    else if (s == 4)
        "@";
    else
        "&";
}

U0 main()
{
    I64 balance = 100;
    I64 key;
    I64 s1;
    I64 s2;
    I64 s3;
    "\n=== SLOT MACHINE ===\n";
    "Starting balance: 100 coins.\n";
    "Press Enter to spin (cost 10 coins), q to quit.\n\n";
    while (balance > 0)
    {
        "Balance: {}  ", balance;
        key = GetKey();
        "\n";
        if (key == 'q' || key == 255)
        {
            "Game over! Final balance: {}\n", balance;
            return;
        }
        if (key != 256)
            continue;
        balance = balance - 10;
        s1 = Rand(6);
        s2 = Rand(6);
        s3 = Rand(6);
        "\n  [ ";
        PrintSym(s1);
        " | ";
        PrintSym(s2);
        " | ";
        PrintSym(s3);
        " ]  ";
        if (s1 == s2 && s2 == s3)
        {
            "JACKPOT! You won 100 coins!\n\n";
            balance = balance + 100;
        }
        else if (s1 == s2 || s2 == s3 || s1 == s3)
        {
            "Match 2! You won 25 coins!\n\n";
            balance = balance + 25;
        }
        else
            "No match. Try again!\n\n";
    }
    "You ran out of coins!\n";
    "Press any key...";
    GetKey();
}
main;
