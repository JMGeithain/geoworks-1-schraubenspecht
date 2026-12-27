/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     specht.c  -  Hauptdatei: Zustand, Eingaben, Spielstand
 *
 *  Ein Denkspiel im Wald: Bunte Hoelzer sind auf ein Brett geschraubt.
 *  Wer die Schrauben geschickt in freie Loecher versetzt, laesst ein Holz
 *  nach dem anderen herunterfallen. Der Specht fiebert mit.
 *
 *  SPDX-License-Identifier: Apache-2.0
 *  2026 (c) Johannes Moeller, Syhra
 *
 ***********************************************************************/

/* So liest sich das Programm:
 *   specht.c      diese Datei: Konstanten, Texte, globaler Zustand, ganz
 *                 unten alles, was geruest.nasm aufruft (Game...)
 *   srlogik.c     der Spielablauf: Zuege, Zurueck, Tipp, Eingaben
 *   srphysik.c    Schrauben und Hoelzer: pendeln, fallen, haengen bleiben
 *   srbeweg.c     Specht, Holzwurm, fliegende Schrauben, Konfetti
 *   srbild.c      Wald, Brett und was sich darauf geaendert hat
 *   srtafel.c     Leiste, Knoepfe, Sprechblase und Tafel
 *   srmal.c       Bilder im Speicher zusammensetzen
 *   srton.c       die Klaenge
 *   geruest.nasm  die Verbindung zu GEOS: Nachrichten, Kernelaufrufe,
 *                 Info-Dialog; dazu geos.h
 *   bilder.h      Palette, Nummern und Masse der Bilder (erzeugt)
 *   daten.bin     Bilder, Muster und Bretter (erzeugt); jeder Teil wird
 *                 in SPECHT.GEO eine eigene Ressource
 *
 * Ablauf: geruest.nasm schickt sich selbst immer wieder MSG_TICK. Dort
 * rechnet GameStep() weiter (Step in srlogik.c, 30-mal je Sekunde), danach
 * zeichnet GamePaint() nur die Stellen neu, an denen sich etwas geaendert
 * hat. Maus, Tasten und Menues aendern nur den Zustand.
 *
 * Speicher: Code und Daten liegen zusammen in einem Segment (hoechstens
 * 64 KB), der Stapel in einem anderen. Ein Zeiger auf eine lokale Variable
 * wuerde also ins falsche Segment zeigen. Darum ist hier alles "static",
 * wovon eine Adresse gebraucht wird, auch jedes Feld. Alles Grosse (Bilder,
 * Bretter, Muster, Zeichenflaeche, Verlauf) liegt in eigenen Bloecken, die
 * nur gesperrt sind, solange jemand hineinsieht (KLock, KUnlock).
 *
 * Groesse: Das Spielfeld W x H ist so gross wie das Fenster. Aendert es
 * sich, teilt Layout() alles neu ein. Bilder, Schrift und Abstaende gibt
 * es in fuenf Groessen; Z(v) rechnet um.
 */

#include "geos.h"
#include "bilder.h"

/***********************************************************************
 *              Konstanten
 ***********************************************************************/

#define MIN_W       520         /* kleinstes Spielfeld */
#define MIN_H       272         /* EGA: 640 x 350 */
#define MAX_W       2000        /* groesstes: 16 * W muss in ein sword passen */
#define MAX_H       1880

/* Zeit: 30 Schritte je Sekunde. Alle Zeiten im Programm (Flug, Blinzeln,
 * Sprechblasen) zaehlen solche Schritte. */
#define MAX_CATCHUP 5           /* langsamer Rechner: so viele Schritte je
                                 * Bild nachholen, darueber laeuft es langsamer */
#define SLEEP_AFTER 1500        /* so lange tut niemand etwas: der Specht
                                 * schlaeft ein */
#define FLY_STEPS   11          /* Flug einer Schraube */
#define BACK_STEPS  14          /* Zuruecknehmen eines Zuges */
#define NUM_HIST    60          /* so viele Zuege lassen sich zuruecknehmen */

/* Spielzustand (sMode) */
#define M_TITLE     0
#define M_GAME      1
#define M_OVER      2

/* Tafel (sPanel) */
#define PN_NONE     0
#define PN_TITLE    1
#define PN_LEVELS   2
#define PN_WIN      3
#define LV_COLS     8           /* Auswahl der Bretter: 8 x 6 Felder */
#define LV_ROWS     6
#define LV_W        33
#define LV_H        27

/* Optionen: Bits von sOpts */
#define OPT_SOUND   1
#define OPT_HINTS   2           /* freie Loecher zeigen */
#define OPT_GUESTS  4           /* Holzwurm, Schmetterling, Wolken */

/* Farben (sCol) */
#define COL_16      0           /* 16 GEOS-Farben, Mischtoene gerastert */
#define COL_FULL    1           /* eigene Palette mit 256 Farben als 24-Bit-
                                 * Bitmap, fuer Treiber mit 32K und mehr */

