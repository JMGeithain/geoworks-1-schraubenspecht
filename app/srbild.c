/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srbild.c  -  Wald, Brett und alles, was darauf ist
 *
 *  Je Bild werden zuerst alle geaenderten Rechtecke gesammelt (Dirty);
 *  sich ueberschneidende werden dabei zusammengefasst. Danach wird jedes
 *  einmal im Speicher zusammengesetzt (Compose, srmal.c): Himmel, Wald,
 *  Brett, Hoelzer, Schrauben, Specht, Konfetti, und dann gezeigt.
 *
 *  Schrift, Knoepfe und die Tafel zeichnet GEOS direkt (srtafel.c).
 *
 ***********************************************************************/

/***********************************************************************
 *              Muster
 ***********************************************************************/

/* Drei Muster von 128 x 64 Punkten, die sich nahtlos wiederholen, und die
 * Maserung der Hoelzer: 256 x 64, Helligkeiten 0 .. 7. Sie entstehen aus
 * den Bildern TexWood und TexGrass (app/daten.bin). */
#define TX_BOARD    0           /* das Brett, Maserung waagerecht */
#define TX_BARK     1           /* Rinde, senkrecht */
#define TX_GRASS    2
#define TX_PLANK    3
#define NUM_TEX     4
#define TEX_W       128
#define TEX_H       64

static word sTex[NUM_TEX];              /* Speicherbloecke */
static word texSeg[NUM_TEX];            /* ... gesperrt, solange gemalt wird */

/* Muster t berechnen. RUECKGABE: FALSE = kein Speicher */
/* Muster fuer Brett, Rinde, Gras und Maserung werden einmal aus den
 * Quellbildern berechnet und als Bloecke behalten. TX_BARK ist dasselbe
 * Holzbild gedreht und dunkler, TX_PLANK nur die Helligkeit. Fehlt
 * Speicher, wird das Bild spaeter nachgeholt (sMissed). */
static Boolean
MakeTexture(word t)
{
    const byte __far *s;
    byte __far *d;
    word  x, y, v;

    sTex[t] = KAlloc((t == TX_PLANK) ? 256 * TEX_H : TEX_W * TEX_H);
    if (!sTex[t]) return FALSE;
    /* In der Ressource liegen TexWood und TexGrass hintereinander */
    s = MK_FP(KLockRes(sRes[RES_TEX]), (t == TX_GRASS) ? TEX_W * TEX_H : 0);
    d = MK_FP(KLock(sTex[t]), 0);
    for (y = 0; y < TEX_H; y++) {
        for (x = 0; x < TEX_W; x++) {
            v = s[y * TEX_W + x];
            switch (t) {
            case TX_BOARD: *d++ = (byte) COL(CR_MAPLE, 8 + v / 3); break;
            case TX_BARK:                       /* um 90 Grad gedreht, grob */
                v = s[(x & 63) * TEX_W + y * 2];
                *d++ = (byte) COL(CR_BARK, 2 + v * 2 / 3);
                break;
            case TX_GRASS: *d++ = (byte) COL(CR_GRASS, 3 + v * 2 / 3); break;
            default: d[x] = d[x + 128] = (byte) (v / 2);
            }
        }
        if (t == TX_PLANK) d += 256;
    }
    KUnlock(sTex[t]);
    KUnlock(sRes[RES_TEX]);
    return TRUE;
}

static void
TexFree(void)
{
    word t;

    for (t = 0; t < NUM_TEX; t++) {
        if (sTex[t]) KFree(sTex[t]);
        sTex[t] = 0;
    }
}

/* Fehlende Muster anlegen. RUECKGABE: TRUE = alle da */
static Boolean
TexInit(void)
{
    word t;

    for (t = 0; t < NUM_TEX; t++) {
        if (!sTex[t] && !MakeTexture(t)) return FALSE;
    }
    return TRUE;
}

/* Zeile y von l bis r-1 mit Muster t fuellen, das um ox, oy verschoben ist */
/* Eine Zeile mit sich wiederholendem Muster fuellen, mit Verschiebung
 * ox/oy, damit das Muster am Brett klebt und nicht am Teilstueck. Ohne die
 * Verschiebung wuerde die Maserung bei jedem Teilbild springen. */
static void
TexSpan(word t, sword y, sword l, sword r, word ox, word oy)
{
    const byte __far *row;
    byte __far *q;
    word  x, n, k;

    if (y < cvT || y >= cvB) return;
    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l >= r) return;
    q = CV_AT(l, y);
    row = MK_FP(texSeg[t], (((word) y + oy) & (TEX_H - 1)) * TEX_W);
    x = ((word) l + ox) & (TEX_W - 1);
    for (n = r - l; n; n -= k) {
        k = TEX_W - x;
        if (k > n) k = n;
        CopyFwd(q, row + x, k);
        q += k;
        x = 0;
    }
}
static void
TexBox(word t, sword l, sword top, sword r, sword b, word ox, word oy)
{
    if (top < cvT) top = cvT;
    if (b > cvB) b = cvB;
    for (; top < b; top++) TexSpan(t, top, l, r, ox, oy);
}

