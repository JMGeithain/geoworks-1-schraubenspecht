/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srlogik.c  -  Spielablauf und Eingaben
 *
 *  Step() rechnet 1/30 Sekunde weiter. Nichts hier zeichnet: Geaenderte
 *  Teile der Leiste bekommen ein Bit in sHudDirty, leuchtende Loecher
 *  stehen in holeMark, und was sich bewegt, regeln srphysik.c (Hoelzer)
 *  und srbeweg.c (alles andere).
 *
 *  EIN ZUG
 *      PressHole   auf eine Schraube: PickUp, sie schwebt (sSel)
 *      PressHole   auf ein freies Loch: DoMove. Fuer die Physik steckt die
 *                  Schraube sofort im neuen Loch; auf dem Bild fliegt sie
 *                  noch FLY_STEPS Schritte dorthin.
 *
 *  ZURUECK
 *      TakeBack holt die Lage vor dem Zug aus sHist; alle Hoelzer gleiten in
 *      BACK_STEPS Schritten dorthin zurueck (StepBack).
 *
 *  TIPP
 *      Zu jedem Brett gibt es eine gepruefte Loesung (sSol). FindPath sucht,
 *      ob die jetzige Lage auf diesem Weg liegt: gleiche Schrauben, gleich
 *      viele Hoelzer. Wenn nicht, wird der Verlauf rueckwaerts durchsucht.
 *
 ***********************************************************************/

/***********************************************************************
 *              Auskuenfte
 ***********************************************************************/

/* Darf der Spieler gerade etwas tun? */
/* CanPlay buendelt die Eingabesperren: kein Spiel auf der Titeltafel, keine
 * Zuege bei offener Tafel und keine, waehrend ein Zug zurueckgleitet.
 * Knoepfe und Tasten fragen hier, statt die Bedingungen zu wiederholen. */
static Boolean
CanPlay(void)
{
    return sMode == M_GAME && !sPanel && !sBackT;
}

/* Vorgabe: so viele Zuege braucht die gespeicherte Loesung */
static word
ParMoves(void)
{
    return sSolN;
}

/* Letztes Brett, das schon gespielt werden darf: zwei ueber das erste
 * ungeloeste hinaus */
/* Freigeschaltet ist das erste ungeloeste Brett und die zwei danach. So
 * kann man ein schweres Brett ueberspringen, aber nicht gleich ans Ende
 * springen. Grundlage sind die Sterne aus sSave. */
static word
LastOpen(void)
{
    word i;

    for (i = 0; i < NUM_LEVELS && sSave.stars[i]; i++) ;
    i += 2;
    return (i < NUM_LEVELS) ? i : NUM_LEVELS - 1;
}

static Boolean
CanButton(word n)
{
    if (sPanel || sMode == M_TITLE) return FALSE;
    switch (n) {
    case BTN_UNDO:  return sHistN && !sBackT;
    case BTN_TIP:   return CanPlay();
    case BTN_DRILL: return CanPlay() && !wd.drilled && bird.mode == BM_SIT;
    }
    return TRUE;
}

/* Text fuer die Leiste; ein # darin wird durch num ersetzt */
static void
SetMsg(const char *text, word num, Boolean loud)
{
    if (text == sMsg && num == sMsgNum && loud == sMsgLoud) return;
    sMsg = text;
    sMsgNum = num;
    sMsgLoud = loud;
    sHudDirty |= HUD_ALL;
}

/* Tafel wechseln und die alte Flaeche zum Neuzeichnen vormerken, damit
 * darunter wieder Wald und Brett erscheinen. Die Lage wird auf ein
 * 8-Punkte-Raster gerundet, weil Compose im 16-Farben-Betrieb nur ganze
 * Bytes zeichnen kann. */
static void
SetPanel(byte kind)
{
    static const word size[4][2] = {
        { 0, 0 }, { 308, 124 }, { 16 + 4 + LV_COLS * LV_W, 36 + LV_ROWS * LV_H }, { 288, 126 }
    };
    Box  *b = &solid[SOLID_PANEL];
    sword m = (brdL + brdR) / 2;

    if (sPanel) {                       /* unter der alten neu malen */
        Dirty(b);
        sHudDirty |= HUD_ALL;
    }
    sPanel = kind;
    if (kind) {
        b->l = (m - ZP(size[kind][0]) / 2) & ~7;
        if (b->l < 0) b->l = 0;
        b->r = (b->l + ZP(size[kind][0]) + 7) & ~7;
        b->t = (brdT + brdB - ZP(size[kind][1])) / 2;
        b->b = b->t + ZP(size[kind][1]);
    }
    sPanelNew = TRUE;
    sHudDirty |= HUD_ALL;
}

/***********************************************************************
 *              Layout
 ***********************************************************************
 * ZWECK:       Alles nach der Fenstergroesse W x H einteilen: Massstab,
 *              Brett links, Baum mit Specht rechts, darunter die Knoepfe.
 * AUFGERUFEN:  TakeSize (specht.c)
 ***********************************************************************/
