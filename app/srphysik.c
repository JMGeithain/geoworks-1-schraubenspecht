/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srphysik.c  -  Schrauben, Hoelzer und wie sie fallen
 *
 *  Uebernommen aus Schraubenspecht 1.0 fuer FreeGEOS. Die Rechnung muss
 *  Bit fuer Bit dieselbe bleiben, denn die gespeicherten Loesungen der
 *  Bretter haengen davon ab; tests/run_tests.py spielt sie alle nach.
 *
 *  DAS MODELL
 *  Das Brett hat Loecher; in manchen steckt eine Schraube. Ein Holz (Plank)
 *  besteht aus bis zu drei Staeben mit runden Enden (Stroke) oder ist eine
 *  Scheibe / ein Ring. Es hat selbst Loecher.
 *      zwei Schrauben  das Holz sitzt fest
 *      eine            es pendelt um sie
 *      keine           es faellt, prallt an Schrauben ab und rutscht;
 *                      liegt es auf zweien, bleibt es haengen
 *  Hoelzer liegen in Schichten uebereinander und beruehren sich nicht;
 *  eine Schraube dagegen geht durch alle Schichten.
 *
 *  EINHEITEN
 *      Laenge      1/16 Brett-Einheit (das Brett ist 300 x 360)
 *      Ort         1/4096 Einheit, Geschwindigkeit das je Teilschritt
 *      Winkel      2^24 = eine Umdrehung, im Uhrzeigersinn
 *      Richtungen  16384 = 1
 *
 ***********************************************************************/

#define U16(v)      ((sword) ((v) * 16))    /* Einheiten -> 1/16 */

#define MAX_HOLES   32          /* Loecher im Brett */
#define MAX_PLANKS  14
#define MAX_STROKES 3           /* Staebe je Holz */
#define MAX_PH      8           /* Loecher je Holz */
#define NO_HOLE     0xff

/* Die Zahlen hier sind das Spielgefuehl: Schraubenradius, Genauigkeit der
 * Lochlage, Schwerkraft und Reibung. Ihre Herkunft steht nicht im Code; es
 * sind Erfahrungswerte. Wer sie aendert, muss die Bretter neu loesen
 * (tools/loese_neu.sh im FreeGEOS-Projekt), weil die gespeicherten
 * Loesungen von genau dieser Physik abhaengen. */
#define SHAFT       U16(6)      /* Radius des Schraubenschafts */
#define ALIGN_TOL   U16(4)      /* so genau muessen Loecher uebereinander
                                 * liegen, damit die Schraube passt */
#define SUBSTEPS    4           /* Teilschritte je Schritt (30 je Sekunde) */
#define GRAVITY     569         /* je Teilschritt */
#define MAX_V       24576L      /* 6 Einheiten je Teilschritt */
#define MAX_OM      130000L
#define RUB         50L         /* Reibung an der Schraube, je Teilschritt */
#define FALL_END    (430L * 4096)   /* tiefer ist es verschwunden, siehe fallEnd */
#define STILL_STEPS 12          /* so lange ruhig: schlaeft ein */

typedef struct {
    sword x, y;
} Pt;

/* Stab: von (ax, ay) in Richtung (ux, uy) len weit, halbe Breite r.
 * len = 0 ist eine Scheibe. */
typedef struct {
    sword ax, ay, ux, uy, len, r;
} Stroke;

typedef struct {
    /* Aufbau, Koordinaten ab dem Schwerpunkt: */
    byte    color;              /* Farbreihe der Palette */
    byte    nStroke, nHole;
    Stroke  st[MAX_STROKES];
    Pt      hole[MAX_PH];
    sword   ri;                 /* Ring: innerer Radius, sonst 0 */
    sdword  k2;                 /* Traegheitsradius zum Quadrat, Einheiten^2 */
    sword   bound;              /* passt in diesen Kreis */
    /* Lage und Bewegung: */
    Boolean on;                 /* noch da */
    byte    pin[MAX_PH];        /* Loch im Brett, dessen Schraube hier
                                 * durchgeht, oder NO_HOLE */
    byte    nPin;
    sdword  x, y, vx, vy;       /* Schwerpunkt */
    sdword  ang, om;
    sword   cs, sn;             /* Kosinus und Sinus von ang */
    byte    still;              /* Schritte ohne Bewegung */
    sword   refX, refY;         /* Lage zu Beginn der Ruhe */
    word    refA;
    byte    knock;              /* 1 = eben hart angestossen (fuer den Ton) */
} Plank;

