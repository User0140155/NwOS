#ifndef NWOS_GAME_SFX_H
#define NWOS_GAME_SFX_H

/* Short synthesized effects for HolyC games: Snd(id). */
#define SFX_STOP    0
#define SFX_SHOT    1
#define SFX_HIT     2
#define SFX_DIE     3
#define SFX_HURT    4
#define SFX_PICKUP  5
#define SFX_WIN     6
#define SFX_LOSE    7

/* Musical notes for game melodies (C major pentatonic, low register C3..A4). */
#define SFX_NOTE_BASE    8
#define SFX_NOTE_COUNT   10

int  game_sfx_play(int id);      /* 1 if the sound card took it */
void game_sfx_service(void);     /* call often: ends a finished sound and runs the song */
void game_sfx_stop(void);

/* TempleOS PC-speaker sound: ona 60 = A440, 0 = rest.
   game_sfx_ona() sustains a tone until another tone or game_sfx_ona(0).
   game_sfx_phrase() queues a TempleOS Play() notation string; empty stops the song. */
int  game_sfx_ona(int ona);
int  game_sfx_phrase(const char* notation);
void game_sfx_mute(int mute);

#endif