/* Layout teilt das Fenster ein: groesster passender Massstab, Brett links,
 * Baum mit Specht und Knoepfen rechts, Landschaft drumherum. Bewegliches
 * springt dabei ans Ziel statt zu fliegen. Die Blumen werden mit festem
 * Zufallsstart verteilt, damit sie bei jedem Fensterwechsel gleich stehen. */
static void
Layout(void)
{
    static const byte scales[NUM_SIZES] = { 6, 8, 11, 14, 18 };
    static const sbyte firAt[NUM_FIRS][3] = {   /* x in 1/32 W, tiefer, Art */
        { 1, 4, 1 }, { 3, 12, 0 }, { 6, 2, 1 }, { 20, 2, 1 }, { 22, 10, 0 }, { 25, 4, 1 }
    };
    static const byte kinds[8] = { 0, 4, 1, 0, 2, 4, 3, 0 };
    word  i, k;
    sword y;
    dword keep = sSeed;
    static Deco d;
    Box  *b;

    sLaidW = W;
    sLaidH = H;
    for (szi = NUM_SIZES - 1; ; szi--) {            /* der groesste Massstab, der passt */
        sz = scales[szi];
        hudH = Z(18);
        if (hudH < 16) hudH = 16;
        if (!szi || (Z(284 + 196 + 10) <= W && Z(362) <= H)) break;
    }

    pz = (sz < 8) ? 8 : sz;             /* Tafeln nie kleiner als 1fach */

    /* rechts: Stamm, Ast mit Specht, Sprechblase, Knoepfe */
    trunkL = W - Z(34);
    perchX = W - Z(92);
    perchY = hudH + Z(152) + (H - hudH - Z(152 + 74)) / 3;
    bubR = W - Z(10);
    bubL = bubR - ZP(166);              /* der Text darin schrumpft nicht mit */
    bubB = perchY - Z(104 + 12);
    bubT = bubB - Z(24);
    for (i = 0; i < NUM_BTN; i++) {
        b = &solid[i];
        b->l = (W - ZP(196) + (sword) (i & 1) * ZP(80) + 7) & ~7;
        b->r = (b->l + ZP(76)) & ~7;
        b->t = H - Z((i & 2) ? 25 : 48);
        b->b = b->t + Z(20);
    }

    /* links: das Brett. brdX, brdY ist sein Nullpunkt */
    brdL = (W - Z(200) - Z(284)) / 2;
    if (brdL < Z(3)) brdL = Z(3);
    brdT = hudH + (H - hudH - Z(332 + 8)) / 2;
    if (brdT < hudH + Z(2)) brdT = hudH + Z(2);
    brdR = brdL + Z(284);
    brdB = brdT + Z(332);
    brdX = brdL - Z(8);
    brdY = brdT - Z(14);
    fallEnd = (sdword) (H - brdY) * 8 / sz * 4096;
    if (fallEnd < FALL_END) fallEnd = FALL_END;

    /* Landschaft */
    grassY = H - Z(54);
    sunX = brdL / 2 > Z(34) ? brdL / 2 : Z(26);
    sunY = hudH + Z(40);
    for (i = 0; i < 3; i++) {
        hills[i].y = grassY + Z(2);
        hills[i].x = (i == 0) ? W / 5 : (i == 1) ? W - W / 4 : W / 2;
        hills[i].rx = (i == 2) ? W * 3 / 4 : W / 2;
        hills[i].ry = Z(i == 0 ? 120 : i == 1 ? 86 : 22) + (H - Z(384)) / 8;
    }
    for (i = 0; i < NUM_FIRS; i++) {
        firs[i].x = W / 32 * firAt[i][0] + Z(4);
        firs[i].y = grassY + Z(firAt[i][1]);
        firs[i].kind = firAt[i][2];
    }
    for (i = 0; i < NUM_CLOUDS; i++) {
        clouds[i].kind = (byte) (i & 1);
        clouds[i].x = (i == 0) ? Z(6) : (i == 1) ? W - Z(230) : W / 2;
        clouds[i].y = hudH + Z(i == 0 ? 72 : i == 1 ? 6 : 30);
        clouds[i].moved = FALSE;
    }
    sSeed = 4711;                       /* Blumen: immer gleich verteilt */
    for (i = 0; i < NUM_DECO; i++) {
        d.kind = kinds[Rnd(8)];
        d.x = (i & 1) ? brdR + Z(6) + (sword) Rnd(Z(60)) : (sword) Rnd(brdL + Z(20));
        d.y = grassY + Z(12) + (sword) Rnd(H - grassY - Z(14));
        for (k = i; k && deco[k - 1].y > d.y; k--) deco[k] = deco[k - 1];
        deco[k] = d;                    /* hintere zuerst */
    }
    sDecoN = NUM_DECO;
    sSeed = keep;

    /* Bewegtes springt an sein Ziel */
    for (i = 0; i < NUM_FLIGHTS; i++) {
        if (i && flights[i].on) Arrive(&flights[i]);
        flights[i].shown.on = FALSE;
    }
    if (flights[FL_HELD].on && sSel) Lift(sSel - 1);
    if (bird.mode != BM_SIT) {
        if (bird.mode != BM_BACK) wd.drilled = TRUE;
        bird.mode = BM_SIT;
    }
    SetBird(SP_SIT, perchX, perchY);
    for (i = 0; i < NUM_BITS; i++) bits[i].on = bits[i].shown.on = FALSE;
    for (i = 0; i < NUM_STARS; i++) stars[i].on = stars[i].shown.on = FALSE;
    for (i = 0; i < NUM_PUFFS; i++) puffs[i].on = puffs[i].shown.on = FALSE;
    fly.on = fly.shown.on = worm.shown.on = bird.shown.on = sBubShown.on = FALSE;
    /* gilt als geaendert, damit CheckThings sich die neuen Stellen merkt;
     * sonst bliebe spaeter etwas davon stehen */
    bird.moved = worm.moved = sBubNew = TRUE;
    for (i = 0; i < MAX_PLANKS; i++) {
        plankSeen[i].on = 2;            /* gilt als geaendert */
    }
    y = sPanel;
    sPanel = PN_NONE;
    if (y) SetPanel((byte) y);
    sFull = TRUE;
}