typedef struct {
    byte    nHole;
    Pt      hole[MAX_HOLES];
    byte    has[MAX_HOLES];     /* hier steckt eine Schraube */
    byte    drill;              /* dieses Loch bohrt erst der Specht */
    byte    drilled;
    byte    nPlank;             /* 0 = unterste Schicht */
    Plank   pl[MAX_PLANKS];
} World;

static World wd;                /* das Brett, an dem gerade gespielt wird */
static sdword fallEnd = FALL_END;   /* in hohen Fenstern noch tiefer (Layout) */

/***********************************************************************
 *              Rechnen
 ***********************************************************************/

/* Sinus einer Viertelumdrehung in 64 Stufen, 16384 = 1 */
static const sword sinTab[66] = {
    0,402,804,1205,1606,2006,2404,2801,3196,3590,3981,4370,4756,5139,5520,5897,
    6270,6639,7005,7366,7723,8076,8423,8765,9102,9434,9760,10080,10394,10702,11003,11297,
    11585,11866,12140,12406,12665,12916,13160,13395,13623,13842,14053,14256,14449,14635,14811,14978,
    15137,15286,15426,15557,15679,15791,15893,15986,16069,16143,16207,16261,16305,16340,16364,16379,
    16384,16379
};

/* Sinus, a: 65536 = eine Umdrehung */
/* Sinus ohne Gleitkomma: Tabelle einer Viertelumdrehung in 64 Stufen, Rest
 * ist Spiegeln und Zwischenrechnen. Das ist auf jedem Rechner bitgenau
 * gleich, was fuer die Loesungen wichtig ist. Mul8 (geos.h) rechnet
 * a * b / 256. */
static sword
Sin(word a)
{
    word  q = a & 0x7fff, i;
    sword v;

    if (q > 0x4000) q = 0x8000 - q;
    i = q >> 8;
    v = sinTab[i] + Mul8(sinTab[i + 1] - sinTab[i], (sword) (q & 255));
    return (a & 0x8000) ? -v : v;
}
#define Cos(a)      Sin((word) ((a) + 0x4000))

/* Wurzel einer 32-Bit-Zahl */
static word
Root(dword v)
{
    dword r = 0, b = 0x40000000L;

    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else r >>= 1;
        b >>= 2;
    }
    return (word) r;
}

/* (a * b + c * d) / 16384 */
#define DOT14(a, b, c, d)   Dot14((a), (b), (c), (d))      /* geos.h */

/* 1/4096 -> 1/16, also die mittleren zwei der vier Bytes. So geht es auf
 * dem 8086 viel schneller als mit achtmal Schieben. v muss eine Variable
 * sein. */
#define PX16(v)     (*(const sword *) ((const byte *) &(v) + 1))

/* cs und sn sind Kosinus und Sinus des Holzwinkels, nur neu gerechnet,
 * wenn sich der Winkel aendert, weil ToWorld und ToLocal sie fuer jeden
 * Punkt brauchen. Der Winkel selbst steht feiner in ang (2^24 je
 * Umdrehung); fuer cs/sn genuegt das obere Wort. */
static void
Turned(Plank *p)
{
    word a = (word) PX16(p->ang);
    p->cs = Cos(a);
    p->sn = Sin(a);
}

