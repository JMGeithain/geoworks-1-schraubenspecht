/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     geos.h  -  Typen, Farben und Funktionen aus geruest.nasm
 *
 ***********************************************************************/

typedef unsigned char   byte;
typedef signed char     sbyte;
typedef unsigned int    word;
typedef int             sword;
typedef unsigned long   dword;
typedef long            sdword;
typedef unsigned char   Boolean;
#define TRUE    1
#define FALSE   0
#define NULL    0

#define MK_FP(s, o)     ((s):>((void __based(void) *)(o)))

/* Die 16 Standardfarben von GEOS */
#define C_BLACK         0
#define C_BLUE          1
#define C_GREEN         2
#define C_CYAN          3
#define C_RED           4
#define C_VIOLET        5
#define C_BROWN         6
#define C_LIGHT_GRAY    7
#define C_DARK_GRAY     8
#define C_LIGHT_BLUE    9
#define C_LIGHT_GREEN   10
#define C_LIGHT_CYAN    11
#define C_LIGHT_RED     12
#define C_LIGHT_VIOLET  13
#define C_YELLOW        14
#define C_WHITE         15

/* ---------- GEOS-Aufrufe (geruest.nasm). Gezeichnet wird in das Fenster,
 * das geruest.nasm vor GameDraw und GamePaint geoeffnet hat. ---------- */

void __cdecl KAreaColor(word col);
void __cdecl KTextColor(word col);
/* Rechteck; r und b gehoeren mit dazu */
void __cdecl KFillRect(sword l, sword t, sword r, sword b);
void __cdecl KSetFont(word points);             /* Berkeley */
void __cdecl KDrawText(sword x, sword y, const char *s, word len);
/* Bitmap am Anfang des Segments seg zeichnen */
void __cdecl KDrawBitmap(sword x, sword y, word seg);
/* Datei SPECHT.SAV in GEOWORKS\STATE. RUECKGABE: gelesene Bytes, 0 = keine */
word __cdecl KLoad(void *buf, word size);
void __cdecl KSave(const void *buf, word size);
void __cdecl KMaximize(void);                   /* Fenster so gross es geht */
word __cdecl KTicks(void);                      /* BIOS-Uhr, 18,2 je Sekunde */
word __cdecl KRandom(void);                     /* schnell laufender Zaehler */
void __cdecl KSpeaker(word divisor);            /* 1193182 / Hz, 0 = aus */
/* Verschiebbare Speicherbloecke. Zum Hineinsehen sperren; das Ergebnis ist
 * ein Segment und gilt nur bis KUnlock. KAlloc: 0 = kein Speicher */
word __cdecl KAlloc(word size);
word __cdecl KLock(word handle);
void __cdecl KUnlock(word handle);
void __cdecl KFree(word handle);
word __cdecl KResource(word nr);                /* Block der Ressource nr */
word __cdecl KLockRes(word handle);             /* ... sperren, notfalls laden */
/* Steht in der GEOS.INI ein Bildschirmtreiber mit 32K oder mehr Farben?
 * seg = Segment eines Puffers von size Bytes */
word __cdecl KManyColors(word seg, word size);

/* ---------- Schnelle Schleifen (geruest.nasm) ---------- */

/* n Punkte von s: jeder wird zu drei Bytes aus palR, palG, palB */
void __cdecl RowRGB(byte __far *d, const byte __far *s, word n);
/* n Bytes: je zwei Punkte werden ueber die Tabellen hi und lo zu einem */
void __cdecl RowNibbles(byte __far *d, const byte __far *s, word n,
                        const byte *hi, const byte *lo);
/* Kante eines Vielecks in spanLR eintragen, siehe SpanEdge in srmal.c */
void __cdecl EdgeRows(word ofs, word n, sdword pos, sdword step);
/* n Punkte Maserung aus woodSeg ab Stelle u, v (256 = ein Punkt); je Punkt
 * kommen woodDu und woodDv dazu, zur Helligkeit die Farbe woodCol */
void __cdecl WoodRow(byte __far *d, word n, word u, word v);
extern word  woodDu, woodDv, woodSeg;
extern byte  woodCol;