/***********************************************************************
 *              Himmel, Huegel und Baeume
 ***********************************************************************/

static Boolean
InCanvas(const Box *b)
{
    return OVERLAP(b->l, b->t, b->r, b->b, cvL, cvT, cvR, cvB);
}

/* Huegel: obere Haelfte einer Ellipse, unten bis zum Fensterrand.
 * tex = TX_GRASS oder NUM_TEX: dann Farbe col mit hellem Rand */
static void
PaintHill(const Hill *h, word tex, byte col)
{
    sword y, w, b = h->y;

    if (b > cvB) b = cvB;
    y = h->y - h->ry;
    if (y < cvT) y = cvT;
    for (; y < b; y++) {
        w = OvalHalf(h->rx, h->ry, h->y - y);
        if (tex < NUM_TEX) TexSpan(tex, y, h->x - w, h->x + w, 0, 0);
        else FillBox(h->x - w, y, h->x + w, y + 1, col + (y - h->y + h->ry < Z(3)));
    }
}

/* Landschaft von hinten nach vorn: Himmel mit Verlauf und Rasterung, Sonne
 * und Wolken, ferne Huegel, Tannen, Graswiese mit Blumen. Was ausserhalb
 * des Stuecks liegt, schneiden die Malfunktionen ab. */
static void
PaintLandscape(void)
{
    static const byte bayer[4] = { 2, 9, 5, 13 };
    sword y, v;
    word  i;

    /* Himmel: nach unten heller, weiche Uebergaenge zeilenweise */
    for (y = cvT; y < cvB && y < grassY; y++) {
        v = (sword) ((dword) (word) (y - hudH) * 200 / (word) (grassY - hudH));
        v = (v + bayer[y & 3]) >> 4;
        if (v > 15) v = 15;
        FillBox(cvL, y, cvR, y + 1, (byte) COL(CR_SKY, v));
    }
    DrawSprite(SP_SUN, sunX, sunY);
    for (i = 0; i < NUM_CLOUDS; i++) {
        DrawSprite(SP_CLOUD0 + clouds[i].kind, clouds[i].x, clouds[i].y);
    }
    PaintHill(&hills[0], NUM_TEX, COL(CR_FAR, 11));
    PaintHill(&hills[1], NUM_TEX, COL(CR_FAR, 8));
    for (i = 0; i < NUM_FIRS; i++) DrawSprite(SP_FIR0 + firs[i].kind, firs[i].x, firs[i].y);
    PaintHill(&hills[2], TX_GRASS, 0);
    TexBox(TX_GRASS, cvL, grassY, cvR, cvB, 0, 0);
    for (i = 0; i < sDecoN; i++) DrawSprite(SP_DECO0 + deco[i].kind, deco[i].x, deco[i].y);
}

/* Punkte l .. r-1 der Zeile y in Rindenfarbe umfaerben: h = Hoehe auf dem
 * Ast, oben faellt Licht darauf */
static void
MapBark(sword y, sword l, sword r, sword h)
{
    byte __far *d;
    byte  add = (byte) (h < Z(1) ? 4 : h < Z(6) ? 2 : 0);

    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l >= r) return;
    d = CV_AT(l, y);
    for (; l < r; l++, d++) *d = (byte) (COL(CR_BARK, 0) + (*d & 15) - 5 + add);
}

/* Der Baum am rechten Rand mit dem Ast, auf dem der Specht sitzt */
static void
PaintTree(void)
{
    sword y, w, l;

    for (y = cvT; y < cvB; y++) {
        /* unten breiter */
        w = (y > H - Z(40)) ? (y - H + Z(40)) : 0;
        w = w * w / Z(70);
        l = trunkL - w + (Sin((word) y * 900) >> 13);
        TexSpan(TX_BARK, y, l, W, (word) -l, 0);
        FillBox(l, y, l + Z(1) + 1, y + 1, COL(CR_BARK, 1));
        FillBox(l + Z(1) + 1, y, l + Z(5), y + 1, COL(CR_BARK, 11));
        ToneSpan(y, W - Z(12), W, TONE_DARK);
    }
    /* Ast: nach links duenner, mit Schatten auf dem Stamm */
    l = perchX - Z(46);
    for (y = perchY - Z(4); y < perchY + Z(12); y++) {
        if (y < cvT || y >= cvB) continue;
        w = y - perchY - Z(3);
        if (w < 0) w = -w;
        w = l + w * w / Z(4);
        TexSpan(TX_BOARD, y, w, trunkL + Z(6), 0, 9);
        MapBark(y, w, trunkL + Z(6), y - perchY);
        FillBox(w, y, w + Z(1) + 1, y + 1, COL(CR_BARK, 1));
    }
    FillBox(l + Z(5), perchY - Z(4), trunkL + Z(5), perchY - Z(4) + Z(1), COL(CR_BARK, 1));
    FillBox(l + Z(12), perchY + Z(12) - Z(1), trunkL + Z(5), perchY + Z(12), COL(CR_BARK, 1));
    ToneBox(trunkL + Z(2), perchY + Z(12), trunkL + Z(24), perchY + Z(17), TONE_DARK);
}