/* Punkt des Holzes -> Brett, und Brett -> Holz */
static void
ToWorld(const Plank *p, sword lx, sword ly, Pt *o)
{
    o->x = PX16(p->x) + DOT14(lx, p->cs, -ly, p->sn);
    o->y = PX16(p->y) + DOT14(lx, p->sn, ly, p->cs);
}
static void
ToLocal(const Plank *p, sword wx, sword wy, Pt *o)
{
    sword dx = wx - PX16(p->x), dy = wy - PX16(p->y);
    o->x = DOT14(dx, p->cs, dy, p->sn);
    o->y = DOT14(-dx, p->sn, dy, p->cs);
}

/***********************************************************************
 *              Touch
 ***********************************************************************
 * ZWECK:       Wie tief steckt ein Kreis (Radius rad) in Stab s?
 * PARAMETER:   lx, ly   Mitte des Kreises, Koordinaten des Holzes
 *              n        bekommt die Richtung, in die das Holz weichen muss
 * RUECKGABE:   Tiefe in 1/16, 0 oder weniger = beruehrt sich nicht
 ***********************************************************************/
/* Die einzige Beruehrungsrechnung: Wie tief steckt ein Kreis
 * (Schraubenschaft) in einem Stab? Neben der Strecke zaehlt der seitliche
 * Abstand, jenseits der Enden der Abstand zum runden Ende. n zeigt immer
 * dorthin, wohin das Holz weichen muss. Beim Ring (ri) ist es umgekehrt:
 * Der Kreis im Loch wird nach innen gedrueckt. */
static sword
Touch(const Plank *p, const Stroke *s, sword lx, sword ly, sword rad, Pt *n)
{
    sword rx = lx - s->ax, ry = ly - s->ay, reach = s->r + rad;
    sword along, side, d;

    if (s->len) {
        along = DOT14(rx, s->ux, ry, s->uy);
        if (along >= 0 && along <= s->len) {
            side = DOT14(-rx, s->uy, ry, s->ux);
            if (side < 0) {
                n->x = -s->uy;
                n->y = s->ux;
                return reach + side;
            }
            n->x = s->uy;
            n->y = -s->ux;
            return reach - side;
        }
        if (along > 0) {                        /* am anderen Ende */
            rx -= Mul14(s->ux, s->len);
            ry -= Mul14(s->uy, s->len);
        }
    }
    if (rx > reach || rx < -reach || ry > reach || ry < -reach) return 0;
    d = (sword) Root((dword) ((sdword) rx * rx + (sdword) ry * ry));
    if (!d) {
        n->x = 0;
        n->y = -16384;
        return p->ri ? 0 : reach;
    }
    n->x = (sword) (((sdword) rx << 14) / d);
    n->y = (sword) (((sdword) ry << 14) / d);
    if (p->ri && d < (s->r + p->ri) / 2) return d + rad - p->ri;  /* im Ring */
    n->x = -n->x;
    n->y = -n->y;
    return reach - d;
}

/***********************************************************************
 *              Bewegung
 ***********************************************************************/

/* Schwerpunkt so legen, dass Holzloch h genau auf der Schraube b sitzt */
/* HangOn setzt den Schwerpunkt so, dass Holzloch h genau auf Schraube b
 * sitzt. Ein pendelndes Holz wird nach jedem Winkelschritt damit wieder an
 * seine Schraube geheftet, statt den Ort frei mitzurechnen; so loest es
 * sich nie von ihr. */
static void
HangOn(Plank *p, word h, word b)
{
    p->x = ((sdword) (wd.hole[b].x - DOT14(p->hole[h].x, p->cs, -p->hole[h].y, p->sn))) << 8;
    p->y = ((sdword) (wd.hole[b].y - DOT14(p->hole[h].x, p->sn, p->hole[h].y, p->cs))) << 8;
}

static sdword
Clamp(sdword v, sdword m)
{
    return (v > m) ? m : (v < -m) ? -m : v;
}

/* Alle Schrauben, an die das Holz stoesst: abprallen und herausschieben.
 * h = Holzloch, um das es pendelt, oder NO_HOLE im freien Fall */