/* Reihen der eigenen Palette (tools/make_sprites.py); 2 .. 8 sind auch die
 * Farben der Hoelzer in daten.bin */
#define CR_GRAY     0
#define CR_MAPLE    1
#define CR_RED      2
#define CR_ORANGE   3
#define CR_YELLOW   4
#define CR_GREEN    5
#define CR_BLUE     6
#define CR_VIOLET   7
#define CR_NUT      8
#define CR_BARK     9
#define CR_STEEL    10
#define CR_GRASS    11
#define CR_SKY      12
#define CR_FIR      13
#define CR_WORM     14
#define CR_FAR      15

/* Was an einem Loch zu sehen ist: Bits in holeMark und holeShown */
/* holeMark beschreibt, was der Spieler an einem Loch sehen soll, holeShown
 * dasselbe fuer das zuletzt gezeichnete Bild (CheckThings). Nur bei einem
 * Unterschied wird neu gezeichnet. Die Bits ab MK_PULSE sind die Groesse
 * des pulsierenden Rings (0 bis 3), kein Schalter. */
#define MK_SCREW    1           /* eine Schraube steckt darin */
#define MK_FREE     2           /* dorthin passt die aufgenommene */
#define MK_TIP      4           /* dorthin zeigt der Tipp */
#define MK_CURSOR   8           /* Auswahl mit den Pfeiltasten */
#define MK_PULSE    4           /* ab diesem Bit: Groesse des Rings, 0 .. 3 */

/* Rechtecke, die GEOS direkt zeichnet: Index in solid */
#define BTN_UNDO    0
#define BTN_TIP     1
#define BTN_DRILL   2
#define BTN_NEW     3
#define NUM_BTN     4
#define SOLID_PANEL 4
#define NUM_SOLID   5

/* Klaenge, Index in sndTab (srton.c) */
#define SND_OUT     0
#define SND_IN      1
#define SND_NO      2
#define SND_KNOCK   3
#define SND_THUD    4
#define SND_PECK    5
#define SND_TIP     6
#define SND_UNDO    7
#define SND_GIGGLE  8
#define SND_STAR    9
#define SND_WIN     10
#define NUM_SND     11

/***********************************************************************
 *              Texte
 ***********************************************************************
 * Umlaute im GEOS-Zeichensatz als Oktalzahl: \212 = ae, \232 = oe,
 * \237 = ue, \247 = scharfes s.
 ***********************************************************************/

static const char StrName[]           = "Schraubenspecht";
/* Leiste oben. An die Stelle von # kommt eine Zahl. */
static const char StrBrett[]          = "Brett ";
static const char StrZuege[]          = "Z\237ge ";
static const char StrZiel[]           = "  Ziel ";
static const char StrMsgNimm[]        = "Klick auf eine Schraube.";
static const char StrMsgLoch[]        = "Und jetzt auf ein freies Loch!";
static const char StrMsgTipp[]        = "Tipp: die leuchtende Schraube in das leuchtende Loch.";
static const char StrMsgAbseits[]     = "Von hier wei\247 ich keinen Weg. Noch einmal Tipp: # zur\237ck.";
static const char StrMsgFest[]        = "Kein Loch ist frei! Nimm einen Zug zur\237ck oder lass bohren.";
static const char StrMsgBohrt[]       = "Der Specht bohrt ein Zusatzloch ...";
static const char StrMsgGebohrt[]     = "Ein Loch mehr! Wohin mit den Schrauben?";
static const char StrMsgZeig[]        = "So geht es (Klick: selbst weitermachen)";
static const char StrMsgFertig[]      = "Alle H\232lzer sind unten!";
/* Knoepfe, moeglichst kurz */
static const char StrZurueck[]        = "Zur\237ck";
static const char StrTipp[]           = "Tipp";
static const char StrBohren[]         = "Bohren";
static const char StrNeu[]            = "Von vorn";
/* Das sagt der Specht; hoechstens 22 Zeichen passen in die Blase */
static const char StrLos1[]           = "Auf geht's!";
static const char StrLos2[]           = "Das schaffst du!";
static const char StrLos3[]           = "Nur nicht verschrauben!";
static const char StrLos4[]           = "Klopf, klopf!";
static const char StrRums[]           = "Rums!";
static const char StrPrima[]          = "Prima!";
static const char StrMoment[]         = "Moment, es wackelt noch!";
static const char StrVielleicht[]     = "Vielleicht so?";
static const char StrHmm[]            = "Hmm ...";
static const char StrOhje[]           = "Oje, alles voll!";
static const char StrHolzDavor[]      = "Da ist Holz davor!";
static const char StrErstSchraube[]   = "Erst eine Schraube!";
static const char StrHierBohren[]     = "Soll ich hier bohren?";
static const char StrSchauZu[]        = "Schau gut zu!";
static const char StrHurra[]          = "Hurra!";
static const char StrKitzelt[]        = "Hihi, das kitzelt!";
static const char StrKicher[]         = "Ein Holzwurm!";
static const char StrZzz[]            = "Zzz ...";
/* Tafeln */
static const char StrWillkommen[]     = "Willkommen!";
static const char StrTitel1[]         = "Versetze die Schrauben, bis alle H\232lzer";
static const char StrTitel2[]         = "heruntergefallen sind. Eine Schraube passt nur,";
static const char StrTitel3[]         = "wo kein Holz im Weg ist.";
static const char StrTitel4[]         = "Klick oder Leertaste: Los geht's!";
static const char StrAuswahl[]        = "Welches Brett soll es sein?";
static const char StrGeschafft[]      = "Geschafft!";
static const char StrZuegeEnde[]      = " Z\237ge (Ziel: ";
static const char StrPerfekt[]        = "Besser geht es kaum.";
static const char StrOhneHilfe[]      = "Drei Sterne gibt es ohne Tipp und Bohren.";
static const char StrKuerzer[]        = "Drei Sterne gibt es mit weniger Z\237gen.";
static const char StrGezeigt[]        = "Sterne gibt es, wenn du es selbst schaffst.";
static const char StrJetztDu[]        = "Klick: Jetzt bist du dran!";
static const char StrWeiter[]         = "Klick: n\212chstes Brett";
static const char StrAlle[]           = "Das war das letzte Brett!";
/* Hinweise nach einem Menuepunkt */
static const char StrToeneAn[]       = "T\232ne an";
static const char StrToeneAus[]      = "T\232ne aus";
static const char StrLochAn[]        = "Freie L\232cher zeigen: an";
static const char StrLochAus[]       = "Freie L\232cher zeigen: aus";
static const char StrGastAn[]        = "Holzwurm, Schmetterling und Wolken: an";
static const char StrGastAus[]       = "Holzwurm, Schmetterling und Wolken: aus";
static const char StrFarb16[]        = "16 Farben";
static const char StrFarbViel[]      = "Viele Farben (f\237r Treiber mit 64K und mehr)";

