/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srmal.c  -  Bilder im Speicher zusammensetzen
 *
 *  Ein Stueck Spielfeld entsteht in einem eigenen Speicherblock, ein Byte
 *  je Punkt, und kommt dann fertig mit GrDrawBitmap auf den Bildschirm.
 *  So flackert nichts.
 *
 *  Ablauf (siehe Compose in srbild.c):
 *      CanvasOpen(l, t, r, b)      Stueck festlegen, Block sperren
 *      FillBox, DrawSprite ...     hineinmalen, Koordinaten des Fensters
 *      CanvasShow()                auf den Bildschirm, Block freigeben
 *
 *  Farben sind Nummern der eigenen Palette (bilder.h): 16 Reihen CR_...
 *  zu 16 Helligkeiten, COL(Reihe, Helligkeit). Erst CanvasShow macht daraus,
 *  was der Bildschirm kann (sCol).
 *
 *  Schraege Hoelzer malt DrawPlank: Jeder Stab wird als Vieleck in Zeilen
 *  zerlegt (SpanCapsule), die Loecher werden ausgespart (EmitRow), und die
 *  Maserung laeuft in Richtung des Stabs mit.
 *
 ***********************************************************************/

#define CANVAS_MAX  44000U      /* groesstes Stueck in Bytes */

#define COL(row, light)     ((row) * 16 + (light))

#define BM_HEAD     6           /* Bitmap-Kopf: Breite, Hoehe, Art */

/* Das Stueck, in das gerade gemalt wird. Die Punkte liegen ausserhalb des
 * Datensegments, darum die weiten Zeiger (__far). */
static word         sCanvas;            /* Speicherblock: Kopf und Punkte */
static word         cvSeg;              /* ... wo er jetzt liegt */
static byte __far  *cvP;                /* erster Punkt */
static sword        cvL, cvT, cvR, cvB; /* Rechteck, r/b ausschliesslich */
static word         cvW;                /* Bytes je Zeile */

/* Anfang der Zeile y, dort die Spalte x */
#define CV_AT(x, y) (cvP + (word) ((y) - cvT) * cvW + (word) ((x) - cvL))

/* Rechteck l..b fuellen; was ausserhalb liegt, wird abgeschnitten */
/* Die Grundoperation: Rechteck auf das Stueck begrenzen und zeilenweise
 * fuellen. Alle anderen Malformen zerlegen sich in solche Zeilen, damit
 * das Abschneiden nur an einer Stelle richtig sein muss. */
static void
FillBox(sword l, sword t, sword r, sword b, byte col)
{
    byte __far *d;
    word  n;

    if (l < cvL) l = cvL;
    if (t < cvT) t = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || t >= b) return;
    n = r - l;
    d = CV_AT(l, t);
    for (; t < b; t++, d += cvW) FillPair(d, col * 0x101, n);
}

/***********************************************************************
 *              Schatten und Leuchten
 ***********************************************************************/

/* Je Farbe: wie sieht sie im Schatten aus, wie angeleuchtet? */
static byte toneTab[2][256];
#define TONE_DARK   0
#define TONE_GLOW   1

/* Schatten und Leuchten als Tabellen ueber alle 256 Farben: Abdunkeln senkt
 * die Helligkeit in derselben Reihe, Leuchten ersetzt durch ein Gelb
 * gleicher Helligkeit. Darum kann ToneSpan ein fertiges Stueck
 * nachtraeglich schattieren. */
static byte hi16[2][256];               /* pal16 mit der Farbe im oberen Nibble */
static void
InitTones(void)
{
    word c, v;

    for (c = 0; c < 256; c++) {
        v = c & 15;
        toneTab[TONE_DARK][c] = (byte) ((c & 0xf0) | (v > 4 ? v - 4 : v / 2));
        toneTab[TONE_GLOW][c] = (byte) COL(CR_YELLOW, 8 + v / 2);
        hi16[0][c] = pal16[0][c] << 4;
        hi16[1][c] = pal16[1][c] << 4;
    }
}