/* Bounce prueft nach jedem Teilschritt alle Schrauben, die das Holz
 * erreichen kann (bound ist der grobe Vorfilter). Pendelnd kann es nur am
 * Winkel zurueckfedern oder stehen bleiben; frei fallend bekommt es einen
 * Stoss, dessen Drehanteil vom Hebelarm lev und der Traegheit k2 abhaengt.
 * Die Schwellen 1700 und 3000 trennen Anlehnen, Abprallen und hoerbares
 * Anstossen (knock); es sind abgestimmte Erfahrungswerte. */
static void
Bounce(Plank *p, word idx, word h)
{
    word   i, k, s;
    sword  dx, dy, pen, lev, nx, ny, lim = p->bound + SHAFT;
    sdword vn, j;
    static Pt l, n;

    for (i = 0; i < wd.nHole; i++) {
        if (!wd.has[i]) continue;
        dx = wd.hole[i].x - PX16(p->x);
        dy = wd.hole[i].y - PX16(p->y);
        if (dx > lim || dx < -lim || dy > lim || dy < -lim) continue;
        for (k = 0; k < p->nHole && p->pin[k] != i; k++) ;
        if (k < p->nHole) continue;             /* steckt darin */
        for (s = 0; s < p->nStroke; s++) {
            ToLocal(p, wd.hole[i].x, wd.hole[i].y, &l);
            pen = Touch(p, &p->st[s], l.x, l.y, SHAFT, &n);
            if (pen <= 0) continue;
            /* Hebelarm um den Schwerpunkt oder die Schraube */
            if (h != NO_HOLE) {
                l.x -= p->hole[h].x;
                l.y -= p->hole[h].y;
            }
            lev = DOT14(l.x, n.y, -l.y, n.x);
            if (h != NO_HOLE) {
                if (lev < 32 && lev > -32) continue;
                vn = p->om * lev / 10430;
                if (vn < 0) {
                    if (vn < -3000) p->knock = 1;
                    p->om = (vn < -1700) ? -p->om / 3 : 0;
                }
                if (pen > 64) pen = 64;
                p->ang = (p->ang + (sdword) pen * 2670177L / lev) & 0xffffffL;
                Turned(p);
                HangOn(p, h, p->pin[h]);
                continue;
            }
            nx = DOT14(n.x, p->cs, -n.y, p->sn);
            ny = DOT14(n.x, p->sn, n.y, p->cs);
            vn = ((p->vx * nx) >> 14) + ((p->vy * ny) >> 14) + p->om * lev / 10430;
            if (vn < 0) {
                if (vn < -3000) p->knock = 1;
                j = -vn;
                if (vn < -1700) j += j / 4;
                j = j * 256 / (256 + (sdword) lev * lev / p->k2);
                p->vx += (j * nx) >> 14;
                p->vy += (j * ny) >> 14;
                p->om = Clamp(p->om + j * lev / p->k2 * 41, MAX_OM);
            }
            /* genau auf der Spitze balancieren gibt es nicht */
            if (lev < 16 && lev > -16 && ny < 0) p->om += (idx & 1) ? 1500 : -1500;
            p->x += ((sdword) pen * nx) >> 6;
            p->y += ((sdword) pen * ny) >> 6;
        }
    }
}

/* Ein Teilschritt fuer ein Holz */
/* Ein Teilschritt, zwei Arten: An einer Schraube ist das Holz ein Pendel,
 * Schwerkraft wirkt als Drehmoment, Luft- und Schraubenreibung bringen es
 * zur Ruhe. Ohne Schraube faellt es frei mit begrenzter Geschwindigkeit,
 * damit es in einem Teilschritt keine Schraube ueberspringen kann, ohne
 * Bounce zu bemerken. */