/***********************************************************************
 *              Globaler Zustand
 ***********************************************************************/

/* Speicherbloecke der Ressourcen aus daten.bin, siehe GameInit */
static word    sRes[NUM_RES];

/* Orte auf dem Bild in 1/16 Bildpunkt, damit alles glatt laeuft */
#define FIX(v)      ((sword) ((v) * 16))    /* Punkte -> 1/16 */
#define PIX(v)      ((sword) ((v) >> 4))    /* 1/16 -> Punkte */

/* Massstab: szi waehlt eine der fuenf Bildgroessen, sz ist derselbe Massstab
 * in Achteln fuer Z(). Alle festen Masse sind fuer 1fach (sz = 8) angegeben.
 * Tafeln werden nie kleiner als 1fach, weil Berkeley bei 10 Punkt endet;
 * sie rechnen mit ZP(). SPR_W und Verwandte holen Breite, Hoehe und
 * Bezugspunkt eines Bildes in der jetzigen Groesse. */
static word    szi = 1;
static sword   sz = 8, pz = 8;
#define Z(v)        ((sword) ((sword) (v) * sz / 8))
#define ZP(v)       ((sword) ((sword) (v) * pz / 8))
#define SPR_W(n)    ((sword) sprSize[szi][n][0])
#define SPR_H(n)    ((sword) sprSize[szi][n][1])
#define SPR_X(n)    ((sword) sprSize[szi][n][2])    /* Bezugspunkt */
#define SPR_Y(n)    ((sword) sprSize[szi][n][3])

/* Rechteck; rechts und unten gehoeren nicht mehr dazu */
typedef struct {
    sword l, t, r, b;
} Box;
#define OVERLAP(l1, t1, r1, b1, l2, t2, r2, b2) \
    ((l1) < (r2) && (l2) < (r1) && (t1) < (b2) && (t2) < (b1))

/* Etwas Bewegliches: wo steht es gerade auf dem Bildschirm? */
typedef struct {
    Boolean on;
    Box     box;
} Shown;

/* Groesse des Spielfelds und die Aufteilung daraus, siehe Layout */
static sword   W = MIN_W, H = MIN_H;
static sword   sLaidW, sLaidH;              /* dafuer wurde gerechnet, 0 = nie */
static sword   hudH;                        /* Hoehe der Leiste */
static sword   brdX, brdY;                  /* Nullpunkt des Bretts */
static sword   brdL, brdT, brdR, brdB;      /* das sichtbare Brett */
static sword   trunkL;                      /* linke Kante des Baumstamms */
static sword   perchX, perchY;              /* hier sitzt der Specht */
static sword   bubL, bubT, bubR, bubB;      /* Sprechblase ohne Spitze */
static Box     solid[NUM_SOLID];            /* Knoepfe und Tafel */

#include "srphysik.c"