/***********************************************************************
 *              Das Brett
 ***********************************************************************/

static void
PaintBoard(void)
{
    sword e = Z(1), f = Z(7), x;
    word  i;
    static Box o;

    /* zwei Seile halten es */
    for (i = 0; i < 2; i++) {
        x = i ? brdR - Z(36) : brdL + Z(36);
        FillBox(x - e, hudH, x + 2 * e, brdT, COL(CR_NUT, 4));
        FillBox(x, hudH, x + e, brdT, COL(CR_NUT, 11));
    }
    o.l = brdL;
    o.t = brdT;
    o.r = brdR + Z(6);
    o.b = brdB + Z(8);
    if (!InCanvas(&o)) return;
    /* Schatten auf der Wiese */
    ToneBox(brdL + Z(6), brdB, brdR + Z(6), brdB + Z(7), TONE_DARK);
    ToneBox(brdR, grassY, brdR + Z(6), brdB, TONE_DARK);
    /* Umriss, Rahmen aus Nussbaum, helles Ahornholz */
    FillBox(brdL, brdT, brdR, brdB, COL(CR_BARK, 1));
    FillBox(brdL + e, brdT + e, brdR - e, brdB - e, COL(CR_NUT, 7));
    FillBox(brdL + e, brdT + e, brdR - e, brdT + 2 * e, COL(CR_NUT, 13));
    FillBox(brdL + e, brdT + e, brdL + 2 * e, brdB - e, COL(CR_NUT, 11));
    FillBox(brdL + e, brdB - 3 * e, brdR - e, brdB - e, COL(CR_NUT, 3));
    FillBox(brdR - 2 * e, brdT + 2 * e, brdR - e, brdB - e, COL(CR_NUT, 4));
    FillBox(brdL + f - e, brdT + f - e, brdR - f + e, brdB - f + e, COL(CR_BARK, 2));
    TexBox(TX_BOARD, brdL + f, brdT + f, brdR - f, brdB - f, 0, 0);
    /* der Rahmen wirft oben und links Schatten auf das Holz */
    ToneBox(brdL + f, brdT + f, brdR - f, brdT + f + Z(3), TONE_DARK);
    ToneBox(brdL + f, brdT + f + Z(3), brdL + f + Z(2), brdB - f, TONE_DARK);
}

/* Loch b des Bretts auf dem Bild */
static sword
HoleX(word b)
{
    return brdX + ((SCR(wd.hole[b].x) + 8) >> 4);
}
static sword
HoleY(word b)
{
    return brdY + ((SCR(wd.hole[b].y) + 8) >> 4);
}

static void
MarkBox(word b, Box *o)
{
    sword x, y;

    x = HoleX(b);
    y = HoleY(b);
    o->l = x - Z(19);
    o->r = x + Z(19) + 1;
    o->t = y - Z(19);
    o->b = y + Z(19) + 1;
}

/* Loecher im Brett, soweit kein Holz darueber liegt */
static void
PaintHoles(void)
{
    word  b;
    sword x, y;
    static Box o;

    for (b = 0; b < wd.nHole; b++) {
        MarkBox(b, &o);
        if (!InCanvas(&o)) continue;
        x = HoleX(b);
        y = HoleY(b);
        if (b == wd.drill && !wd.drilled) DrawSprite(SP_MARK, x, y);
        else DrawSprite(SP_HOLE, x, y);
    }
}

/* Schrauben und was um die Loecher herum leuchtet (holeMark) */
/* Schrauben und Leuchtmarkierungen je Loch nach holeShown. Der Ring um
 * freie und Tipp-Loecher waechst mit dem Puls; die Tastaturauswahl ist ein
 * Eckrahmen, damit sie sich von den Ringen unterscheidet. */
