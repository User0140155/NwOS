// Higher or Lower (HolyC)
// Compile: holyc HigherLower.HC -o bin/HigherLower.nwo

U0 main()
{
    I64 current;
    I64 next;
    I64 choice;
    I64 score = 0;
    "Press any key to start...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== HIGHER OR LOWER ===\n\n";
    current = Rand(100) + 1;
    while (1)
    {
        "Current number: {}\n", current;
        "Will the next number be higher or lower?\n";
        "1 - Higher\n";
        "2 - Lower\n";
        "0 - Quit\n\n";
        "Your choice";
        choice = GetI64();
        if (choice == 0)
            break;
        if (choice != 1 && choice != 2)
        {
            "Invalid choice.\n\n";
            continue;
        }
        next = Rand(100) + 1;
        "Next number: {}\n", next;
        if (next == current)
        {
            "Same number! No points.\n\n";
            continue;
        }
        if ((choice == 1 && next > current) || (choice == 2 && next < current))
        {
            score = score + 1;
            "Correct!\n";
        }
        else
            "Wrong!\n";
        "Score: {}\n\n", score;
        current = next;
    }
    "Final score: {}\n", score;
    "Press any key...";
    GetKey();
}
main;