/* ---------- Spielstand; steht so auch in SPECHT.SAV ---------- */

#define SAVE_VERSION 1
typedef struct {
    byte    version;            /* SAVE_VERSION */
    byte    level;              /* zuletzt gespieltes Brett, ab 0 */
    byte    stars[NUM_LEVELS];  /* 0 = noch nicht geschafft, sonst 1 .. 3 */
} Save;
/* Zuletzt gespieltes Brett und Sterne je Brett. SAVE_VERSION schuetzt vor
 * einer alten, anders aufgebauten Datei. */
static Save    sSave;

/* ---------- Bewegliche Dinge ---------- */

/* Loecher des Bretts */
static byte    holeMark[MAX_HOLES];         /* MK_...: was leuchtet */
static byte    holeAir[MAX_HOLES];          /* seine Schraube ist in der Luft */
static byte    holeTurn[MAX_HOLES];         /* Drehbild des Kopfes, 0 .. 5 */
static byte    holeSpin[MAX_HOLES];         /* dreht sich noch so lange */
static byte    holeShown[MAX_HOLES], turnShown[MAX_HOLES];  /* auf dem Bild */

/* Hoelzer: wo und wie sie auf dem Bildschirm stehen (srbild.c) */
static Box     plankBox[MAX_PLANKS];       /* so viel bedeckt es samt Schatten */
static struct {
    byte    on;
    sword   x, y;
    word    a;
} plankSeen[MAX_PLANKS];
static byte    plankWas[MAX_PLANKS];        /* war im letzten Schritt noch da */

/* Schrauben in der Luft; flights[FL_HELD] ist die aufgenommene */
#define NUM_FLIGHTS 5
#define FL_HELD     0
typedef struct {
    Boolean on;
    byte    to;                 /* Zielloch */
    byte    turn;               /* Drehbild */
    word    t;
    sword   x, y, z;            /* Punkt auf dem Brett darunter, Hoehe */
    sword   sx, sy, sz;         /* Anfang */
    Shown   shown;
} Flight;
/* flights[FL_HELD] ist die aufgenommene Schraube ueber ihrem Loch, die
 * anderen fliegen zu einem Zielloch. Fuer die Physik steckt eine Schraube
 * schon im neuen Loch, sobald der Zug gilt (DoMove), auch wenn sie auf dem
 * Bild noch unterwegs ist; holeAir merkt sich diese Zwischenzeit. */
static Flight  flights[NUM_FLIGHTS];

/* Der Specht */
static struct {
    byte    mode;               /* BM_... */
    byte    pic;                /* Bild SP_... */
    byte    eye, beak;          /* Bilder ab SP_EYE_L, SP_BEAK_N */
    byte    mood;               /* MD_... */
    word    moodT;              /* so lange noch; 0 = bis auf weiteres */
    word    t;
    sword   x, y, hop;          /* Bezugspunkt des Bildes */
    Boolean moved, face;        /* neu zeichnen: alles, nur das Gesicht */
    Shown   shown;
} bird;
#define BM_SIT      0           /* sitzt auf dem Ast */
#define BM_GO       1           /* fliegt zum Brett */
#define BM_PECK     2           /* bohrt */
#define BM_BACK     3           /* fliegt heim */
#define EY_LEFT     0
#define EY_FRONT    1
#define EY_RIGHT    2
#define EY_DOWN     3
#define EY_UP       4
#define EY_CLOSED   5
#define EY_HAPPY    6
#define EY_SAD      7
#define MD_NONE     0
#define MD_HAPPY    1
#define MD_SAD      2
#define MD_CHEER    3
#define MD_SLEEP    4

/* Der Holzwurm schaut manchmal aus einem Loch */
static struct {
    Boolean on, moved;
    byte    hole, pic;          /* Bild ab SP_WORM0 */
    word    t, wait, laugh;
    Shown   shown;
} worm = { FALSE, FALSE, 0, 0, 0, 240 };

/* Schmetterling */
static struct {
    Boolean on;
    byte    dir;                /* Fluegelstellung */
    word    t, wait;
    sword   x, y;               /* 1/16 Punkt */
    sword   ground;             /* mittlere Hoehe im Fenster */
    Shown   shown;
} fly = { FALSE, 0, 0, 300 };

/* Wolken, Huegel, Tannen, Blumen */
#define NUM_CLOUDS  3
static struct {
    byte    kind;
    sword   x, y;
    Boolean moved;
} clouds[NUM_CLOUDS];
typedef struct {
    sword   x, y, rx, ry;       /* Mitte und Halbachsen */
} Hill;
static Hill    hills[3];
#define NUM_FIRS    6
#define NUM_DECO    14
typedef struct {
    byte    kind;
    sword   x, y;
} Deco;
static Deco    firs[NUM_FIRS], deco[NUM_DECO];
static word    sDecoN;
static sword   grassY, sunX, sunY;