static void
PaintScrews(void)
{
    word  b;
    byte  m;
    sword x, y, r;
    static Box o;

    for (b = 0; b < wd.nHole; b++) {
        MarkBox(b, &o);
        o.r += Z(14);           /* die herausgedrehte Schraube steht ueber */
        o.t -= Z(32);
        if (!InCanvas(&o)) continue;
        x = HoleX(b);
        y = HoleY(b);
        m = holeShown[b];
        r = Z((m & MK_TIP) ? 12 : 10) + (sword) ((m >> MK_PULSE) & 3) * (Z(3) / 3);
        if (m & MK_TIP) ToneRing(x, y, r + Z(3), r - Z(1), TONE_GLOW);
        else if (m & MK_FREE) ToneRing(x, y, r + Z(2), r - Z(1), TONE_GLOW);
        if (m & MK_SCREW) {
            ToneOval(x + Z(2), y + Z(3), Z(11), Z(11), TONE_DARK);
            DrawSprite(SP_SCREW0 + turnShown[b], x, y);
        }
        if (m & MK_CURSOR) {                    /* Auswahl mit den Tasten */
            r = Z(14);
            FillBox(x - r, y - r, x - r + Z(8), y - r + Z(2), COL(CR_GRAY, 15));
            FillBox(x - r, y - r, x - r + Z(2), y - r + Z(8), COL(CR_GRAY, 15));
            FillBox(x + r - Z(8), y - r, x + r, y - r + Z(2), COL(CR_GRAY, 15));
            FillBox(x + r - Z(2), y - r, x + r, y - r + Z(8), COL(CR_GRAY, 15));
            FillBox(x - r, y + r - Z(2), x - r + Z(8), y + r, COL(CR_GRAY, 15));
            FillBox(x - r, y + r - Z(8), x - r + Z(2), y + r, COL(CR_GRAY, 15));
            FillBox(x + r - Z(8), y + r - Z(2), x + r, y + r, COL(CR_GRAY, 15));
            FillBox(x + r - Z(2), y + r - Z(8), x + r, y + r, COL(CR_GRAY, 15));
        }
    }
}

/***********************************************************************
 *              Rechtecke der beweglichen Dinge
 ***********************************************************************/

/* Der Specht: ganzes Tier und nur sein Gesicht */
static void
BirdBox(Box *b)
{
    SpriteBox(bird.pic, bird.x, bird.y, b);
}
static void
FaceBox(Box *b)
{
    b->l = bird.x - Z(26);
    b->r = bird.x + Z(27);
    b->t = bird.y - Z(82);
    b->b = bird.y - Z(38);
}

static void
BubbleBox(Box *b)
{
    b->l = bubL;
    b->t = bubT;
    b->r = bubR;
    b->b = bubB + Z(10);        /* mit der Spitze */
}

/* Schraube in der Luft: Bild und Schatten */
#define SHADOW_X(f)     (PIX((f)->x) + Z(2) + PIX((f)->z) / 4)
#define SHADOW_Y(f)     (PIX((f)->y) + Z(3) + PIX((f)->z) / 4)
static void
FlightBox(const Flight *f, Box *b)
{
    sword r = Z(9) + 1, x = SHADOW_X(f), y = SHADOW_Y(f);

    SpriteBox(SP_OUT0, PIX(f->x), PIX(f->y) - PIX(f->z), b);
    if (x - r < b->l) b->l = x - r;
    if (x + r + 1 > b->r) b->r = x + r + 1;
    if (y - r < b->t) b->t = y - r;
    if (y + r + 1 > b->b) b->b = y + r + 1;
}

/***********************************************************************
 *              Alles in das Stueck malen
 ***********************************************************************/

static const byte bitCol[NUM_BITCOL] = {
    COL(CR_RED, 8), COL(CR_YELLOW, 10), COL(CR_GREEN, 9), COL(CR_BLUE, 9),
    COL(CR_VIOLET, 9), COL(CR_ORANGE, 9),
    COL(CR_MAPLE, 9), COL(CR_MAPLE, 13), COL(CR_NUT, 11)        /* Spaene */
};

static void
PaintBird(void)
{
    static Box b;

    BirdBox(&b);
    if (!InCanvas(&b)) return;
    DrawSprite(bird.pic, bird.x, bird.y);
    if (bird.pic != SP_SIT && bird.pic != SP_CHEER) return;
    DrawSprite(SP_EYE_L + bird.eye, bird.x, bird.y - Z(68));
    DrawSprite(SP_BEAK_N + bird.beak, bird.x, bird.y - Z(60));
}

/* Sprechblase mit runden Ecken und einer Spitze nach unten */
static void
PaintBubble(void)
{
    static const byte cut[5] = { 5, 3, 2, 1, 1 };
    sword i, x, y, k;

    for (y = bubT; y < bubB; y++) {
        i = (y - bubT < bubB - 1 - y) ? y - bubT : bubB - 1 - y;
        i = i * 8 / sz;
        x = (i < 5) ? Z(cut[i]) : 0;
        FillBox(bubL + x, y, bubR - x, y + 1, COL(CR_BARK, 1));
        if (y > bubT && y < bubB - 1) {
            FillBox(bubL + x + 1, y, bubR - x - 1, y + 1, COL(CR_GRAY, 15));
        }
    }
    for (i = 0; i < Z(10); i++) {               /* Spitze */
        k = (Z(10) - i) / 2;
        x = perchX - i / 3;
        FillBox(x - k, bubB - 1 + i, x + k + 1, bubB + i, COL(CR_BARK, 1));
        FillBox(x - k + 1, bubB - 1 + i, x + k, bubB + i, COL(CR_GRAY, 15));
    }
}

/* Alles Bewegliche in fester Schichtfolge: Loecher, Holzwurm, Hoelzer,
 * Schrauben, Staub, sitzender Specht und Blase, fliegende Schrauben mit
 * Schatten, fliegender Specht, Sterne, Schmetterling, Konfetti. Diese
 * Reihenfolge ist die sichtbare Tiefe des Spiels. */
