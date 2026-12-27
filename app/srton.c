/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srton.c  -  Klaenge ueber den Lautsprecher
 *
 *  Snd(SND_...) beginnt eine Tonfolge, SndStep() spielt sie weiter. Es
 *  gibt nur eine Stimme: Ein neuer Klang bricht den vorigen ab.
 *
 ***********************************************************************/

/* Ein Ton: Hoehe in Hertz, Dauer in Schritten zu 1/30 s. PAUSE = Stille */
#define NOTE(hz, n)     (word) (1193182L / (hz)), (n)
#define PAUSE(n)        1, (n)
#define SONG_END        0

static const word sndOut[]    = {                       /* Schraube heraus */
    NOTE(262, 1), NOTE(330, 1), NOTE(392, 1), NOTE(523, 2), SONG_END
};
static const word sndIn[]     = {                       /* ... und hinein */
    NOTE(523, 1), NOTE(392, 1), NOTE(330, 1), NOTE(262, 2), SONG_END
};
static const word sndNo[]     = { NOTE(131, 3), NOTE(98, 5), SONG_END };
static const word sndKnock[]  = { NOTE(196, 1), SONG_END };     /* Holz stoesst an */
static const word sndThud[]   = { NOTE(131, 1), NOTE(98, 1), NOTE(65, 2), SONG_END };
static const word sndPeck[]   = { NOTE(659, 1), SONG_END };     /* der Specht klopft */
static const word sndTip[]    = { NOTE(330, 3), NOTE(523, 5), SONG_END };
static const word sndUndo[]   = { NOTE(392, 2), NOTE(330, 2), NOTE(262, 2), SONG_END };
static const word sndGiggle[] = {                       /* der Holzwurm kichert */
    NOTE(784, 2), NOTE(659, 2), NOTE(784, 2), NOTE(659, 3), SONG_END
};
static const word sndStar[]   = { NOTE(784, 2), NOTE(1047, 4), SONG_END };
static const word sndWin[]    = {                       /* geschafft */
    NOTE(523, 1), PAUSE(1), NOTE(523, 1), PAUSE(1), NOTE(523, 1), PAUSE(1),
    NOTE(262, 4), NOTE(330, 4), NOTE(392, 4), NOTE(523, 7), NOTE(392, 4),
    NOTE(523, 12), SONG_END
};

/* Reihenfolge wie SND_... */
static const word *const sndTab[NUM_SND] = {
    sndOut, sndIn, sndNo, sndKnock, sndThud, sndPeck, sndTip, sndUndo,
    sndGiggle, sndStar, sndWin
};
static const word *sSong;               /* naechster Ton, NULL = Ruhe */
static word        sSongT;              /* so lange klingt der jetzige noch */

static void
SndOff(void)
{
    sSong = NULL;
    KSpeaker(0);
}

/* Einen Schritt weiter; ruft GameStep auf */
static void
SndStep(void)
{
    if (!sSong) return;
    if (sSongT && --sSongT) return;
    if (*sSong == SONG_END) {
        SndOff();
        return;
    }
    KSpeaker(*sSong == 1 ? 0 : *sSong);
    sSongT = sSong[1];
    sSong += 2;
}

/* sQuiet haelt leise Klaenge (SndSoft) zurueck, solange ein wichtigerer
 * klingt */
static void
Snd(word snd)
{
    if (sOpts & OPT_SOUND) {
        sSong = sndTab[snd];
        sSongT = 0;
    }
    sQuiet = 3;
}
static void
SndSoft(word snd)
{
    if (!sQuiet) Snd(snd);
}
