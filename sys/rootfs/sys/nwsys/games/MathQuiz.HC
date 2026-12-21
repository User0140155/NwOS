// Math Quiz (HolyC) - 5 questions
// Compile: holyc MathQuiz.HC -o bin/MathQuiz.nwo

U0 main()
{
    I64 round = 0;
    I64 a;
    I64 b;
    I64 t;
    I64 op;
    I64 answer;
    I64 reply;
    I64 score = 0;
    "Press any key to start...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== MATH QUIZ ===\n\n";
    while (round < 5)
    {
        a = Rand(20) + 1;
        b = Rand(20) + 1;
        op = Rand(2);
        "Question {}: ", round + 1;
        if (op == 0)
        {
            answer = a + b;
            "{} + {}", a, b;
        }
        else
        {
            if (a < b)
            {
                t = a;
                a = b;
                b = t;
            }
            answer = a - b;
            "{} - {}", a, b;
        }
        " =";
        reply = GetI64();
        if (reply == answer)
        {
            "Correct!\n";
            score = score + 1;
        }
        else
            "Wrong! Answer: {}\n", answer;
        round = round + 1;
    }
    "\nScore: {}/5\n\n", score;
    "Press any key...";
    GetKey();
}
main;