static void
PaintThings(void)
{
    const Plank  *p;
    const Flight *f;
    const Bit    *c;
    const Star   *s;
    const Puff   *u;
    word         i;
    sword        h, x, y;
    static Box b;

    PaintHoles();
    if (worm.on) {
        x = HoleX(worm.hole);
        y = HoleY(worm.hole);
        DrawSprite(SP_WORM0 + worm.pic, x, y);
    }
    for (i = 0, p = wd.pl; i < wd.nPlank; i++, p++) {
        if (!p->on) continue;
        /* plankBox ist hier schon auf dem neuesten Stand (CheckThings) */
        if (InCanvas(&plankBox[i])) DrawPlank(p);
    }
    PaintScrews();
    for (u = puffs; u < puffs + NUM_PUFFS; u++) {
        if (u->on) DrawSprite(SP_PUFF0 + u->t / 4, u->x, u->y);
    }
    if (bird.mode == BM_SIT) PaintBird();
    if (sBubText) PaintBubble();
    for (f = flights; f < flights + NUM_FLIGHTS; f++) {
        if (!f->on) continue;
        ToneOval(SHADOW_X(f), SHADOW_Y(f), Z(9), Z(9), TONE_DARK);
        DrawSprite(SP_OUT0 + f->turn, PIX(f->x), PIX(f->y) - PIX(f->z));
    }
    if (bird.mode != BM_SIT) PaintBird();
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (s->on) DrawSprite(SP_STAR0 + s->size, PIX(s->x), PIX(s->y));
    }
    if (fly.on) DrawSprite(SP_BFLY0 + fly.dir, PIX(fly.x), PIX(fly.y));
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        h = Z(4) + (Z(4) * (Sin(c->turn) >> 7)) / 128;  /* dreht sich */
        if (h < 1) h = 1;
        b.l = PIX(c->x);
        b.t = PIX(c->y) + (Z(8) - h) / 2;
        FillBox(b.l, b.t, b.l + (c->col < NUM_CONFETTI ? Z(7) : Z(5)), b.t + h, bitCol[c->col]);
    }
}

/***********************************************************************
 *              Rechtecke zusammensetzen und zeigen
 ***********************************************************************/

static Boolean sMissed;         /* kein Speicher: etwas blieb ungemalt */
static Boolean sSpeech;         /* Sprechblase uebermalt: wieder beschriften */

/* Teil des Spielfelds neu zeichnen, in Stuecken von hoechstens CANVAS_MAX
 * Punkten. Fehlt gerade der Speicher (etwa beim Programmstart), wird es
 * in sMissed vermerkt und beim naechsten Tick nachgeholt. */
/* Ein Rechteck im Speicher zusammensetzen und am Stueck zeigen, in
 * Streifen von hoechstens CANVAS_MAX Punkten. Im 16-Farben-Betrieb wird auf
 * ganze Bytes gerundet. Mitten im Brett wird die Landschaft uebersprungen,
 * weil man sie dort nicht sieht. */
static void
Compose(sword l, sword t, sword r, sword b)
{
    sword y;
    word  h, i;                 /* so viele Zeilen passen in den Block */

    if (sCol == COL_16) {       /* 4 Bit: nur ganze Bytes, sonst bleiben */
        l &= ~7;                /* am Rand Punkte stehen */
        r = (r + 7) & ~7;
        if (r > W) r = W & ~1;
    }
    if (l < 0) l = 0;
    if (t < hudH) t = hudH;
    if (r > W) r = W;
    if (b > H) b = H;
    if (l >= r || t >= b) return;
    if (OVERLAP(l, t, r, b, bubL, bubT, bubR, bubB)) sSpeech = TRUE;
    if (!TexInit()) {
        sMissed = TRUE;
        return;
    }
    for (i = 0; i < NUM_TEX; i++) texSeg[i] = KLock(sTex[i]);
    inkTex = texSeg[TX_PLANK];
    h = CANVAS_MAX / (word) (r - l);
    if (h > MAX_ROWS - 16) h = MAX_ROWS - 16;
    for (; t < b; t = y) {
        y = ((word) (b - t) > h) ? t + (sword) h : b;
        if (!CanvasOpen(l, t, r, y)) {
            sMissed = TRUE;
            break;
        }
        /* mitten im Brett ist vom Wald nichts zu sehen */
        if (l < brdL || t < brdT || r > brdR || y > brdB) {
            PaintLandscape();
            PaintTree();
        }
        PaintBoard();
        PaintThings();
        CanvasShow();
    }
    for (i = 0; i < NUM_TEX; i++) KUnlock(sTex[i]);
}

/* Dasselbe, aber die Knoepfe und die Tafel aussparen: was darueber,
 * darunter, links und rechts von ihnen liegt. n = ab diesem Rechteck
 * pruefen; ruft sich fuer die Teile selbst auf. */
