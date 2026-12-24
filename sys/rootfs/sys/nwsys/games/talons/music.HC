I64 MusicNext;      // TimeMs() of the next note
I64 MusicStep;      // step inside the 16-note phrase
I64 MusicPitch;     // current lead note, 0..9
I64 MusicBar;       // phrase counter

U0 MusicStart()
{
    MusicNext = TimeMs();
    MusicStep = 0;
    MusicPitch = 5;
    MusicBar = 0;
}

U0 MusicStop()
{
    Snd(SOUND_REST);
}

// strong beats walk through a simple C - Am - G - Dm bass line
I64 MusicBass()
{
    I64 root;
    I64 bar = MusicBar % 4;
    if (bar == 0)
        root = 0;               // C
    else if (bar == 1)
        root = 4;               // A
    else if (bar == 2)
        root = 3;               // G
    else
        root = 1;               // D
    if (MusicStep % 16 == 8)
        root = root + 2;        // fifth above the root
    if (root > 4)
        root = root - 5;
    return root;
}

// random stepwise walk in the upper octave with occasional leaps
I64 MusicLead()
{
    I64 step = MusicStep % 16;
    I64 move = Rand(5) - 2;     // -2..+2 scale degrees
    I64 p;
    if (Rand(7) == 0)
        move = Rand(7) - 3;     // -3..+3
    p = MusicPitch + move;
    if (p < 5)
        p = 5;
    if (p > 9)
        p = 9;
    if (step == 15)
        p = 5 + (MusicBar % 2) * 2; // resolve at the end of the phrase
    return p;
}

// call from Frame(): every 90-150 ms a new note is generated
U0 MusicTick()
{
    I64 now = TimeMs();
    I64 step;
    if (now < MusicNext)
        return;
    MusicNext = now + MUSIC_GAP_MIN + Rand(MUSIC_GAP_VAR);
    step = MusicStep % 16;
    if (step == 0 || step == 8)
        Snd(SOUND_ONE + MusicBass());
    else
    {
        MusicPitch = MusicLead();
        Snd(SOUND_ONE + MusicPitch);
    }
    MusicStep = MusicStep + 1;
    if (step == 15)
        MusicBar = MusicBar + 1;
}