static void
MovePlank(Plank *p, word idx)
{
    word   h;
    sword  dx, dy;
    sdword k;

    if (p->nPin == 1) {                         /* Pendel */
        for (h = 0; p->pin[h] == NO_HOLE; h++) ;
        dx = -DOT14(p->hole[h].x, p->cs, -p->hole[h].y, p->sn);
        dy = -DOT14(p->hole[h].x, p->sn, p->hole[h].y, p->cs);
        /* steht es genau auf dem Kopf, kippt es trotzdem */
        if (dy < -16 && dx < 32 && dx > -32) dx = (idx & 1) ? 32 : -32;
        k = p->k2 + (((sdword) p->hole[h].x * p->hole[h].x +
                      (sdword) p->hole[h].y * p->hole[h].y) >> 8);
        p->om += 23200L * dx / k;
        /* Luft und Reibung an der Schraube, damit es bald haengt */
        p->om -= p->om / 40;
        if (p->om > RUB) p->om -= RUB;
        else if (p->om < -RUB) p->om += RUB;
        else p->om = 0;
        p->om = Clamp(p->om, MAX_OM);
        p->ang = (p->ang + p->om) & 0xffffffL;
        Turned(p);
        HangOn(p, h, p->pin[h]);
        Bounce(p, idx, h);
    } else {                                    /* freier Fall */
        p->vy = Clamp(p->vy + GRAVITY, MAX_V);
        p->vx = Clamp(p->vx, MAX_V);
        p->om -= p->om / 256;
        p->x += p->vx;
        p->y += p->vy;
        p->ang = (p->ang + p->om) & 0xffffffL;
        Turned(p);
        Bounce(p, idx, NO_HOLE);
        if (p->y - ((sdword) p->bound << 8) > fallEnd) p->on = FALSE;
    }
}

/* Ein Schritt (1/30 Sekunde) fuer alles.
 * RUECKGABE: TRUE = es bewegt sich noch etwas */
/* SUBSTEPS Teilschritte je Spielschritt halten Stosse stabil, ohne dass
 * das Spiel schneller laufen muss. Ein Holz schlaeft ein (still), wenn es
 * sich STILL_STEPS Schritte lang kaum bewegt hat; schlafende und
 * festgeschraubte Hoelzer kosten dann keine Rechenzeit. */
static Boolean
PhysStep(void)
{
    Plank  *p;
    word    i, s;
    sword   x, y;
    word    a;
    Boolean busy = FALSE;

    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        if (!p->on || p->nPin > 1 || p->still >= STILL_STEPS) continue;
        for (s = 0; s < SUBSTEPS && p->on; s++) MovePlank(p, i);
        x = PX16(p->x) - p->refX;
        y = PX16(p->y) - p->refY;
        a = (word) PX16(p->ang) - p->refA + 60;
        if (x > 8 || x < -8 || y > 8 || y < -8 || a > 120) {
            p->refX = PX16(p->x);
            p->refY = PX16(p->y);
            p->refA = (word) PX16(p->ang);
            p->still = 0;
        } else if (++p->still == STILL_STEPS) {
            p->vx = p->vy = p->om = 0;
        }
        busy = TRUE;
    }
    return busy;
}

static Boolean
IsCalm(void)
{
    word i;

    for (i = 0; i < wd.nPlank; i++) {
        if (wd.pl[i].on && wd.pl[i].nPin < 2 && wd.pl[i].still < STILL_STEPS) return FALSE;
    }
    return TRUE;
}

/***********************************************************************
 *              Schrauben versetzen
 ***********************************************************************/

/* Loch des Holzes p, das ueber dem Brettloch b liegt, oder NO_HOLE */
/* Liegt ein Loch des Holzes ueber Brettloch b, mit ALIGN_TOL Spielraum?
 * Das ist die Regel "eine Schraube passt, wo ein Holzloch genau darueber
 * liegt"; ohne diese Ausnahme versperrte jedes Holz sein eigenes Loch. */
static word
HoleOver(const Plank *p, word b)
{
    static Pt l;
    word  k;
    sword dx, dy;

    ToLocal(p, wd.hole[b].x, wd.hole[b].y, &l);
    for (k = 0; k < p->nHole; k++) {
        dx = l.x - p->hole[k].x;
        dy = l.y - p->hole[k].y;
        if (dx <= ALIGN_TOL && dx >= -ALIGN_TOL && dy <= ALIGN_TOL && dy >= -ALIGN_TOL) return k;
    }
    return NO_HOLE;
}