/* Knoepfe und Tafel aussparen, die GEOS direkt zeichnet: Das Rechteck wird
 * rekursiv in die Teile um jedes ausgesparte Rechteck zerlegt. So wird nie
 * ueber Schrift gemalt. */
static void
ComposeAround(sword l, sword t, sword r, sword b, word n)
{
    const Box *x;

    if (l >= r || t >= b) return;
    for (; n < NUM_SOLID; n++) {
        x = &solid[n];
        if (n == SOLID_PANEL && !sPanel) continue;
        if (!OVERLAP(l, t, r, b, x->l, x->t, x->r, x->b)) continue;
        ComposeAround(l, t, r, x->t, n + 1);
        ComposeAround(l, x->b, r, b, n + 1);
        if (t < x->t) t = x->t;
        if (b > x->b) b = x->b;
        ComposeAround(l, t, x->l, b, n + 1);
        ComposeAround(x->r, t, r, b, n + 1);
        return;
    }
    Compose(l, t, r, b);
}

/* Die geaenderten Rechtecke dieses Bildes */
#define MAX_DIRTY   48
static Box  dirty[MAX_DIRTY];
static word sDirtyN;

#define AREA(l, t, r, b)    ((dword) (word) ((r) - (l)) * (word) ((b) - (t)))

/***********************************************************************
 *              Dirty
 ***********************************************************************
 * ZWECK:       Ein Rechteck zum Neuzeichnen vormerken. Es wird mit einem
 *              schon vorgemerkten vereinigt, wenn beide zusammen nicht viel mehr
 *              Punkte haben als einzeln und noch in ein Stueck passen. So
 *              erscheint ein Holz immer auf einmal und nicht in Teilen.
 ***********************************************************************/
/* Geaenderte Rechtecke sammeln und nahe beieinander liegende vereinigen,
 * wenn das gemeinsame nicht viel groesser ist als beide einzeln. Das spart
 * Malaufrufe und laesst ein Holz am Stueck erscheinen; die Schwelle ist ein
 * Erfahrungswert ohne dokumentierte Herkunft. */
static void
Dirty(const Box *n)
{
    static Box a, u;
    Box  *d;
    word  i;
    dword size, both;

    a = *n;
    if (a.l < 0) a.l = 0;
    if (a.t < hudH) a.t = hudH;
    if (a.r > W) a.r = W;
    if (a.b > H) a.b = H;
    if (a.l >= a.r || a.t >= a.b) return;
    for (i = 0; i < sDirtyN; ) {
        d = &dirty[i];
        u.l = (a.l < d->l) ? a.l : d->l;
        u.t = (a.t < d->t) ? a.t : d->t;
        u.r = (a.r > d->r) ? a.r : d->r;
        u.b = (a.b > d->b) ? a.b : d->b;
        size = AREA(u.l, u.t, u.r, u.b);
        both = AREA(a.l, a.t, a.r, a.b) + AREA(d->l, d->t, d->r, d->b);
        if (sDirtyN < MAX_DIRTY && (size > CANVAS_MAX || size > both + both / 2 + 500)) {
            i++;
            continue;
        }
        a = u;
        *d = dirty[--sDirtyN];          /* herausnehmen und von vorn */
        i = 0;                          /* mit dem groesseren suchen */
    }
    dirty[sDirtyN++] = a;
}

/***********************************************************************
 *              Kacheln
 ***********************************************************************
 * Um ein schraeges Holz passt nur ein sehr grosses Rechteck. Darum merken
 * sich die Hoelzer nicht Rechtecke, sondern die Kacheln (32 x 32 Punkte),
 * die sie wirklich beruehren. PaintTiles fasst sie zu Rechtecken zusammen.
 ***********************************************************************/
#define TILE_SH     5
#define TILE        32
#define TILE_COLS   64          /* MAX_W / TILE */
#define TILE_ROWS   60
static byte tiles[TILE_ROWS][TILE_COLS / 8];    /* ein Bit je Kachel */
static byte tileRow[TILE_ROWS];                 /* in dieser Zeile ist eine */
static Boolean sTiles;                          /* ... ueberhaupt eine */

/* Kacheln vormerken, die das Rechteck beruehrt */
static void
MarkTiles(sword l, sword t, sword r, sword b)
{
    sword c;

    if (l < 0) l = 0;
    if (t < hudH) t = hudH;
    if (r > W) r = W;
    if (b > H) b = H;
    if (l >= r || t >= b) return;
    l >>= TILE_SH;
    r = (r - 1) >> TILE_SH;
    b = (b - 1) >> TILE_SH;
    for (t >>= TILE_SH; t <= b; t++) {
        for (c = l; c <= r; c++) tiles[t][c >> 3] |= 1 << (c & 7);
        tileRow[t] = TRUE;
    }
    sTiles = TRUE;
}

/* Alle Kacheln eines Holzes in der Lage x, y (1/16 Einheit), Winkel a: an
 * jedem Stab entlang wird alle paar Punkte ein Quadrat vorgemerkt, das den
 * Stab dort samt Schatten bedeckt */