/***********************************************************************
 *              Brett auflegen
 ***********************************************************************/

static void
Deselect(void)
{
    if (!sSel) return;
    flights[FL_HELD].on = FALSE;
    holeAir[sSel - 1] = FALSE;
    sSel = 0;
}

/* Beschreibung von Brett n. Am Anfang der Ressource steht, wo jedes Brett
 * beginnt. Danach KUnlock(sRes[RES_LEVELS]) nicht vergessen! */
static const byte __far *
LevelData(word n)
{
    word seg = KLockRes(sRes[RES_LEVELS]);

    return MK_FP(seg, *(const word __far *) MK_FP(seg, n * 2));
}

/* Brett n von vorn beginnen */
/* Ein Brett frisch auflegen: Beschreibung und Loesung laden, Verlauf,
 * Auswahl, Tipp und Hilfen loeschen, Fluege und Markierungen
 * zuruecksetzen. sFull erzwingt ein komplett neues Bild. */
static void
StartLevel(word n)
{
    const byte __far *d;
    word  i;

    d = LoadLevel(LevelData(n));
    sSolN = *d++;
    CopyFwd((byte *) sSol, d, sSolN * 3);
    KUnlock(sRes[RES_LEVELS]);

    sLevel = n;
    sSave.level = (byte) n;
    sMoves = 0;
    sHistN = 0;
    sSel = 0;
    sBackT = sRewind = 0;
    sHelped = sShow = sWarned = FALSE;
    sTipT = 0;
    sCursor = NO_HOLE;
    sMode = M_GAME;
    memset(holeAir, 0, sizeof(holeAir));
    memset(holeSpin, 0, sizeof(holeSpin));
    memset(holeMark, 0, sizeof(holeMark));
    for (i = 0; i < MAX_HOLES; i++) holeTurn[i] = (byte) (i % 6);
    for (i = 0; i < NUM_FLIGHTS; i++) flights[i].on = FALSE;
    for (i = 0; i < MAX_PLANKS; i++) plankWas[i] = (i < wd.nPlank);
    WormAway();
    if (bird.mode != BM_SIT) bird.mode = BM_SIT;
    SetPanel(PN_NONE);
    SetMsg(StrMsgNimm, 0, FALSE);
    sFull = TRUE;
}

static void
Greeting(void)
{
    static const char *const texts[4] = { StrLos1, StrLos2, StrLos3, StrLos4 };

    Say(texts[Rnd(4)], 60);
    Mood(MD_HAPPY, 50);
}

/***********************************************************************
 *              Zuege und Verlauf
 ***********************************************************************/

/* Lage aller Hoelzer nach s */
/* Gesichert wird nur, was zum Zuruecknehmen noetig ist: ob ein Holz da ist,
 * wo es liegt, wie es gedreht ist und welche Schrauben es halten.
 * Geschwindigkeit braucht es nicht, weil das Zurueckgleiten eine eigene
 * Bewegung ist. */
static void
KeepPlanks(PlankState __far *s)
{
    word i;
    const Plank *p = wd.pl;

    for (i = 0; i < wd.nPlank; i++, p++, s++) {
        s->on = (byte) p->on;
        s->nPin = p->nPin;
        s->x = p->x;
        s->y = p->y;
        s->ang = p->ang;
        CopyFwd(s->pin, p->pin, MAX_PH);
    }
}

/* Schraube von a nach b: Verlauf, Physik, Flug */
/* Ein vollstaendiger Zug: erst die Lage vor dem Zug in den Verlauf, dann
 * die Physik sofort umstellen und die Schraube auf dem Bild
 * hinterherfliegen lassen. Ist der Verlauf voll, faellt der aelteste
 * Eintrag weg. */