/* Punkte l .. r-1 der Zeile y toenen, auf das Stueck begrenzt */
static void
ToneSpan(sword y, sword l, sword r, word tone)
{
    if (y < cvT || y >= cvB) return;
    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l < r) MapBytes(CV_AT(l, y), toneTab[tone], r - l);
}
static void
ToneBox(sword l, sword t, sword r, sword b, word tone)
{
    for (; t < b; t++) ToneSpan(t, l, r, tone);
}

/* Halbe Breite eines Kreises vom Radius 255 in der Hoehe 0 .. 63 (von 64) */
static const byte circle[64] = {
    255,255,255,255,255,254,254,253,253,252,252,251,250,250,249,248,
    247,246,245,244,242,241,239,238,236,235,233,231,229,227,225,223,
    221,218,216,213,211,208,205,202,199,196,192,189,185,181,177,173,
    169,164,159,154,149,143,137,130,123,116,108,99,89,77,63,45
};

/* Halbe Breite einer Ellipse (rx, ry) in der Hoehe i ueber der Mitte */
static sword
OvalHalf(sword rx, sword ry, sword i)
{
    if (i < 0) i = -i;
    if (i > ry) return 0;
    return (sword) MulDiv(circle[(word) i * 63 / (word) ry], (word) rx, 255);
}

/* Ellipse toenen, Mitte x, y */
static void
ToneOval(sword x, sword y, sword rx, sword ry, word tone)
{
    sword i, w;

    if (ry < 1) return;
    for (i = -ry; i <= ry; i++) {
        if (y + i < cvT || y + i >= cvB) continue;
        w = OvalHalf(rx, ry, i);
        ToneSpan(y + i, x - w, x + w + 1, tone);
    }
}

/* Ring toenen: Kreis vom Radius r ohne den Kreis vom Radius q */
static void
ToneRing(sword x, sword y, sword r, sword q, word tone)
{
    sword i, w, v;

    for (i = -r; i <= r; i++) {
        if (y + i < cvT || y + i >= cvB) continue;
        w = OvalHalf(r, r, i);
        if (i <= -q || i >= q) {
            ToneSpan(y + i, x - w, x + w + 1, tone);
        } else {
            v = OvalHalf(q, q, i);
            ToneSpan(y + i, x - w, x - v, tone);
            ToneSpan(y + i, x + v + 1, x + w + 1, tone);
        }
    }
}

/***********************************************************************
 *              DrawRuns
 ***********************************************************************
 * ZWECK:       Eine Zeile aus Lauflaengen malen, auf das Stueck begrenzt.
 * PARAMETER:   p   die Zeile: Bytes
 *                    0           Ende
 *                    1 .. 63     so viele Punkte ueberspringen
 *                    64 .. 127   n - 63 Punkte in der folgenden Farbe
 *                    128 .. 255  n - 127 einzelne Farben folgen
 *              d   Anfang der Zeile im Stueck
 *              x   wo die Zeile beginnt, ab der linken Kante des Stuecks
 ***********************************************************************/
/* Eine Bildzeile aus Lauflaengen malen: ueberspringen, eine Farbe
 * wiederholen oder einzelne Farben kopieren. Transparenz ist einfach ein
 * ausgelassener Lauf; links und rechts wird abgeschnitten. */
static void
DrawRuns(const byte __far *p, byte __far *d, sword x)
{
    word  k;
    sword n, a, e, w = (sword) cvW;

    while (x < w && (k = *p++) != 0) {
        if (k < 64) {
            x += k;
            continue;
        }
        if (k < 128) {
            n = k - 63;
            a = (x < 0) ? 0 : x;
            e = (x + n > w) ? w : x + n;
            if (a < e) FillPair(d + a, *p * 0x101, e - a);
            p++;
        } else {
            n = k - 127;
            a = (x < 0) ? 0 : x;
            e = (x + n > w) ? w : x + n;
            if (a < e) CopyFwd(d + a, p + (a - x), e - a);
            p += n;
        }
        x += n;
    }
}

/* Ein Bild so malen, dass sein Bezugspunkt auf x, y liegt; der
 * Bilderblock wird nur fuer diesen Aufruf gesperrt. Am Anfang jedes Bildes
 * steht die Lage seiner Zeilen, damit eine Zeile mitten im Bild direkt
 * gefunden wird. */
