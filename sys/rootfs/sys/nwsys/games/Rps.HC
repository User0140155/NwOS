// Rock Paper Scissors (HolyC) - first to 3 wins
// Compile: holyc Rps.HC -o bin/Rps.nwo

U0 PrintMove(I64 m)
{
    if (m == 0)
        "rock";
    else if (m == 1)
        "paper";
    else
        "scissors";
}

U0 main()
{
    I64 player = 0;
    I64 computer = 0;
    I64 key;
    I64 mine;
    I64 cpu;
    "Press any key to start...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== ROCK PAPER SCISSORS ===\n";
    "First to 3 wins!\n";
    "Press r = rock, p = paper, s = scissors, q = quit.\n\n";
    while (player < 3 && computer < 3)
    {
        key = GetKey();
        mine = 9;
        if (key == 'r')
            mine = 0;
        if (key == 'p')
            mine = 1;
        if (key == 's')
            mine = 2;
        if (key == 'q' || key == 255)
            return;
        if (mine == 9)
            continue;
        cpu = Rand(3);
        "You: ";
        PrintMove(mine);
        "   Computer: ";
        PrintMove(cpu);
        "\n";
        if (mine == cpu)
            "Draw!\n";
        else if ((mine + 1) % 3 == cpu)
        {
            "You lose this round!\n";
            computer = computer + 1;
        }
        else
        {
            "You win this round!\n";
            player = player + 1;
        }
        "Score: {} - {}\n\n", player, computer;
    }
    if (player == 3)
        "You won the match!\n";
    else
        "Computer won the match!\n";
    "Press any key...";
    GetKey();
}
main;