static void
DoMove(word a, word b)
{
    Hist __far *h;
    Flight *f = &flights[FL_HELD];
    sword   x, y, z = 0;

    if (sHistN == NUM_HIST) {           /* voll: den aeltesten vergessen */
        h = HIST_LOCK();
        CopyFwd((byte __far *) h, (byte __far *) (h + 1), (NUM_HIST - 1) * sizeof(Hist));
        KUnlock(sHistMem);
        sHistN--;
    }
    if (sHistMem) {                     /* ohne Speicher gibt es kein Zurueck */
        h = HIST_LOCK() + sHistN++;
        h->from = (byte) a;
        h->to = (byte) b;
        KeepPlanks(h->pl);
        KUnlock(sHistMem);
    }

    x = HoleX(a);
    y = HoleY(a);
    x = FIX(x);
    y = FIX(y);
    if (f->on) {
        x = f->x;
        y = f->y;
        z = f->z;
    }
    Deselect();
    if (worm.on && worm.hole == b) WormAway();
    MoveScrew(a, b);
    Launch(x, y, z, b);
    sMoves++;
    sTipT = 0;
    sWarned = FALSE;
    sHudDirty |= HUD_ALL;
    SetMsg(StrMsgNimm, 0, FALSE);
}

static void
PickUp(word b)
{
    Deselect();
    sSel = b + 1;
    Lift(b);
    Snd(SND_OUT);
    SetMsg(StrMsgLoch, 0, FALSE);
}

/***********************************************************************
 *              TakeBack
 ***********************************************************************
 * ZWECK:       Den letzten Zug zuruecknehmen: Schraube fliegt zurueck, die
 *              Hoelzer gleiten an ihren alten Platz; gefallene kommen von
 *              unten wieder herauf.
 ***********************************************************************/
/* Zuruecknehmen ohne Physik rueckwaerts: Die Schraube fliegt zurueck, die
 * Hoelzer gleiten in StepBack an ihre gesicherte Lage, gefallene kommen
 * von unten herauf. Waehrenddessen ist das Spiel gesperrt (sBackT);
 * sRewind erlaubt dem Tipp mehrere Zuege am Stueck. */
static void
TakeBack(void)
{
    Hist __far *h;
    Plank *p;
    word   i;
    sword  x, y;

    if (!sHistN || sBackT) return;
    Deselect();
    h = HIST_LOCK();
    sBack = h[--sHistN];
    KUnlock(sHistMem);
    sBackT = BACK_STEPS;
    if (sMoves) sMoves--;
    sMode = M_GAME;
    sEndT = 0;
    sTipT = 0;
    sWarned = FALSE;
    if (sPanel) SetPanel(PN_NONE);
    KeepPlanks(sBackFrom);
    for (i = 0; i < wd.nPlank; i++) {
        p = &wd.pl[i];
        if (p->on || !sBack.pl[i].on) continue;
        p->on = TRUE;                   /* kommt von unten */
        plankWas[i] = TRUE;
        sBackFrom[i].x = sBack.pl[i].x;
        sBackFrom[i].y = fallEnd + ((sdword) p->bound << 8);
        sBackFrom[i].ang = sBack.pl[i].ang;
    }
    wd.has[sBack.to] = FALSE;
    wd.has[sBack.from] = TRUE;
    x = HoleX(sBack.to);
    y = HoleY(sBack.to);
    if (holeAir[sBack.to]) {            /* war noch unterwegs */
        for (i = 1; i < NUM_FLIGHTS; i++) {
            if (flights[i].on && flights[i].to == sBack.to) flights[i].on = FALSE;
        }
        holeAir[sBack.to] = FALSE;
    }
    Launch(FIX(x), FIX(y), 0, sBack.from);
    Snd(SND_UNDO);
    SetMsg(StrMsgNimm, 0, FALSE);
    sHudDirty |= HUD_ALL;
}

/* Ein Schritt auf dem Weg zurueck */
static void
StepBack(void)
{
    Plank *p = wd.pl;
    const PlankState *a = sBackFrom, *b = sBack.pl;
    word   i;
    sdword k, d;

    sBackT--;
    k = Ease(BACK_STEPS - (sword) sBackT, BACK_STEPS);
    for (i = 0; i < wd.nPlank; i++, p++, a++, b++) {
        if (!b->on) continue;
        if (sBackT) {
            p->x = a->x + (b->x - a->x) / 256 * k;
            p->y = a->y + (b->y - a->y) / 256 * k;
            d = (b->ang - a->ang) & 0xffffffL;          /* kuerzester Weg */
            if (d > 0x800000L) d -= 0x1000000L;
            p->ang = (a->ang + d / 256 * k) & 0xffffffL;
        } else {
            p->x = b->x;
            p->y = b->y;
            p->ang = b->ang;
            p->nPin = b->nPin;
            CopyFwd(p->pin, b->pin, MAX_PH);
            p->vx = p->vy = p->om = 0;
            p->still = 0;
        }
        Turned(p);
    }
    if (!sBackT) {
        sHudDirty |= HUD_ALL;
        if (sRewind && --sRewind) TakeBack();
        else sRewind = 0;
    }
}

