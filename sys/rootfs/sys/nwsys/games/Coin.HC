// Coin Flip (HolyC)
// Compile: holyc Coin.HC -o bin/Coin.nwo

U0 main()
{
    I64 choice;
    I64 result;
    "Press any key to flip...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== COIN FLIP ===\n\n";
    "Choose:\n";
    "1 - Heads\n";
    "2 - Tails\n\n";
    "Your choice";
    choice = GetI64();
    if (choice != 1)
    {
        if (choice != 2)
        {
            "Invalid choice.\n";
            "Press any key...";
            GetKey();
            return;
        }
    }
    result = Rand(2);
    "\nCoin: ";
    if (result == 0)
        "Heads\n";
    else
        "Tails\n";
    if (result + 1 == choice)
        "You win!\n";
    else
        "You lose!\n";
    "\nPress any key...";
    GetKey();
}
main;