/***********************************************************************
 *              Blocker
 ***********************************************************************
 * ZWECK:       Passt eine Schraube in das Brettloch b?
 * RUECKGABE:   NO_HOLE = ja; sonst die Nummer des Holzes, das im Weg ist,
 *              oder MAX_PLANKS: belegt oder noch nicht gebohrt
 ***********************************************************************/
/* Die zentrale Regelpruefung fuer einen Zug: Belegt oder noch nicht
 * gebohrt ist sofort Schluss. Sonst darf kein Holz ueber dem Loch liegen,
 * ausser sein eigenes Loch liegt darueber. Geprueft wird mit etwas
 * kleinerem Radius (SHAFT - 16), damit knappe Kanten nicht versperren.
 * Der Rueckgabewert nennt das versperrende Holz. */
static word
Blocker(word b)
{
    const Plank *p;
    word  i, s;
    sword dx, dy, lim;
    static Pt l, n;

    if (wd.has[b] || (b == wd.drill && !wd.drilled)) return MAX_PLANKS;
    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        if (!p->on) continue;
        dx = wd.hole[b].x - PX16(p->x);
        dy = wd.hole[b].y - PX16(p->y);
        lim = p->bound + SHAFT;
        if (dx > lim || dx < -lim || dy > lim || dy < -lim) continue;
        if (HoleOver(p, b) != NO_HOLE) continue;
        ToLocal(p, wd.hole[b].x, wd.hole[b].y, &l);
        for (s = 0; s < p->nStroke; s++) {
            if (Touch(p, &p->st[s], l.x, l.y, SHAFT - 16, &n) > 0) return i;
        }
    }
    return NO_HOLE;
}

/* Hoelzer aufwecken; eins, das nur noch an einer Schraube haengt, genau
 * auf sie setzen */
/* Nach jedem Schraubenwechsel wachen alle Hoelzer auf: Auch ein
 * unberuehrtes koennte durch ein fallendes Nachbarholz seine Lage aendern
 * muessen, und ein schlafendes Pendel wird erst wieder genau auf seine
 * Schraube gesetzt. */
static void
WakeAll(void)
{
    Plank *p;
    word   i, h;

    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        if (!p->on) continue;
        p->still = 0;
        if (p->nPin != 1) continue;
        for (h = 0; p->pin[h] == NO_HOLE; h++) ;
        HangOn(p, h, p->pin[h]);
    }
}

/* Schraube aus Loch a nach b. Vorher mit Blocker pruefen! */
/* Der eigentliche Zug in der Physik: Schraube von a nach b, alle Hoelzer
 * neu zuordnen. Erst den neuen Halt eintragen und das Holz anhalten, dann
 * den alten loeschen, damit ein Holz nie kurzzeitig als frei gilt. Danach
 * wachen alle auf und pendeln oder fallen weiter. */
static void
MoveScrew(word a, word b)
{
    Plank *p;
    word   i, k;

    wd.has[a] = FALSE;
    wd.has[b] = TRUE;
    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        if (!p->on) continue;
        k = HoleOver(p, b);
        if (k != NO_HOLE && p->pin[k] == NO_HOLE) {
            p->pin[k] = (byte) b;
            p->nPin++;
            p->vx = p->vy = p->om = 0;
        }
        for (k = 0; k < p->nHole; k++) {
            if (p->pin[k] == a) {
                p->pin[k] = NO_HOLE;
                p->nPin--;
            }
        }
    }
    WakeAll();
}

static word
PlanksLeft(void)
{
    word i, n = 0;

    for (i = 0; i < wd.nPlank; i++) if (wd.pl[i].on) n++;
    return n;
}

