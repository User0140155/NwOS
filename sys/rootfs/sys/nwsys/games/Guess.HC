// GUESS THE NUMBER (HolyC port of the NwOS C game)
// Compile: holyc Guess.HC -o bin/Guess.nwo
//
// Number input: GetI64() reads a line and returns it as a number
// (it prints its own "> " prompt; non-numbers give 0).

U0 Seed()
{
    "Press any key to start...";
    while (PollKey() == 0)
        Rand(1000);
    "\n";
}

U0 main()
{
    I64 secret;
    I64 guess;
    I64 tries = 0;
    Seed();
    "\n=== GUESS THE NUMBER ===\n";
    "I chose a number from 1 to 100.\n";
    "Enter 0 to quit.\n\n";
    secret = Rand(100) + 1;
    while (1)
    {
        "Your guess";
        guess = GetI64();
        if (guess == 0)
        {
            "You left the game. The number was {}.\n", secret;
            break;
        }
        tries = tries + 1;
        if (guess == secret)
        {
            "Correct! You win in {} tries!\n", tries;
            break;
        }
        if (guess < secret)
            "Too small!\n";
        else
            "Too big!\n";
    }
    "Press any key...";
    GetKey();
}
main;
