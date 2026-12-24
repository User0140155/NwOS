#include "nwos_internal.h"

/* Games written in HolyC: sources in /sys/nwsys/games/*.HC,
   compiled binaries in /sys/nwsys/games/bin/*.nwo */
#define NWSYS_GAMES_BIN "/sys/nwsys/games/bin"

void games_menu(void)
{
    char choice[8];

    while (1)
    {
        clear();

        print("\n\n");
        set_color(TERM_COLOR_CYAN);
        menu_border();
        menu_line("            NWOS ARCADE");
        menu_border();
        set_color(base_color);
        print("\n");

        menu_border();
        menu_line("           GAMES MENU");
        menu_border();
        menu_line("  [1]  Guess Number");
        menu_line("  [2]  Guess Word");
        menu_line("  [3]  Rock Paper Scissors");
        menu_line("  [4]  Coin Flip");
        menu_line("  [5]  Dice Roll");
        menu_line("  [6]  Higher / Lower");
        menu_line("  [7]  Math Quiz");
        menu_line("  [8]  Hangman");
        menu_line("  [9]  Tic-Tac-Toe");
        menu_line("  [10] Memory Match");
        menu_line("  [11] Slot Machine");
        menu_line("  [12] Snake");
        menu_line("  [13] Guess Hard");
        menu_line("  [14] Talons (flight game)");
        menu_line("  [15] Varoom (racing)");
        menu_line("  [16] Castle Frankenstein");
        menu_border();
        menu_line("  [0]  Back to Shell");
        menu_border();
        print("\n");
        print("                      |\n");
        print("                      -----> ");

        read_line(choice, 8);

        if (strcmp(choice, "0") == 0)
        {
            clear();
            return;
        }
        else if (strcmp(choice, "1") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Guess.nwo");
        }
        else if (strcmp(choice, "2") == 0)
        {
            clear();
            game_word();
        }
        else if (strcmp(choice, "3") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Rps.nwo");
        }
        else if (strcmp(choice, "4") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Coin.nwo");
        }
        else if (strcmp(choice, "5") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Dice.nwo");
        }
        else if (strcmp(choice, "6") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "HigherLower.nwo");
        }
        else if (strcmp(choice, "7") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "MathQuiz.nwo");
        }
        else if (strcmp(choice, "8") == 0)
        {
            clear();
            game_hangman();
        }
        else if (strcmp(choice, "9") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "TicTacToe.nwo");
        }
        else if (strcmp(choice, "10") == 0)
        {
            clear();
            game_memory();
        }
        else if (strcmp(choice, "11") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Slots.nwo");
        }
        else if (strcmp(choice, "12") == 0)
        {
            clear();
            game_snake();
        }
        else if (strcmp(choice, "13") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "GuessHard.nwo");
        }
        else if (strcmp(choice, "14") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Talons.nwo");
            clear();
        }
        else if (strcmp(choice, "15") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "Varoom.nwo");
            clear();
        }
        else if (strcmp(choice, "16") == 0)
        {
            clear();
            run_nwo_from_dir(NWSYS_GAMES_BIN, "CastleFrankenstein.nwo");
            clear();
        }
        else
        {
            print_error("\nInvalid choice.\n");
            sleep(1000);
        }
    }
}