/* Breiten der Schrift Berkeley ab ' ' (berkwidth.inc) */
extern const byte bw10[], bw12[], bw14[], bw18[];

/* ---------- Kleine Assembler-Stuecke, direkt eingesetzt ---------- */

/* n Bytes ab d fuellen: abwechselnd unteres und oberes Byte von pair */
extern void FillPair(byte __far *d, word pair, word n);
#pragma aux FillPair =          \
    "shr cx,1"                  \
    "rep stosw"                 \
    "adc cx,cx"                 \
    "rep stosb"                 \
    parm [es di] [ax] [cx]      \
    modify exact [cx di];

/* n Bytes von s nach d kopieren, vorwaerts */
extern void CopyFwd(byte __far *d, const byte __far *s, word n);
#pragma aux CopyFwd =           \
    "push ds"                   \
    "mov ds,dx"                 \
    "shr cx,1"                  \
    "rep movsw"                 \
    "adc cx,cx"                 \
    "rep movsb"                 \
    "pop ds"                    \
    parm [es di] [dx si] [cx]   \
    modify exact [cx si di];

/* n Bytes ab d durch eine Tabelle mit 256 Eintraegen schicken (Schatten
 * und Leuchten) */
extern void MapBytes(byte __far *d, const byte *tab, word n);
#pragma aux MapBytes =          \
    "next: mov al,es:[di]"      \
    "xlatb"                     \
    "stosb"                     \
    "loop next"                 \
    parm [es di] [bx] [cx]      \
    modify exact [ax cx di];

/* Rechnen mit 32-Bit-Zwischenergebnis, viel schneller als mit sdword: */

/* a * b / 16384, also mal einem Sinus aus srphysik.c */
extern sword Mul14(sword a, sword b);
#pragma aux Mul14 =             \
    "imul dx"                   \
    "shl ax,1"                  \
    "rcl dx,1"                  \
    "shl ax,1"                  \
    "rcl dx,1"                  \
    parm [ax] [dx]              \
    value [dx]                  \
    modify exact [ax dx];

/* (a * b + c * d) / 16384 */
extern sword Dot14(sword a, sword b, sword c, sword d);
#pragma aux Dot14 =             \
    "imul dx"                   \
    "xchg ax,bx"                \
    "mov si,dx"                 \
    "imul cx"                   \
    "add ax,bx"                 \
    "adc dx,si"                 \
    "shl ax,1"                  \
    "rcl dx,1"                  \
    "shl ax,1"                  \
    "rcl dx,1"                  \
    parm [ax] [dx] [bx] [cx]    \
    value [dx]                  \
    modify exact [ax bx dx si];

/* a * b / 256 */
extern sword Mul8(sword a, sword b);
#pragma aux Mul8 =              \
    "imul dx"                   \
    "mov al,ah"                 \
    "mov ah,dl"                 \
    parm [ax] [dx]              \
    value [ax]                  \
    modify exact [ax dx];

/* a * b / 8 */
extern sword MulSh3(sword a, sword b);
#pragma aux MulSh3 =            \
    "imul dx"                   \
    "sar dx,1"                  \
    "rcr ax,1"                  \
    "sar dx,1"                  \
    "rcr ax,1"                  \
    "sar dx,1"                  \
    "rcr ax,1"                  \
    parm [ax] [dx]              \
    value [ax]                  \
    modify exact [ax dx];

/* a * b / c ohne Vorzeichen; das Ergebnis muss in ein word passen */
extern word MulDiv(word a, word b, word c);
#pragma aux MulDiv =            \
    "mul dx"                    \
    "div cx"                    \
    parm [ax] [dx] [cx]         \
    value [ax]                  \
    modify exact [ax dx];

/* ---------- Ersatz fuer die C-Bibliothek ---------- */

static void
memset(void *d, byte v, word n)
{
    byte *p = d;
    while (n--) *p++ = v;
}

static void
strcpy(char *d, const char *s)
{
    while ((*d++ = *s++) != 0) ;
}