static void
DrawSprite(word nr, sword x, sword y)
{
    const byte __far *p;
    byte __far *d;
    word        blk;
    sword       t, b;

    x -= SPR_X(nr);
    y -= SPR_Y(nr);
    t = y;
    b = y + SPR_H(nr);
    if (t < cvT) t = cvT;
    if (b > cvB) b = cvB;
    if (t >= b || x >= cvR || x + SPR_W(nr) <= cvL) return;
    blk = sRes[sprRes[szi][nr]];
    p = MK_FP(KLockRes(blk), sprOff[szi][nr]);
    d = cvP + (word) (t - cvT) * cvW;
    for (; t < b; t++) {
        /* am Anfang steht die Lage der Zeilen, je ein Wort */
        DrawRuns(p + ((const word __far *) p)[t - y], d, x - cvL);
        d += cvW;
    }
    KUnlock(blk);
}

/* Rechteck, das Bild nr dabei bedeckt */
static void
SpriteBox(word nr, sword x, sword y, Box *b)
{
    b->l = x - SPR_X(nr);
    b->t = y - SPR_Y(nr);
    b->r = b->l + SPR_W(nr);
    b->b = b->t + SPR_H(nr);
}

/***********************************************************************
 *              Hoelzer in jeder Lage
 ***********************************************************************/

#define MAX_ROWS    480         /* hoechstes Stueck (Compose) samt spanMore */
sword spanLR[2][MAX_ROWS];      /* je Zeile ab cvT; auch geruest.nasm */
#define spanL   spanLR[0]
#define spanR   spanLR[1]
static sword spanT, spanB;                      /* benutzte Zeilen, ab cvT */
static sword spanMore;                          /* so viele unter dem Stueck
                                                 * dazu, siehe EmitShadow */

/* Loecher des Holzes, das gerade gemalt wird: Mitte und Radius */
typedef struct {
    sword x, y, r;
} Cut;
static Cut  cuts[MAX_PH + 1];
static word sCutN;

/* Womit EmitRow malt */
#define INK_COLOR   0           /* inkCol */
#define INK_SHADOW  1           /* abdunkeln, nur auf dem Brett */
#define INK_WOOD    2           /* Maserung in Richtung inkDu, inkDv */
static byte  inkKind, inkCol;
static sword inkX, inkY;        /* hier ist die Maserung bei inkU, inkV */
static word  inkU, inkV;
static sword inkDu, inkDv;      /* 256 = ein Punkt der Maserung */
static word  inkTex;            /* Segment: 64 Zeilen zu 256 Bytes */

/* Halbkreis: Richtungen von -90 bis +90 Grad in 8 Schritten */
static const sword fanC[9] = { 0, 6270, 11585, 15137, 16384, 15137, 11585, 6270, 0 };
static const sword fanS[9] = { -16384, -15137, -11585, -6270, 0, 6270, 11585, 15137, 16384 };

/* Vieleck beginnen: noch keine Zeile belegt */
/* Schraege Hoelzer zeilenweise aufbauen: spanL und spanR merken je Zeile
 * linken und rechten Rand. SpanStart setzt sie auf unmoegliche Werte,
 * SpanEdge traegt jede Kante ein und nimmt Minimum und Maximum. */
static void
SpanStart(sword top, sword bottom)
{
    sword i;

    spanT = (top < cvT) ? 0 : top - cvT;
    if (bottom > cvB + spanMore) bottom = cvB + spanMore;
    spanB = bottom - cvT;
    for (i = spanT; i < spanB; i++) {
        spanL[i] = 32000;
        spanR[i] = -32000;
    }
}

/* Kante des Vielecks, Koordinaten in 1/16 Punkt */
static void
SpanEdge(sword x0, sword y0, sword x1, sword y1)
{
    sword  t, b, i;
    sdword pos, step;

    if (y0 > y1) {
        i = y0; y0 = y1; y1 = i;
        i = x0; x0 = x1; x1 = i;
    }
    t = (y0 + 7) >> 4;                  /* Zeilen, deren Mitte dazwischen liegt */
    b = (y1 + 7) >> 4;
    if (t >= b) return;
    t -= cvT;
    b -= cvT;
    if (b <= spanT || t >= spanB) return;       /* nicht im Stueck */
    step = (((sdword) (x1 - x0)) << 12) / (y1 - y0);        /* 1/4096 je 1/16 */
    pos = ((sdword) x0 << 12) + step * (((t + cvT) << 4) + 8 - y0) + 32768L;
    step <<= 4;
    if (t < spanT) {
        pos += step * (spanT - t);
        t = spanT;
    }
    if (b > spanB) b = spanB;
    EdgeRows((word) t * 2, b - t, pos, step);   /* die Schleife: geruest.nasm */
}