/***********************************************************************
 *              Tipp
 ***********************************************************************/

/* Schrauben als Bitmaske */
/* Die Schraubenlage als Bitmaske, ein Bit je Brettloch. Damit laesst sich
 * eine Lage mit einem Vergleich wiedererkennen, was FindPath fuer den Tipp
 * braucht; mehr als 32 Loecher gibt es nicht (MAX_HOLES). */
static dword
ScrewMask(void)
{
    dword m = 0;
    word  i;

    for (i = 0; i < wd.nHole; i++) if (wd.has[i]) m |= 1L << i;
    return m;
}

/* An welcher Stelle der Loesung stehen genau diese Schrauben und noch so
 * viele Hoelzer? RUECKGABE: Nummer des naechsten Zuges, NO_HOLE = nirgends */
/* Die gespeicherte Loesung von der Anfangsstellung nachspielen und die
 * Stelle suchen, an der Schraubenlage und Zahl der uebrigen Hoelzer mit
 * der jetzigen Lage uebereinstimmen, so weit vorn wie moeglich. Verglichen
 * wird nur die Schraubenlage, nicht die genaue Lage der Hoelzer. */
static word
FindPath(dword mask, word left)
{
    dword m = 0;
    word  i, n = wd.nPlank, found = NO_HOLE;
    const byte __far *d;

    /* Anfangsstellung aus der Beschreibung des Bretts */
    d = LevelData(sLevel);
    d += 3 + d[0] * 2;
    for (i = 0; i < wd.nHole; i++) if (d[i]) m |= 1L << i;
    KUnlock(sRes[RES_LEVELS]);
    for (i = 0; i < sSolN; i++) {
        if (m == mask && n == left) found = i;  /* so weit vorn wie moeglich */
        m &= ~(1L << sSol[i][0]);
        m |= 1L << sSol[i][1];
        n = sSol[i][2];
    }
    return found;
}

/* Wie viele Zuege zurueck, bis der Weg der Loesung wieder erreicht ist? */
/* Rueckwaerts im Verlauf die erste Lage suchen, die wieder auf dem
 * Loesungsweg liegt, und zaehlen, wie viele Zuege zurueckzunehmen sind.
 * Findet sich keine, ist es der ganze Verlauf. */
static word
WayBack(void)
{
    dword m = ScrewMask();
    Hist __far *h;
    word  n, i, left, r = sHistN;

    if (!r) return 0;
    h = HIST_LOCK();
    for (n = sHistN; n; n--) {
        m &= ~(1L << h[n - 1].to);
        m |= 1L << h[n - 1].from;
        for (left = i = 0; i < wd.nPlank; i++) left += h[n - 1].pl[i].on;
        if (FindPath(m, left) != NO_HOLE) {
            r = sHistN - n + 1;
            break;
        }
    }
    KUnlock(sHistMem);
    return r;
}

/* Drei Stufen: Liegt die Lage auf dem Loesungsweg, leuchtet der naechste
 * Zug. Daneben sagt der Specht erst nur, wie viele Zuege zurueck es
 * weitergeht; erst beim zweiten Fragen nimmt er sie zurueck. Jeder Tipp
 * kostet den dritten Stern. */
static void
TryTip(void)
{
    word n;

    if (!CanPlay()) return;
    sShow = FALSE;
    if (!IsCalm() || AnyFlight()) {
        Say(StrMoment, 40);
        return;
    }
    Deselect();
    n = FindPath(ScrewMask(), PlanksLeft());
    if (n != NO_HOLE) {
        sTip[0] = sSol[n][0];
        sTip[1] = sSol[n][1];
        sTipT = 150;
        sHelped = TRUE;
        Snd(SND_TIP);
        Say(StrVielleicht, 60);
        SetMsg(StrMsgTipp, 0, FALSE);
    } else if (sWarned) {               /* zum zweiten Mal gefragt */
        sHelped = TRUE;
        sRewind = WayBack();
        TakeBack();
    } else {
        sWarned = TRUE;
        Say(StrHmm, 60);
        Snd(SND_NO);
        SetMsg(StrMsgAbseits, WayBack(), TRUE);
    }
}

/* Der Specht soll das Zusatzloch bohren */
static void
TryDrill(void)
{
    if (!CanButton(BTN_DRILL)) return;
    sShow = FALSE;
    sHelped = TRUE;
    SendBird();
    SetMsg(StrMsgBohrt, 0, FALSE);
    sHudDirty |= HUD_ALL;
}

/* ... und es ist fertig (aus StepBird) */
static void
Drilled(void)
{
    sFocusX = perchX;
    sWarned = FALSE;
    SetMsg(StrMsgGebohrt, 0, FALSE);
    sHudDirty |= HUD_ALL;
}

/* Die ganze Loesung vorfuehren */
static void
ShowSolution(void)
{
    if (sMode == M_TITLE || bird.mode != BM_SIT) return;
    StartLevel(sLevel);
    sShow = TRUE;
    sHelped = TRUE;
    sShowT = 20;
    SetMsg(StrMsgZeig, 0, FALSE);
    Say(StrSchauZu, 70);
}