/***********************************************************************
 *              LoadLevel
 ***********************************************************************
 * ZWECK:       Ein Brett aus seiner Beschreibung aufbauen.
 * PARAMETER:   d   Bytes, aus app/daten.bin:
 *                  Anzahl Punkte, davon Loecher, Nummer des Bohrlochs
 *                  je Punkt x, y in halben Einheiten
 *                  je Loch 1 = Schraube
 *                  Anzahl Hoelzer, je Holz:
 *                      Farbe, Art (Radius innen, 0 = kein Ring)
 *                      Schwerpunkt x, y (je 2 Bytes, 1/16, unteres zuerst)
 *                      Traegheit (2 Bytes)
 *                      Anzahl Staebe, je Stab: Punkt, Punkt, Radius
 *                      Anzahl Loecher, je Loch: Nummer
 * RUECKGABE:   Zeiger hinter das letzte Byte (dort steht die Loesung)
 ***********************************************************************/
/* Die kompakte Brettbeschreibung lesen: Punkte einmal, dann Loecher,
 * Schrauben und Hoelzer als Nummern dieser Punkte. Daraus werden Staebe
 * mit Richtung und Laenge, der Umkreis bound als Vorfilter und die
 * Anfangszuordnung der Schrauben. Rueckgabe ist der Zeiger auf die Loesung
 * hinter dem Brett. */
static const byte __far *
LoadLevel(const byte __far *d)
{
    static Pt pt[MAX_HOLES + 24];
    Plank  *p;
    Stroke *s;
    word    n, i, k, a, b;
    sword   cx, cy, x, y;
    word    reach;

    n = *d++;
    wd.nHole = *d++;
    wd.drill = *d++;
    wd.drilled = FALSE;
    for (i = 0; i < n; i++, d += 2) {
        pt[i].x = (sword) d[0] * 32;
        pt[i].y = (sword) d[1] * 32;
    }
    for (i = 0; i < wd.nHole; i++) {
        wd.hole[i] = pt[i];
        wd.has[i] = *d++;
    }
    wd.nPlank = *d++;
    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        p->color = *d++;
        p->ri = (sword) *d++ * 16;
        cx = (sword) (d[0] | ((word) d[1] << 8));
        cy = (sword) (d[2] | ((word) d[3] << 8));
        p->k2 = (sdword) (d[4] | ((word) d[5] << 8));
        d += 6;
        p->nStroke = *d++;
        p->bound = 0;
        for (k = 0; k < p->nStroke; k++, d += 3) {
            s = &p->st[k];
            a = d[0];
            b = d[1];
            s->ax = pt[a].x - cx;
            s->ay = pt[a].y - cy;
            s->r = (sword) d[2] * 16;
            x = pt[b].x - pt[a].x;
            y = pt[b].y - pt[a].y;
            s->len = (sword) Root((dword) ((sdword) x * x + (sdword) y * y));
            s->ux = 16384;
            s->uy = 0;
            if (s->len) {
                s->ux = (sword) (((sdword) x << 14) / s->len);
                s->uy = (sword) (((sdword) y << 14) / s->len);
            }
            reach = Root((dword) ((sdword) s->ax * s->ax + (sdword) s->ay * s->ay)) + s->r;
            if ((sword) reach > p->bound) p->bound = (sword) reach;
            x = pt[b].x - cx;
            y = pt[b].y - cy;
            reach = Root((dword) ((sdword) x * x + (sdword) y * y)) + s->r;
            if ((sword) reach > p->bound) p->bound = (sword) reach;
        }
        p->bound += 16;
        p->nHole = *d++;
        p->nPin = 0;
        for (k = 0; k < p->nHole; k++) {
            a = *d++;
            p->hole[k].x = pt[a].x - cx;
            p->hole[k].y = pt[a].y - cy;
            p->pin[k] = wd.has[a] ? (byte) a : NO_HOLE;
            if (wd.has[a]) p->nPin++;
        }
        p->on = TRUE;
        p->x = (sdword) cx << 8;
        p->y = (sdword) cy << 8;
        p->vx = p->vy = p->om = p->ang = 0;
        p->still = 0;
        p->refX = p->refY = 0;
        p->refA = 0;
        p->knock = 0;
        Turned(p);
    }
    return d;
}