/***********************************************************************
 *              SpanCapsule
 ***********************************************************************
 * ZWECK:       Einen Stab mit runden Enden in Zeilen zerlegen.
 * PARAMETER:   x, y    Anfang in 1/16 Punkt
 *              dx, dy  bis zum Ende (0, 0 = Scheibe)
 *              c, s    Richtung, 16384 = 1
 *              r       halbe Breite in 1/16 Punkt
 ***********************************************************************/
/* Ein Stab ist eine Kapsel: Strecke mit runden Enden. Der Umriss wird als
 * Vieleck aus zwei Halbkreisen zu je acht Schritten aufgebaut und Kante
 * fuer Kante in die Zeilenraender eingetragen. */
static void
SpanCapsule(sword x, sword y, sword dx, sword dy, sword c, sword s, sword r)
{
    sword px, py, lx, ly, fx, fy, x1 = x + dx, y1 = y + dy;
    sword top = (y < y1) ? y : y1, bot = (y < y1) ? y1 : y;
    word  i;

    SpanStart((top - r) >> 4, ((bot + r) >> 4) + 2);
    if (spanT >= spanB) return;
    /* vom Anfang nach hinten, vom Ende nach vorn gewoelbt */
    lx = ly = 0;
    for (i = 0; i <= 8; i++) {
        fx = DOT14(fanC[i], c, -fanS[i], s);
        fy = DOT14(fanC[i], s, fanS[i], c);
        px = x1 + Mul14(fx, r);
        py = y1 + Mul14(fy, r);
        if (i) SpanEdge(lx, ly, px, py);
        lx = px;
        ly = py;
    }
    for (i = 0; i <= 8; i++) {
        fx = DOT14(fanC[i], c, -fanS[i], s);
        fy = DOT14(fanC[i], s, fanS[i], c);
        px = x - Mul14(fx, r);
        py = y - Mul14(fy, r);
        SpanEdge(lx, ly, px, py);
        lx = px;
        ly = py;
    }
    /* zurueck zum ersten Punkt */
    SpanEdge(lx, ly, x1 + Mul14(s, r), y1 - Mul14(c, r));
}

/* Punkte l .. r-1 der Zeile y malen: je nach inkKind als Schatten, in
 * einer Farbe oder als Maserung in Stabrichtung */
static void
EmitPart(sword y, sword l, sword r)
{
    byte __far *d;
    sword w, h;

    if (inkKind == INK_SHADOW) {
        if (l < brdL) l = brdL;
        if (r > brdR) r = brdR;
        ToneSpan(y, l, r, TONE_DARK);
        return;
    }
    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l >= r) return;
    d = CV_AT(l, y);
    if (inkKind == INK_COLOR) {
        FillPair(d, inkCol * 0x101, r - l);
    } else {
        w = l - inkX;
        h = y - inkY;
        /* WoodRow (geruest.nasm) nimmt Schritt und Farbe aus wood... */
        WoodRow(d, r - l, inkU + (word) w * (word) inkDu - (word) h * (word) inkDv,
                inkV + (word) w * (word) inkDv + (word) h * (word) inkDu);
    }
}

/* Eine Zeile eines Holzes malen und die Holzloecher aussparen. Die Luecken
 * dieser Zeile werden von links nach rechts geordnet, gemalt wird dazwischen.
 * (Ohne Rekursion: Der Stapel hat unter GeoWorks 1 nur 2 KB.)
 * RUECKGABE: erst ab dieser Zeile kann wieder ein Loch kommen */