/* Die Vorfuehrung benutzt denselben Weg wie der Tipp, fuehrt die Zuege aber
 * selbst aus: aufnehmen, warten, setzen, bis alles ruhig ist. Ein Klick
 * bricht sie ab; Sterne gibt es dafuer nicht. */
static void
StepShow(void)
{
    word n;

    if (!IsCalm() || AnyFlight() || sBackT || sMode != M_GAME) return;
    if (sShowT) {
        sShowT--;
        return;
    }
    if (!sSel) {
        n = FindPath(ScrewMask(), PlanksLeft());
        if (n == NO_HOLE) {
            sShow = FALSE;
            return;
        }
        sTip[0] = sSol[n][0];
        sTip[1] = sSol[n][1];
        PickUp(sTip[0]);
        sShowT = 14;
    } else {
        DoMove(sTip[0], sTip[1]);
        sShowT = 10;
    }
    SetMsg(StrMsgZeig, 0, FALSE);
}

/***********************************************************************
 *              Klick auf ein Loch
 ***********************************************************************/

/* Das geht nicht: Ton, traurig gucken, Grund sagen */
static void
Refuse(const char *why)
{
    Snd(SND_NO);
    Mood(MD_SAD, 30);
    Say(why, 50);
}

/* Die ganze Zuglogik an einem Loch: aufnehmen, wieder hineindrehen, in ein
 * freies Loch setzen oder erklaeren, warum es nicht geht. Bohrloch,
 * Holzwurm und Vorfuehrung sind Sonderfaelle davor. */
static void
PressHole(word b)
{
    word k;

    if (!CanPlay()) return;
    if (sShow) {                        /* Vorfuehrung abbrechen */
        sShow = FALSE;
        Deselect();
        SetMsg(StrMsgNimm, 0, FALSE);
        return;
    }
    if (wd.has[b]) {
        if (sSel == b + 1) {            /* wieder hineindrehen */
            Deselect();
            holeSpin[b] = 8;
            Snd(SND_IN);
            SetMsg(StrMsgNimm, 0, FALSE);
        } else if (!holeAir[b]) PickUp(b);
        return;
    }
    if (b == wd.drill && !wd.drilled) {
        Say(StrHierBohren, 60);
        return;
    }
    if (!sSel) {
        if (worm.on && worm.hole == b) {        /* den Holzwurm gekitzelt */
            worm.laugh = 36;
            Snd(SND_GIGGLE);
            Mood(MD_HAPPY, 40);
            Say(StrKicher, 45);
        } else Say(StrErstSchraube, 45);
        return;
    }
    k = Blocker(b);
    if (k == NO_HOLE) DoMove(sSel - 1, b);
    else Refuse(StrHolzDavor);
}

/* Loch bei x, y oder NO_HOLE */
static word
HitHole(sword x, sword y)
{
    word  i, best = NO_HOLE;
    sword hx, hy, d, min = Z(20);

    for (i = 0; i < wd.nHole; i++) {
        hx = HoleX(i);
        hy = HoleY(i);
        hx = (hx > x) ? hx - x : x - hx;
        hy = (hy > y) ? hy - y : y - hy;
        d = (hx > hy) ? hx + hy / 2 : hy + hx / 2;
        if (d < min) {
            min = d;
            best = i;
        }
    }
    return best;
}

/***********************************************************************
 *              Knoepfe, Tafel, Maus, Tasten
 ***********************************************************************/

static void
TryUndo(void)
{
    if (!CanButton(BTN_UNDO) && sPanel != PN_WIN) return;
    sShow = FALSE;
    TakeBack();
}

static void
Restart(void)
{
    if (sMode == M_TITLE) return;
    StartLevel(sLevel);
    Snd(SND_UNDO);
}

static void
OpenLevels(void)
{
    Deselect();
    sShow = FALSE;
    if (sMode == M_TITLE) sMode = M_GAME;
    sPick = sLevel;
    SetPanel(PN_LEVELS);
}

/* Klick, Leertaste oder Eingabe auf die Tafel */
static void
PanelOK(void)
{
    switch (sPanel) {
    case PN_TITLE:
        SetPanel(PN_NONE);
        sMode = M_GAME;
        sHudDirty |= HUD_ALL;
        SetMsg(StrMsgNimm, 0, FALSE);
        Greeting();
        break;
    case PN_LEVELS:
        if (sPick <= LastOpen()) {
            StartLevel(sPick);
            Greeting();
        } else Snd(SND_NO);
        break;
    case PN_WIN:
        if (sEndT < 20) break;
        if (!sStarsNow) {                       /* nur zugeschaut: jetzt selbst */
            StartLevel(sLevel);
            Greeting();
            break;
        }
        if (sLevel + 1 < NUM_LEVELS) {
            StartLevel(sLevel + 1);
            Greeting();
        } else OpenLevels();
        break;
    }
}