static void
MarkPlank(const Plank *p, sword px, sword py, word a)
{
    const Stroke *s;
    word  i;
    sword c = Cos(a), n = Sin(a), x, y, dx, dy, r, k, num;

    for (i = 0, s = p->st; i < p->nStroke; i++, s++) {
        r = (SCR(s->r) >> 4) + 3;
        x = (brdX << 4) + SCR(px + DOT14(s->ax, c, -s->ay, n));
        y = (brdY << 4) + SCR(py + DOT14(s->ax, n, s->ay, c));
        num = SCR(s->len) / 96 + 1;             /* hoechstens 6 Punkte weit */
        dx = SCR(Mul14(s->len, DOT14(s->ux, c, -s->uy, n)));
        dy = SCR(Mul14(s->len, DOT14(s->ux, n, s->uy, c)));
        for (k = 0; k <= num; k++) {
            c = PIX(x + (sword) ((sdword) dx * k / num));
            n = PIX(y + (sword) ((sdword) dy * k / num));
            MarkTiles(c - r, n - r, c + r + Z(3), n + r + Z(4));
        }
        c = Cos(a);
        n = Sin(a);
    }
}

/***********************************************************************
 *              PaintTiles
 ***********************************************************************
 * ZWECK:       Die vorgemerkten Kacheln neu zeichnen.
 * VORGEHEN:    Zeile fuer Zeile werden zusammenhaengende Kacheln gesucht. Ein
 *              Stueck waechst nach unten, solange darunter ungefaehr
 *              dieselben Spalten vorgemerkt sind. Was dabei mitgenommen
 *              wird, ist aus der naechsten Zeile gestrichen; so wird keine
 *              Kachel zweimal gemalt.
 ***********************************************************************/
static void
PaintTiles(void)
{
    word  y, y1, c, c0, c1, n, k;

    for (y = 0; y < TILE_ROWS; y++) {
        if (!tileRow[y]) continue;
        tileRow[y] = FALSE;
        for (c = 0; c < TILE_COLS; c = c1) {
            if (!tiles[y][c >> 3]) {            /* acht auf einmal */
                c1 = (c | 7) + 1;
                continue;
            }
            c1 = c + 1;
            if (!(tiles[y][c >> 3] & (1 << (c & 7)))) continue;
            c0 = c;
            while (c1 < TILE_COLS && tiles[y][c1 >> 3] & (1 << (c1 & 7))) c1++;
            for (k = c0; k < c1; k++) tiles[y][k >> 3] &= ~(1 << (k & 7));
            /* nach unten, wenn dort hoechstens eine Kachel in vieren fehlt */
            for (y1 = y + 1; y1 < TILE_ROWS && tileRow[y1]; y1++) {
                for (n = 0, k = c0; k < c1; k++) {
                    if (tiles[y1][k >> 3] & (1 << (k & 7))) n++;
                }
                if (n * 4 < (c1 - c0) * 3) break;
                for (k = c0; k < c1; k++) tiles[y1][k >> 3] &= ~(1 << (k & 7));
            }
            ComposeAround(c0 << TILE_SH, y << TILE_SH, c1 << TILE_SH, y1 << TILE_SH, 0);
        }
    }
    sTiles = FALSE;
}

/***********************************************************************
 *              Track
 ***********************************************************************
 * ZWECK:       Ein bewegliches Ding hat sich geaendert: alte und neue
 *              Stelle vormerken.
 * PARAMETER:   s   wo es auf dem Bildschirm steht
 *              on  ist es jetzt zu sehen? Dann in b.
 ***********************************************************************/
static void
Track(Shown *s, Boolean on, const Box *b)
{
    if (s->on) Dirty(&s->box);
    s->on = on;
    if (on) {
        s->box = *b;
        Dirty(b);
    }
}

/* Alles durchgehen, was sich bewegt */
/* Bei allem Beweglichen neuen und zuletzt gezeichneten Stand vergleichen
 * und alte und neue Stelle an Dirty melden. Hoelzer ueber Ort und Winkel,
 * Loecher ueber ihre Markierung, der Specht ueber Merker. Was sich nicht
 * geaendert hat, kostet kein Neuzeichnen. */