/* Sterne, Konfetti und Spaene, Staub */
#define NUM_STARS   12
typedef struct {
    Boolean on;
    byte    size;               /* Bild SP_STAR0 + size */
    word    t;                  /* so lange noch */
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    Shown   shown;
} Star;
static Star    stars[NUM_STARS];

#define NUM_BITS    30
#define NUM_CONFETTI 6          /* Farben 0 .. 5 Konfetti, ab 6 Holzspaene */
#define NUM_BITCOL  9
typedef struct {
    Boolean on;
    byte    col;
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    word    turn, spin;         /* Winkel und Drehung je Schritt */
    Shown   shown;
} Bit;
static Bit     bits[NUM_BITS];

#define NUM_PUFFS   6
typedef struct {
    Boolean on;
    word    t;
    sword   x, y;               /* Bildpunkte */
    Shown   shown;
} Puff;
static Puff    puffs[NUM_PUFFS];

/* ---------- Ablauf ---------- */

/* Der Ablaufzustand: sMode (Titel, Spiel, geschafft), sLevel und sMoves,
 * sSel fuer die aufgenommene Schraube (Loch plus 1, damit 0 "keine" heisst).
 * sHelped und sShow entscheiden ueber die Sterne, sIdle zaehlt die Schritte
 * ohne Eingabe, bis der Specht einschlaeft. */
static byte    sMode = M_TITLE;
static word    sClock;                      /* Schritte seit dem Start */
static word    sEndT;                       /* Schritte seit dem Sieg */
static word    sIdle;                       /* so lange tat niemand etwas */
static word    sLevel;                      /* Brett, ab 0 */
static word    sMoves;
static byte    sStarsNow;                   /* Sterne fuer dieses Mal */
static Boolean sHelped;                     /* Tipp oder Bohrer benutzt */
static word    sSel;                        /* aufgenommene Schraube: Loch + 1 */
static word    sPick;                       /* Auswahl der Bretter */

/* gepruefte Loesung: von, nach, danach noch uebrige Hoelzer */
#define MAX_SOL     48
static byte    sSol[MAX_SOL][3];
static word    sSolN;
static byte    sTip[2];                     /* Tipp: von, nach */
static word    sTipT;                       /* leuchtet noch so lange */
static Boolean sWarned;                     /* schon gesagt: kein Weg */
static Boolean sShow;                       /* Loesung wird vorgefuehrt */
static word    sShowT;

/* Verlauf zum Zuruecknehmen: Lage vor jedem Zug, im Block sHistMem */
typedef struct {
    byte    on, nPin;
    sdword  x, y, ang;
    byte    pin[MAX_PH];
} PlankState;
typedef struct {
    byte    from, to;
    PlankState pl[MAX_PLANKS];
} Hist;
/* Der Verlauf ist zu gross fuer das Datensegment und liegt in einem eigenen
 * Speicherblock mit NUM_HIST Eintraegen. sHistMem wird bei jedem Zugriff
 * kurz gesperrt und gleich wieder freigegeben. 0 = kein Speicher */
static word    sHistMem;
#define HIST_LOCK() ((Hist __far *) MK_FP(KLock(sHistMem), 0))
static word    sHistN;
static Hist    sBack;                       /* dieser wird gerade zurueckgenommen */
static PlankState sBackFrom[MAX_PLANKS];    /* von hier */
static word    sBackT;                      /* so viele Schritte noch */
static word    sRewind;                     /* so viele Zuege noch */

/* ---------- Maus und Tastatur ---------- */

static word    sPress;                      /* gedrueckte Schraube + 1 */
static sword   sFocusX, sFocusY;            /* dorthin schaut der Specht */
static word    sBtnDown;                    /* gedrueckter Knopf + 1 */
static byte    sCursor = NO_HOLE;           /* Auswahl mit den Pfeiltasten */

/* ---------- Zeichnen ---------- */

static byte    sCol = COL_16;               /* COL_... */
static byte    sColAuto = COL_16;           /* was der Bildschirm kann */
static Boolean sFull;                       /* beim naechsten Tick alles neu */
static byte    sHudDirty;                   /* HUD_... */
#define HUD_MSG     1
#define HUD_BUTTON  2
#define HUD_ALL     3
static byte    sPulse;                      /* Takt der Ringe */

static byte    sPanel = PN_TITLE;
static Boolean sPanelNew;                   /* eben erschienen, verschwunden */
static const char *sMsg;                    /* Text in der Leiste */
static word    sMsgNum;                     /* Zahl darin statt # */
static Boolean sMsgLoud;                    /* hervorgehoben */
static const char *sNote;                   /* kurzer Hinweis statt sMsg */
static word    sNoteT;                      /* so viele Schritte noch */
static const char *sBubText;                /* Sprechblase, NULL = keine */
static word    sBubT;
static Boolean sBubNew;
static Shown   sBubShown;

static word    sQuiet;                      /* siehe Snd */
static byte    sOpts = OPT_SOUND | OPT_HINTS | OPT_GUESTS;