static void
PressButton(word n)
{
    if (!CanButton(n)) return;
    switch (n) {
    case BTN_UNDO:  TryUndo(); break;
    case BTN_TIP:   TryTip(); break;
    case BTN_DRILL: TryDrill(); break;
    case BTN_NEW:   Restart(); break;
    }
}

#define INSIDE(box, px, py) \
    ((px) >= (box)->l && (px) < (box)->r && (py) >= (box)->t && (py) < (box)->b)

static void
PointAt(sword x, sword y)
{
    sFocusX = x;
    sFocusY = y;
    sIdle = 0;
}

/* Ein Klick bedeutet in fester Reihenfolge: Tafel, Knoepfe, Specht, Loch.
 * Ein Knopf wirkt erst beim Loslassen auf demselben Knopf, eine Schraube
 * kann man dagegen gleich weiterziehen. */
static void
ClickAt(sword x, sword y)
{
    word i;
    static Box b;

    PointAt(x, y);
    sPress = 0;
    sCursor = NO_HOLE;
    if (sPanel) {
        if (sPanel == PN_LEVELS) {
            for (i = 0; i < NUM_LEVELS; i++) {
                LevelBox(i, &b);
                if (INSIDE(&b, x, y)) {
                    sPick = i;
                    sPanelNew = TRUE;           /* der Rahmen wandert mit */
                    PanelOK();
                    return;
                }
            }
            if (INSIDE(&solid[SOLID_PANEL], x, y)) return;
            SetPanel(PN_NONE);                  /* daneben: schliessen */
            return;
        }
        PanelOK();
        return;
    }
    for (i = 0; i < NUM_BTN; i++) {
        if (INSIDE(&solid[i], x, y)) {
            if (!CanButton(i)) return;
            sBtnDown = i + 1;
            sHudDirty |= HUD_BUTTON;
            return;
        }
    }
    BirdBox(&b);
    if (bird.mode == BM_SIT && INSIDE(&b, x, y)) {      /* er mag das */
        Mood(MD_CHEER, 40);
        Say(StrKitzelt, 45);
        Snd(SND_GIGGLE);
        return;
    }
    i = HitHole(x, y);
    if (i == NO_HOLE) return;
    PressHole(i);
    if (sSel == i + 1) sPress = i + 1;          /* vielleicht wird gezogen */
}

static void
ReleaseAt(sword x, sword y)
{
    word i;

    if (sBtnDown) {
        i = sBtnDown - 1;
        sBtnDown = 0;
        sHudDirty |= HUD_BUTTON;
        if (INSIDE(&solid[i], x, y)) PressButton(i);
        return;
    }
    /* Schraube mit gedrueckter Taste auf ein anderes Loch gezogen */
    i = HitHole(x, y);
    if (sPress && i != NO_HOLE && i != sPress - 1 && !wd.has[i]) PressHole(i);
    sPress = 0;
}

/* Auswahl mit den Pfeiltasten: das naechste Loch in Richtung dx, dy */
/* Pfeiltasten waehlen das naechste Loch in der Richtung: Kandidaten muessen
 * voraus liegen und nicht zu weit daneben, bewertet wird Voraus plus
 * doppeltes Daneben. Auf der Brettauswahl sind die Pfeile ein Raster. */
static void
MoveCursor(sword dx, sword dy)
{
    word  i, best = NO_HOLE;
    sword x, y, hx, hy, a, q, min = 32000;

    sIdle = 0;
    if (sPanel == PN_LEVELS) {
        x = (sword) sPick + dx + dy * LV_COLS;
        if (x >= 0 && x < NUM_LEVELS) sPick = x;
        sPanelNew = TRUE;
        return;
    }
    if (!CanPlay()) return;
    if (sCursor == NO_HOLE) {
        sCursor = sSel ? sSel - 1 : 0;
        return;
    }
    x = wd.hole[sCursor].x / 16;
    y = wd.hole[sCursor].y / 16;
    for (i = 0; i < wd.nHole; i++) {
        if (i == sCursor) continue;
        hx = wd.hole[i].x / 16 - x;
        hy = wd.hole[i].y / 16 - y;
        a = hx * dx + hy * dy;                  /* so weit voraus */
        q = dx ? hy : hx;                       /* so weit daneben */
        if (q < 0) q = -q;
        if (a <= 0 || q > a * 2) continue;
        if (a + q * 2 < min) {
            min = a + q * 2;
            best = i;
        }
    }
    if (best != NO_HOLE) sCursor = best;
    sFocusX = HoleX(sCursor);
    sFocusY = HoleY(sCursor);
}

/***********************************************************************
 *              Geschafft!
 ***********************************************************************/

/* Sterne: einer fuer geschafft, zwei fuer nicht viel laenger als die
 * Vorgabe, drei nur ohne Tipp und Bohren und hoechstens zwei Zuege darueber.
 * Gespeichert wird nur, wenn es besser ist als bisher. */