static sword
EmitRow(sword y, sword l, sword r)
{
    static sword gapL[MAX_PH + 1], gapR[MAX_PH + 1];
    word  i, k, n = 0;
    sword w, h, a, e, next = 32000;

    for (k = 0; k < sCutN; k++) {
        h = y - cuts[k].y;
        if (h >= cuts[k].r) continue;
        if (h <= -cuts[k].r) {                  /* kommt erst weiter unten */
            h = cuts[k].y - cuts[k].r + 1;
            if (h < next) next = h;
            continue;
        }
        next = y + 1;
        w = OvalHalf(cuts[k].r, cuts[k].r, h);
        a = cuts[k].x - w;
        e = cuts[k].x + w;
        if (a >= r || e <= l) continue;
        for (i = n++; i && gapL[i - 1] > a; i--) {
            gapL[i] = gapL[i - 1];
            gapR[i] = gapR[i - 1];
        }
        gapL[i] = a;
        gapR[i] = e;
    }
    for (i = 0; i < n; i++) {
        if (l < gapL[i]) EmitPart(y, l, gapL[i]);
        if (gapR[i] > l) l = gapR[i];
    }
    if (l < r) EmitPart(y, l, r);
    return next;
}

/* Alle Zeilen des Vielecks malen */
static void
EmitSpans(void)
{
    sword i, y, l, r, next = -32000;

    for (i = spanT, y = spanT + cvT; i < spanB; i++, y++) {
        l = spanL[i];
        r = spanR[i];
        if (l < cvL) l = cvL;
        if (r > cvR) r = cvR;
        if (l >= r) continue;
        if (y < next) EmitPart(y, l, r);
        else next = EmitRow(y, l, r);
    }
}

/***********************************************************************
 *              EmitShadow
 ***********************************************************************
 * ZWECK:       Den Schatten eines Stabs malen; das Vieleck ist der Stab,
 *              um dx, dy Bildpunkte verschoben.
 * VORGEHEN:    Fast alles davon verdeckt gleich der Stab selbst. Gemalt wird
 *              nur, was links und rechts neben ihm herausschaut. Wo er in
 *              Zeile y liegt, steht im Vieleck dy Zeilen tiefer; darum
 *              reicht es um spanMore Zeilen ueber das Stueck hinaus. In
 *              Zeilen mit einem Holzloch bleibt es beim ganzen Schatten,
 *              denn man sieht ihn durch das Loch.
 ***********************************************************************/
static void
EmitShadow(sword dx, sword dy)
{
    sword i, y, l, r, a, e, last = cvB - cvT;
    word  k;

    i = spanT;
    if (i + cvT < brdT) i = brdT - cvT;
    if (last > brdB - cvT) last = brdB - cvT;
    if (last > spanB) last = spanB;
    for (; i < last; i++) {
        l = spanL[i];
        r = spanR[i];
        if (l < cvL) l = cvL;
        if (r > cvR) r = cvR;
        if (l >= r) continue;
        y = i + cvT;
        for (k = 0; k < sCutN; k++) {           /* Loch oder sein Schatten? */
            a = y - cuts[k].y;
            if (a < cuts[k].r && a > -cuts[k].r - dy) break;
        }
        if (k < sCutN) {
            EmitRow(y, l, r);
            continue;
        }
        if (i + dy < spanB && spanL[i + dy] < spanR[i + dy]) {
            a = spanL[i + dy] - dx;
            e = spanR[i + dy] - dx;
            if (l < a) EmitPart(y, l, (a < r) ? a : r);
            if (l < e) l = e;
        }
        if (l < r) EmitPart(y, l, r);
    }
}

/* Brett-Koordinate in 1/16 Einheit -> Bild in 1/16 Punkt */
#define SCR(v)      MulSh3((v), sz)

/* Loch bei x, y mit Radius r merken, wenn es das Stueck beruehrt (rechts
 * und unten mit Reserve fuer EmitShadow) */
static void
AddCut(sword x, sword y, sword r)
{
    if (x + r < cvL || x - r > cvR + 16 || y + r < cvT || y - r > cvB + 16) return;
    cuts[sCutN].x = x;
    cuts[sCutN].y = y;
    cuts[sCutN++].r = r;
}