/* ---------- Zeit ---------- */

static word    sLastTick;                   /* KTicks beim letzten GameStep */
static sword   sLate;                       /* so weit geht das Spiel nach,
                                             * in 1/100 Schritten */
static word    sSteps;                      /* Schritte im letzten GameStep */
static Boolean sWantMax;                    /* Fenster vergroessern */

/* ---------- Tasten: was kein Zeichen ist, hat oben 0xff ---------- */

#define KEY_BACK    0xff08
#define KEY_ENTER   0xff0d
#define KEY_ESC     0xff1b
#define KEY_F2      0xff81
#define KEY_UP      0xff90
#define KEY_DOWN    0xff91
#define KEY_RIGHT   0xff92
#define KEY_LEFT    0xff93

/* Funktionen, die schon weiter oben gebraucht werden */
static Boolean InCanvas(const Box *b);
static void    PaintPanel(void);
static void    PaintHud(word parts);
static void    PaintSpeech(void);
static Boolean CanButton(word n);
static word    ParMoves(void);
static word    LastOpen(void);
static void    Drilled(void);
static void    SaveAll(void);

#include "srton.c"
#include "srmal.c"
#include "srbild.c"
#include "srtafel.c"
#include "srbeweg.c"
#include "srlogik.c"

/***********************************************************************
 *              Spielstand auf der Platte: GEOWORKS\STATE\SPECHT.SAV
 ***********************************************************************/

#define SAVE_MAGIC  0x5053              /* "SP" */
static struct {
    word    magic;
    byte    opts;
    byte    col, colAuto;       /* gewaehlt; was der Bildschirm damals konnte */
    Save    game;
} sFile;

static void
SaveAll(void)
{
    sFile.magic = SAVE_MAGIC;
    sFile.opts = sOpts;
    sFile.col = sCol;
    sFile.colAuto = sColAuto;
    sFile.game = sSave;
    KSave(&sFile, sizeof(sFile));
}

/* Fehlt die Datei oder passt sie nicht, faengt das Spiel von vorn an */
static void
LoadAll(void)
{
    word i;

    sSave.version = SAVE_VERSION;
    if (KLoad(&sFile, sizeof(sFile)) != sizeof(sFile) || sFile.magic != SAVE_MAGIC ||
        sFile.game.version != SAVE_VERSION || sFile.game.level >= NUM_LEVELS) return;
    for (i = 0; i < NUM_LEVELS; i++) if (sFile.game.stars[i] > 3) return;
    sOpts = sFile.opts;
    sSave = sFile.game;
    /* Die gewaehlten Farben gelten nur, solange der Bildschirmtreiber
     * derselben Art ist */
    if (sFile.colAuto == sColAuto && sFile.col <= COL_FULL) sCol = sFile.col;
}

/***********************************************************************
 *              Von hier an: aufgerufen aus geruest.nasm
 ***********************************************************************/

/***********************************************************************
 *              GameInit
 ***********************************************************************
 * ZWECK:       Programmstart: Farben passend zum Bildschirm, Einstellungen
 *              lesen, das zuletzt gespielte Brett auflegen.
 * AUFGERUFEN:  beim ersten MSG_VIS_DRAW
 ***********************************************************************/
void __cdecl
GameInit(void)
{
    word i, seg;

    for (i = 0; i < NUM_RES; i++) sRes[i] = KResource(FIRST_RES + i);
    InitTones();
    sLastTick = KTicks();
    sSeed = (dword) KRandom() * 40503L + sLastTick;
    sHistMem = KAlloc(NUM_HIST * sizeof(Hist));
    /* Die GEOS.INI verraet, ob der Bildschirmtreiber viele Farben hat. Zum
     * Lesen dient kurz ein Block in der Groesse der Zeichenflaeche. */
    i = KAlloc(CANVAS_MAX + BM_HEAD);
    if (i) {
        seg = KLock(i);
        if (KManyColors(seg, CANVAS_MAX)) sColAuto = COL_FULL;
        KUnlock(i);
        sCanvas = i;
    }
    sCol = sColAuto;
    LoadAll();

    /* Hinter der Titeltafel liegt schon das Brett */
    StartLevel(sSave.level);
    sMode = M_TITLE;
    sPanel = PN_TITLE;
    SetMsg(StrName, 0, FALSE);
    sWantMax = TRUE;
}

/***********************************************************************
 *              GameStep
 ***********************************************************************
 * ZWECK:       Der Herzschlag: das Spiel um die vergangene Zeit
 *              weiterrechnen.
 * AUFGERUFEN:  MSG_TICK, etwa 30-mal je Sekunde
 * HINWEIS:     Je Aufruf ein Schritt, das laeuft am gleichmaessigsten.
 *              Die grobe BIOS-Uhr (18,2 je Sekunde) sagt nur, ob das Spiel
 *              nachgeht; dann werden Schritte nachgeholt.
 ***********************************************************************/