static void
Win(void)
{
    sMode = M_OVER;
    sEndT = 0;
    Deselect();
    WormAway();
    /* drei Sterne: ohne Hilfe und kaum laenger als die Vorgabe */
    sStarsNow = 1;
    if (sMoves <= ParMoves() + ParMoves() / 2 + 2) sStarsNow = 2;
    if (!sHelped && sMoves <= ParMoves() + 2) sStarsNow = 3;
    if (sShow) sStarsNow = 0;                   /* nur zugeschaut */
    sShow = FALSE;
    if (sStarsNow > sSave.stars[sLevel]) sSave.stars[sLevel] = sStarsNow;
    Snd(SND_WIN);
    Mood(MD_CHEER, 200);
    Say(StrHurra, 80);
    SetMsg(StrMsgFertig, 0, TRUE);
    Scatter((brdL + brdR) / 2, brdT + Z(120), NUM_BITS, 0, NUM_CONFETTI, 7);
}

static void
StepWin(void)
{
    word k;

    sEndT++;
    if (sEndT == 20) SetPanel(PN_WIN);
    if (sEndT > 20 && sEndT < 60 && (sEndT - 24) % 10 == 0) {   /* Sterne */
        k = (sEndT - 24) / 10;
        if (k < sStarsNow) {
            sPanelNew = TRUE;
            Snd(SND_STAR);
        }
    }
    if (sEndT < 120 && sEndT % 24 == 0) {
        Scatter(brdL + (sword) Rnd(brdR - brdL), brdT + Z(20), 8, 0, NUM_CONFETTI, 5);
    }
}

/***********************************************************************
 *              Step
 ***********************************************************************
 * ZWECK:       Ein Schritt (1/30 Sekunde) fuer das ganze Spiel.
 * AUFGERUFEN:  GameStep (specht.c)
 ***********************************************************************/
/* Der Herzschlag: Physik oder Zurueckgleiten, Fluege, Siegpruefung,
 * Vorfuehrung, Leuchtmarkierungen, Umgebung. Die Festgefahren-Pruefung
 * laeuft nur, wenn gerade alles zur Ruhe kam, weil Blocker fuer alle
 * Loecher sonst jeden Schritt kosten wuerde. */
static void
Step(void)
{
    word    i;
    Boolean was, knock = FALSE;
    Plank  *p;

    sClock++;
    if (sQuiet) sQuiet--;
    if (sClock % 5 == 0) sPulse = (sPulse + 1) & 3;

    if (sBackT) StepBack();
    else if (PhysStep()) {
        for (i = 0, p = wd.pl; i < wd.nPlank; i++, p++) {
            if (p->knock) knock = TRUE;
            p->knock = 0;
            if (plankWas[i] && !p->on) {        /* unten angekommen */
                sword x = brdX + (SCR(PX16(p->x)) >> 4);
                Dust(x, H - Z(4));
                Dust(x - Z(16), H - Z(2));
                Dust(x + Z(16), H - Z(2));
                CHIPS(x, H - Z(10), 4);
                Snd(SND_THUD);
                if (bird.mood != MD_CHEER) Mood(MD_HAPPY, 30);
                if (Rnd(3) == 0) Say(Rnd(2) ? StrRums : StrPrima, 40);
            }
            plankWas[i] = p->on;
        }
        if (knock) SndSoft(SND_KNOCK);
        was = IsCalm();
        /* alles zur Ruhe gekommen: geht es ueberhaupt noch weiter? */
        if (was && sMode == M_GAME && PlanksLeft()) {
            for (i = 0; i < wd.nHole && Blocker(i) != NO_HOLE; i++) ;
            if (i == wd.nHole) {
                SetMsg(StrMsgFest, 0, TRUE);
                Say(StrOhje, 60);
                Mood(MD_SAD, 60);
            }
        }
    }
    StepFlights();
    if (sMode == M_GAME && !sBackT && !PlanksLeft() && !AnyFlight()) Win();
    if (sMode == M_OVER) StepWin();
    if (sShow) StepShow();

    /* was leuchtet? */
    if (sTipT) sTipT--;
    for (i = 0; i < wd.nHole; i++) {
        byte m = holeMark[i] & MK_FREE;
        if (!(sClock & 3) || !sSel) {           /* Blocker rechnet laenger */
            m = (sSel && (sOpts & OPT_HINTS) && !sShow && Blocker(i) == NO_HOLE) ? MK_FREE : 0;
        }
        if (sTipT && (i == sTip[0] || i == sTip[1])) m |= MK_TIP;
        if (i == sCursor && !sPanel) m |= MK_CURSOR;
        holeMark[i] = m;
    }

    StepBird();
    StepGuests();
    StepBits();
    if (sBubText && !--sBubT) {
        sBubText = NULL;
        sBubNew = TRUE;
    }
    if (sMode == M_GAME && !sShow && ++sIdle == SLEEP_AFTER) Mood(MD_SLEEP, 0);
    if (bird.mood == MD_SLEEP && sIdle < SLEEP_AFTER) {         /* aufgewacht */
        Mood(MD_NONE, 0);
        Say(NULL, 0);
    }
    if (sIdle > 30000) sIdle = 30000;
}