static void
CheckThings(void)
{
    Plank  *p;
    Flight *f;
    Bit    *c;
    Star   *s;
    Puff   *u;
    static Box b;
    word    i;
    sword   x, y;
    byte    m;

    for (i = 0; i < wd.nHole; i++) {            /* Schrauben und Leuchten */
        m = holeMark[i];
        if (wd.has[i] && !holeAir[i]) m |= MK_SCREW;
        if (m & (MK_FREE | MK_TIP)) m |= sPulse << MK_PULSE;
        if (m == holeShown[i] && holeTurn[i] == turnShown[i]) continue;
        holeShown[i] = m;
        turnShown[i] = holeTurn[i];
        MarkBox(i, &b);
        Dirty(&b);
    }
    for (i = 0, p = wd.pl; i < wd.nPlank; i++, p++) {
        /* ueber Lage und Winkel erkennen, ob es sich bewegt hat */
        if (p->on == plankSeen[i].on && (!p->on || (PX16(p->x) == plankSeen[i].x &&
            PX16(p->y) == plankSeen[i].y && (word) PX16(p->ang) == plankSeen[i].a))) continue;
        if (!sFull) {                           /* alte und neue Lage */
            if (plankSeen[i].on) MarkPlank(p, plankSeen[i].x, plankSeen[i].y, plankSeen[i].a);
            if (p->on) MarkPlank(p, PX16(p->x), PX16(p->y), (word) PX16(p->ang));
        }
        plankSeen[i].on = p->on;
        plankSeen[i].x = PX16(p->x);
        plankSeen[i].y = PX16(p->y);
        plankSeen[i].a = (word) PX16(p->ang);
        PlankBox(p, &plankBox[i]);
    }
    if (bird.moved) {
        BirdBox(&b);
        Track(&bird.shown, TRUE, &b);
    } else if (bird.face) {
        FaceBox(&b);
        Dirty(&b);
    }
    bird.moved = bird.face = FALSE;
    for (f = flights; f < flights + NUM_FLIGHTS; f++) {
        if (!f->on && !f->shown.on) continue;
        FlightBox(f, &b);
        Track(&f->shown, f->on, &b);
    }
    if (worm.moved) {
        x = HoleX(worm.hole);
        y = HoleY(worm.hole);
        SpriteBox(SP_WORM0, x, y, &b);
        Track(&worm.shown, worm.on, &b);
        worm.moved = FALSE;
    }
    if (fly.on || fly.shown.on) {
        SpriteBox(SP_BFLY0, PIX(fly.x), PIX(fly.y), &b);
        Track(&fly.shown, fly.on, &b);
    }
    for (i = 0; i < NUM_CLOUDS; i++) {
        if (!clouds[i].moved) continue;
        clouds[i].moved = FALSE;
        SpriteBox(SP_CLOUD0 + clouds[i].kind, clouds[i].x, clouds[i].y, &b);
        b.l--;                                  /* sie zieht nach rechts */
        Dirty(&b);
    }
    if (sBubNew) {
        BubbleBox(&b);
        Track(&sBubShown, sBubText != NULL, &b);
        sBubNew = FALSE;
    }
    for (u = puffs; u < puffs + NUM_PUFFS; u++) {
        if (!u->on && !u->shown.on) continue;
        SpriteBox(SP_PUFF2, u->x, u->y, &b);
        Track(&u->shown, u->on, &b);
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on && !s->shown.on) continue;
        SpriteBox(SP_STAR2, PIX(s->x), PIX(s->y), &b);
        Track(&s->shown, s->on, &b);
    }
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on && !c->shown.on) continue;
        b.l = PIX(c->x);
        b.t = PIX(c->y);
        b.r = b.l + Z(7);
        b.b = b.t + Z(8);
        Track(&c->shown, c->on, &b);
    }
}

/***********************************************************************
 *              DrawChanges
 ***********************************************************************
 * ZWECK:       Alles, was sich seit dem letzten Aufruf geaendert hat, auf
 *              den Bildschirm bringen.
 * AUFGERUFEN:  GamePaint und GameDraw (specht.c); das Fenster ist dann
 *              zum Zeichnen bereit
 * VERAENDERT:  sFull, sPanelNew, sHudDirty (danach 0)
 ***********************************************************************/
/* Ein Bild auf den Schirm: Aenderungen sammeln, Rechtecke zusammensetzen,
 * Sprechblasen-Schrift, Leiste und Tafel darueber. sFull erzwingt alles
 * neu. Die Merker werden erst am Ende geloescht, damit nichts verloren
 * geht, wenn Speicher fehlte. */
static void
DrawChanges(void)
{
    word i;

    if (sMissed) sFull = TRUE;
    sMissed = FALSE;
    CheckThings();
    if (sFull) {                                /* alles neu */
        sDirtyN = 0;
        sHudDirty = HUD_ALL;
    } else {
        if (sPanelNew && !sPanel) Dirty(&solid[SOLID_PANEL]);
        if (!sDirtyN && !sTiles && !sHudDirty && !sPanelNew) return;
    }
    if (sPanel && (sPanelNew || sFull)) PaintPanel();
    if (sFull) {
        memset(tiles, 0, sizeof(tiles));
        memset(tileRow, 0, sizeof(tileRow));
        sTiles = FALSE;
        ComposeAround(0, hudH, W, H, 0);
    }
    if (sTiles) PaintTiles();
    for (i = 0; i < sDirtyN; i++) {
        ComposeAround(dirty[i].l, dirty[i].t, dirty[i].r, dirty[i].b, 0);
    }
    PaintSpeech();
    if (sHudDirty) PaintHud(sHudDirty);
    sDirtyN = 0;
    sFull = FALSE;
    sHudDirty = 0;
    sPanelNew = FALSE;
}