word __cdecl
GameStep(void)
{
    word now = KTicks(), d = now - sLastTick, n = 1;

    sLastTick = now;
    if (sWantMax) {
        sWantMax = FALSE;
        KMaximize();
    }
    if (d > 10) d = 10;
    sLate += (sword) d * 165;           /* 1,65 Schritte je Zaehlung, mal 100 */
    if (sLate > 250) n = (word) sLate / 100;
    if (sLate < -250) n = 0;
    if (n > MAX_CATCHUP) {
        n = MAX_CATCHUP;
        sLate = MAX_CATCHUP * 100;
    }
    sLate -= (sword) n * 100;
    sSteps = n;
    while (n--) {
        SndStep();
        Step();
        if (sNoteT && !--sNoteT) sHudDirty |= HUD_MSG;
    }
    return 1;
}

/* RUECKGABE: so viele 1/60 s darf das Programm jetzt schlafen */
word __cdecl
GameSleep(void)
{
    return (sSteps > 1) ? 1 : 2;        /* geht es nach: schnell weiter */
}

/* Groesse des Fensters uebernehmen, in den erlaubten Grenzen */
static void
TakeSize(word w, word h)
{
    W = (w < MIN_W) ? MIN_W : (w > MAX_W) ? MAX_W : (sword) w;
    H = (h < MIN_H) ? MIN_H : (h > MAX_H) ? MAX_H : (sword) h;
    if (W == sLaidW && H == sLaidH) return;
    Layout();
}

/* Nur das Geaenderte zeichnen; w, h = Groesse des Fensters */
void __cdecl
GamePaint(word w, word h)
{
    TakeSize(w, h);
    DrawChanges();
}

/***********************************************************************
 *              GameDraw
 ***********************************************************************
 * ZWECK:       GEOS will einen Teil des Fensters neu gezeichnet haben,
 *              etwa wo eben noch ein Menue offen war.
 * PARAMETER:   w, h        Groesse des Fensters
 *              l, t, r, b  dieser Teil; r und b gehoeren dazu
 * HINWEIS:     GamePaint und GameDraw benutzen dieselben Malfunktionen und
 *              ergeben dasselbe Bild.
 ***********************************************************************/
void __cdecl
GameDraw(word w, word h, sword l, sword t, sword r, sword b)
{
    TakeSize(w, h);
    if (l > r || t > b) return;
    if (sFull && l <= 0 && t <= 0 && r >= (sword) w - 1 && b >= (sword) h - 1) {
        DrawChanges();                  /* ohnehin alles neu */
        return;
    }
    ComposeAround(l, t, r + 1, b + 1, 0);
    PaintSpeech();
    PaintHud(HUD_ALL);
    if (sPanel) PaintPanel();
}

/* Fenster zu oder Symbol: Ruhe, und den Speicher zurueckgeben */
void __cdecl
GameHide(void)
{
    SndOff();
    TexFree();
    CanvasFree();
}

/* Programmende: Lautsprecher aus, Spielstand sichern */
void __cdecl
GameExit(void)
{
    SndOff();
    SaveAll();
}

/***********************************************************************
 *              Maus
 ***********************************************************************/

/* Zeiger bewegt; held = eine Maustaste ist gedrueckt */
void __cdecl
GamePtr(sword x, sword y, word held)
{
    if (!held) {                        /* ausserhalb losgelassen */
        if (sBtnDown) sHudDirty |= HUD_BUTTON;
        sBtnDown = sPress = 0;
    }
    PointAt(x, y);
}

/* Maustaste gedrueckt */
void __cdecl
GameClick(sword x, sword y)
{
    ClickAt(x, y);
}

/* ... und losgelassen */
void __cdecl
GameRelease(sword x, sword y)
{
    ReleaseAt(x, y);
}

/***********************************************************************
 *              Menues
 ***********************************************************************/

/* Option umschalten und zwei Sekunden lang in der Leiste melden */
static void
ToggleOpt(byte opt, const char *on, const char *off)
{
    sOpts ^= opt;
    sNote = (sOpts & opt) ? on : off;
    sNoteT = 60;
    sHudDirty |= HUD_MSG;
    if (!(sOpts & OPT_SOUND)) SndOff();
    if (!(sOpts & OPT_GUESTS)) {
        fly.on = FALSE;
        WormAway();
    }
    SaveAll();
}