/* Loecher des Holzes in Bildpunkten; grow macht sie groesser */
static void
SetCuts(const Plank *p, sword ox, sword oy, sword grow)
{
    word k;
    static Pt q;

    sCutN = 0;
    for (k = 0; k < p->nHole; k++) {
        ToWorld(p, p->hole[k].x, p->hole[k].y, &q);
        AddCut(brdX + ox + ((SCR(q.x) + 8) >> 4), brdY + oy + ((SCR(q.y) + 8) >> 4),
               Z(7) + grow);
    }
    if (p->ri) {
        AddCut(brdX + ox + ((SCR(PX16(p->x)) + 8) >> 4),
               brdY + oy + ((SCR(PX16(p->y)) + 8) >> 4), ((SCR(p->ri) + 8) >> 4) + grow);
    }
}

/* Alle Staebe des Holzes, um (ox, oy) 1/16 Punkte verschoben und um inset
 * schmaler */
static void
Strokes(const Plank *p, sword ox, sword oy, sword inset)
{
    const Stroke *s;
    word  i;
    sword c, d, x, y, r;
    static Pt a;

    for (i = 0, s = p->st; i < p->nStroke; i++, s++) {
        ToWorld(p, s->ax, s->ay, &a);
        a.x = (brdX << 4) + SCR(a.x);
        a.y = (brdY << 4) + SCR(a.y);
        c = DOT14(s->ux, p->cs, -s->uy, p->sn);
        d = DOT14(s->ux, p->sn, s->uy, p->cs);
        x = SCR(Mul14(s->len, c));
        y = SCR(Mul14(s->len, d));
        r = SCR(s->r);
        if (PIX((x < 0 ? a.x + x : a.x) + ox - r) > cvR ||      /* nicht im Stueck */
            PIX((x < 0 ? a.x : a.x + x) + ox + r) < cvL - 1) continue;
        if (inkKind == INK_WOOD) {              /* Maserung laengs */
            inkX = a.x >> 4;
            inkY = a.y >> 4;
            inkDu = c >> 6;
            inkDv = -(d >> 6);
            woodDu = inkDu;
            woodDv = inkDv;
            woodCol = inkCol;
            woodSeg = inkTex;
            inkU = (word) (p->color * 37 + i * 90) << 8;
            inkV = (word) (p->color * 11 + i * 23) << 8;
        }
        SpanCapsule(a.x + ox, a.y + oy, x, y, c, d, r - inset);
        if (inkKind == INK_SHADOW) EmitShadow(ox >> 4, oy >> 4);
        else EmitSpans();
    }
}

/***********************************************************************
 *              DrawPlank
 ***********************************************************************
 * ZWECK:       Ein Holz malen: Schatten, Umriss, dunkle und helle Kante,
 *              Maserung. Licht kommt von links oben.
 ***********************************************************************/
/* Ein Holz in fuenf Lagen: Schatten, dunkler Umriss, dunkle Kante, helle
 * Kante versetzt nach links oben, Maserung. Jede Lage etwas schmaler;
 * daraus entsteht die Dicke, ohne ein drehbares Bild zu brauchen. */
static void
DrawPlank(const Plank *p)
{
    sword e = Z(1) * 16 + 8;                    /* Dicke einer Kante */

    inkKind = INK_SHADOW;
    spanMore = Z(4);
    SetCuts(p, Z(3), Z(4), 0);
    Strokes(p, Z(3) * 16, Z(4) * 16, 0);
    spanMore = 0;
    inkKind = INK_COLOR;
    inkCol = COL(CR_BARK, 1);
    SetCuts(p, 0, 0, 0);
    Strokes(p, 0, 0, 0);
    inkCol = COL(p->color, 4);
    SetCuts(p, 0, 0, Z(1));
    Strokes(p, 0, 0, e);
    inkCol = COL(p->color, 13);
    Strokes(p, -e / 2, -e / 2, e + e / 2);
    inkKind = INK_WOOD;
    inkCol = COL(p->color, 5);
    SetCuts(p, 0, 0, Z(2));
    Strokes(p, 0, 0, 2 * e);
}

