// Tic-Tac-Toe (HolyC). You are X, the computer is O.
// Compile: holyc TicTacToe.HC -o bin/TicTacToe.nwo
//
// The HolyC subset has no arrays, so the board is ONE number in base 3:
// cell i (0..8) = (Board / 3^i) % 3   where 0 = empty, 1 = X, 2 = O.

I64 Pow3(I64 i)
{
    I64 r = 1;
    while (i > 0)
    {
        r = r * 3;
        i = i - 1;
    }
    return r;
}

I64 Cell(I64 b, I64 i)
{
    return (b / Pow3(i)) % 3;
}

I64 Place(I64 b, I64 i, I64 who)
{
    return b + who * Pow3(i);
}

U0 PrintCell(I64 b, I64 i)
{
    I64 v = Cell(b, i);
    if (v == 1)
        "X";
    else if (v == 2)
        "O";
    else
        "{}", i + 1;
}

U0 PrintBoard(I64 b)
{
    "\n";
    " ";
    PrintCell(b, 0);
    " | ";
    PrintCell(b, 1);
    " | ";
    PrintCell(b, 2);
    "\n---+---+---\n ";
    PrintCell(b, 3);
    " | ";
    PrintCell(b, 4);
    " | ";
    PrintCell(b, 5);
    "\n---+---+---\n ";
    PrintCell(b, 6);
    " | ";
    PrintCell(b, 7);
    " | ";
    PrintCell(b, 8);
    "\n\n";
}

I64 Line(I64 b, I64 x, I64 y, I64 z, I64 p)
{
    if (Cell(b, x) == p && Cell(b, y) == p && Cell(b, z) == p)
        return 1;
    return 0;
}

I64 Wins(I64 b, I64 p)
{
    if (Line(b, 0, 1, 2, p) == 1) return 1;
    if (Line(b, 3, 4, 5, p) == 1) return 1;
    if (Line(b, 6, 7, 8, p) == 1) return 1;
    if (Line(b, 0, 3, 6, p) == 1) return 1;
    if (Line(b, 1, 4, 7, p) == 1) return 1;
    if (Line(b, 2, 5, 8, p) == 1) return 1;
    if (Line(b, 0, 4, 8, p) == 1) return 1;
    if (Line(b, 2, 4, 6, p) == 1) return 1;
    return 0;
}

I64 Full(I64 b)
{
    I64 i = 0;
    while (i < 9)
    {
        if (Cell(b, i) == 0)
            return 0;
        i = i + 1;
    }
    return 1;
}

// A move that completes a line for player p, or -1.
I64 Finish(I64 b, I64 p)
{
    I64 i = 0;
    while (i < 9)
    {
        if (Cell(b, i) == 0)
        {
            if (Wins(Place(b, i, p), p) == 1)
                return i;
        }
        i = i + 1;
    }
    return -1;
}

I64 ComputerMove(I64 b)
{
    I64 m = Finish(b, 2);
    I64 i;
    if (m >= 0)
        return m;
    m = Finish(b, 1);
    if (m >= 0)
        return m;
    if (Cell(b, 4) == 0)
        return 4;
    m = Rand(9);
    i = 0;
    while (Cell(b, m) != 0 && i < 20)
    {
        m = Rand(9);
        i = i + 1;
    }
    if (Cell(b, m) != 0)
    {
        m = 0;
        while (Cell(b, m) != 0)
            m = m + 1;
    }
    return m;
}

U0 main()
{
    I64 board = 0;
    I64 move;
    "Press any key to start...";
    while (PollKey() == 0)
        Rand(1000);
    "\n\n=== TIC-TAC-TOE ===\n";
    "You are X, computer is O.\n";
    "Enter a number 1-9 to place your mark.\n";
    while (1)
    {
        PrintBoard(board);
        "Your move";
        move = GetI64();
        if (move < 1 || move > 9)
        {
            "Invalid move.\n";
            continue;
        }
        move = move - 1;
        if (Cell(board, move) != 0)
        {
            "That cell is taken.\n";
            continue;
        }
        board = Place(board, move, 1);
        if (Wins(board, 1) == 1)
        {
            PrintBoard(board);
            "You win!\n\n";
            break;
        }
        if (Full(board) == 1)
        {
            PrintBoard(board);
            "It's a draw!\n\n";
            break;
        }
        board = Place(board, ComputerMove(board), 2);
        if (Wins(board, 2) == 1)
        {
            PrintBoard(board);
            "Computer wins!\n\n";
            break;
        }
        if (Full(board) == 1)
        {
            PrintBoard(board);
            "It's a draw!\n\n";
            break;
        }
    }
    "Press any key...";
    GetKey();
}
main;
