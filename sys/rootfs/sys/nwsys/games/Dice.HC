// Dice Roll (HolyC)
// Compile: holyc Dice.HC -o bin/Dice.nwo

U0 main()
{
    I64 again = 1;
    "Press any key to roll...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== DICE ===\n\n";
    while (again == 1)
    {
        "You rolled: {}\n", Rand(6) + 1;
        "Roll again? 1 = yes, 0 = no";
        again = GetI64();
    }
}
main;