/* Rechteck auf dem Bild, das ein Holz mit Schatten bedeckt */
static void
PlankBox(const Plank *p, Box *b)
{
    const Stroke *s;
    word  i, k;
    sword x, y, r, len;
    static Pt q;

    b->l = b->t = 32000;
    b->r = b->b = -32000;
    for (i = 0, s = p->st; i < p->nStroke; i++, s++) {
        r = (SCR(s->r) >> 4) + 1;
        for (k = 0; k < 2; k++) {
            len = k ? s->len : 0;
            ToWorld(p, s->ax + Mul14(s->ux, len), s->ay + Mul14(s->uy, len), &q);
            x = brdX + (SCR(q.x) >> 4);
            y = brdY + (SCR(q.y) >> 4);
            if (x - r < b->l) b->l = x - r;
            if (y - r < b->t) b->t = y - r;
            if (x + r + Z(3) + 2 > b->r) b->r = x + r + Z(3) + 2;
            if (y + r + Z(4) + 2 > b->b) b->b = y + r + Z(4) + 2;
        }
    }
}

/***********************************************************************
 *              Stueck beginnen und zeigen
 ***********************************************************************/

#define TC_MAX      30000U      /* Puffer fuer volle Farben: 10000 Punkte */
static word sTcBuf;

/* RUECKGABE: FALSE = kein Speicher */
static Boolean
CanvasOpen(sword l, sword t, sword r, sword b)
{
    if (!sCanvas) sCanvas = KAlloc(CANVAS_MAX + BM_HEAD);
    if (sCol == COL_FULL && !sTcBuf) sTcBuf = KAlloc(TC_MAX + BM_HEAD);
    if (!sCanvas || (sCol == COL_FULL && !sTcBuf)) return FALSE;
    cvSeg = KLock(sCanvas);
    cvP = MK_FP(cvSeg, BM_HEAD);
    cvL = l;
    cvT = t;
    cvR = r;
    cvB = b;
    cvW = r - l;
    return TRUE;
}

/***********************************************************************
 *              CanvasShow
 ***********************************************************************
 * ZWECK:       Fertiges Stueck auf den Bildschirm bringen.
 * VORGEHEN:    COL_16:   Jede Farbe wird zu zweien der 16 GEOS-Farben, die
 *                        sich schachbrettartig abwechseln (pal16). Zwei
 *                        Punkte kommen in ein Byte; das Ergebnis passt an
 *                        dieselbe Stelle.
 *              COL_FULL: drei Bytes je Punkt (Rot, Gruen, Blau) aus der
 *                        eigenen Palette, streifenweise ueber sTcBuf.
 *                        Bitmaps mit Palette kennt GeoWorks 1 nicht.
 ***********************************************************************/
static void
CanvasShow(void)
{
    word __far *head;
    byte __far *s = cvP;
    byte __far *d;
    word  seg, k, n, x, rows = cvB - cvT;
    sword y = cvT;

    if (sCol == COL_FULL) {
        seg = KLock(sTcBuf);
        n = TC_MAX / 3 / cvW;                   /* Zeilen je Streifen */
        for (; rows; rows -= k, y += k) {
            k = (rows < n) ? rows : n;
            d = MK_FP(seg, BM_HEAD);
            for (x = 0; x < k; x++) {
                RowRGB(d, s, cvW);
                s += cvW;
                d += cvW * 3;
            }
            head = MK_FP(seg, 0);
            head[0] = cvW;
            head[1] = k;
            head[2] = 0x0300;                   /* ungepackt, BMF_24BIT */
            KDrawBitmap(cvL, y, seg);
        }
        KUnlock(sTcBuf);
    } else {
        d = s;
        for (k = 0; k < rows; k++) {
            x = (cvL + cvT + k) & 1;
            RowNibbles(d, s, cvW / 2, hi16[x], pal16[x ^ 1]);
            s += cvW;
            d += cvW / 2;
        }
        head = MK_FP(cvSeg, 0);
        head[0] = cvW;
        head[1] = rows;
        head[2] = 0x0100;                       /* ungepackt, BMF_4BIT */
        KDrawBitmap(cvL, cvT, cvSeg);
    }
    KUnlock(sCanvas);
}

/* Speicher zurueckgeben, solange nichts zu zeichnen ist */
static void
CanvasFree(void)
{
    if (sCanvas) KFree(sCanvas);
    if (sTcBuf) KFree(sTcBuf);
    sCanvas = sTcBuf = 0;
}