/* cmd = MENU_...; dieselben Nummern stehen in geruest.nasm */
#define MENU_LEVELS  0
#define MENU_RESTART 1
#define MENU_UNDO    2
#define MENU_TIP     3
#define MENU_DRILL   4
#define MENU_SHOW    5
#define MENU_FULL    6
#define MENU_SOUND   7
#define MENU_HINTS   8
#define MENU_GUESTS  9
#define MENU_COLORS  10
void __cdecl
GameMenu(word cmd)
{
    sIdle = 0;
    switch (cmd) {
    case MENU_LEVELS:   OpenLevels(); break;
    case MENU_RESTART:  Restart(); break;
    case MENU_UNDO:     TryUndo(); break;
    case MENU_TIP:      TryTip(); break;
    case MENU_DRILL:    TryDrill(); break;
    case MENU_SHOW:     ShowSolution(); break;
    case MENU_FULL:     sWantMax = TRUE; break;
    case MENU_SOUND:    ToggleOpt(OPT_SOUND, StrToeneAn, StrToeneAus); break;
    case MENU_HINTS:    ToggleOpt(OPT_HINTS, StrLochAn, StrLochAus); break;
    case MENU_GUESTS:   ToggleOpt(OPT_GUESTS, StrGastAn, StrGastAus); break;
    case MENU_COLORS:
        sCol ^= COL_FULL;
        sFull = TRUE;
        sNote = (sCol == COL_FULL) ? StrFarbViel : StrFarb16;
        sNoteT = 90;
        CanvasFree();
        SaveAll();
        break;
    }
}

/* Leertaste oder Eingabe */
static void
PressCursor(void)
{
    if (sPanel) PanelOK();
    else if (sCursor != NO_HOLE) PressHole(sCursor);
}

/***********************************************************************
 *              GameKey
 ***********************************************************************
 * ZWECK:       Taste gedrueckt (auch Wiederholung).
 * PARAMETER:   key     Zeichen oder KEY_...
 *              again   0 = erster Druck, sonst Wiederholung
 * RUECKGABE:   1 = verbraucht, 0 = GEOS soll sie auswerten
 * HINWEIS:     Pfeiltasten duerfen sich wiederholen (gedrueckt halten
 *              wandert durch die Loecher), andere Tasten nicht.
 ***********************************************************************/
word __cdecl
GameKey(word key, word again)
{
    sIdle = 0;
    switch (key) {
    case KEY_UP:    MoveCursor(0, -1); return 1;
    case KEY_DOWN:  MoveCursor(0, 1);  return 1;
    case KEY_LEFT:  MoveCursor(-1, 0); return 1;
    case KEY_RIGHT: MoveCursor(1, 0);  return 1;
    }
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (again) return key < 0xff00;
    switch (key) {
    case ' ':
    case KEY_ENTER: PressCursor(); break;
    case KEY_ESC:
        if (sPanel == PN_LEVELS) SetPanel(PN_NONE);
        else if (sSel && !sShow) PressHole(sSel - 1);
        else return 0;
        break;
    case KEY_BACK:
    case 'z':       TryUndo(); break;
    case KEY_F2:
    case 'n':       Restart(); break;
    case 'b':       OpenLevels(); break;
    case 'h':       TryTip(); break;
    case 'd':       TryDrill(); break;
    case 'l':       ShowSolution(); break;
    case 't':       GameMenu(MENU_SOUND); break;
    case 'v':       GameMenu(MENU_FULL); break;
    default:        return 0;
    }
    return 1;
}

#ifdef TEST
/***********************************************************************
 *              Nur fuer tests/run_tests.py (Bau mit -dTEST)
 ***********************************************************************/

/* Adressen, damit der Test in die Variablen sehen kann; Reihenfolge wie
 * dort in VARS */
const void *const testTab[] = {
    &sMode, &sPanel, &wd, &sLevel, &sMoves, &sSel, &sSolN, sSol, &sHistN,
    &sBackT, &sCol, &sOpts, &sSave, &W, &H, &sz, solid, &bird, &sFull, &sShow,
    &sStarsNow, &sPick, &fallEnd, &worm, &sCursor, &sTipT, &sMsg, &sClock
};
/* Lage der Felder, die der Test liest: Anfang und Groesse eines Holzes, darin
 * on, x, y, ang; danach has, drill, drilled und nPlank in wd */
#define OFS(s, f)   ((word) &((s *) 0)->f)
const word testOfs[] = {
    OFS(World, pl), sizeof(Plank), OFS(Plank, on), OFS(Plank, x), OFS(Plank, y),
    OFS(Plank, ang), OFS(World, has), OFS(World, drill), OFS(World, drilled),
    OFS(World, nPlank), OFS(World, nHole)
};
void __cdecl TestLevel(word n) { StartLevel(n); }
word __cdecl TestBlocker(word b) { return Blocker(b); }
word __cdecl TestLeft(void) { return PlanksLeft(); }
word __cdecl TestHoleX(word b) { return HoleX(b); }
word __cdecl TestHoleY(word b) { return HoleY(b); }
/* Zug ohne Bild: Schraube versetzen, rechnen bis alles ruht */
word __cdecl TestMove(word a, word b)
{
    word n;

    if (!wd.has[a] || Blocker(b) != NO_HOLE) return 0;
    MoveScrew(a, b);
    for (n = 1; n < 700; n++) if (!PhysStep()) return n;
    return 0xffff;
}
#endif
