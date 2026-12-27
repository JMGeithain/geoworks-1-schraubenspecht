/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srbeweg.c  -  alles, was lebt und fliegt
 *
 *  Der Specht, der Holzwurm, der Schmetterling, die Wolken, Schrauben in
 *  der Luft, Sterne, Konfetti, Spaene und Staub. Die Hoelzer bewegt
 *  srphysik.c. Alles hier rechnet in Bildpunkten (meist 1/16).
 *
 ***********************************************************************/

/* Zufallszahl 0 .. n-1 */
static dword sSeed;
/* Eigener Zufall statt der Bibliothek: ein einfacher linearer Generator,
 * dessen Folge auf jedem Rechner gleich ist. Gebraucht nur fuer Verzierung
 * und Streuung; der Startwert kommt beim Programmstart aus der Uhr. */
static word
Rnd(word n)
{
    sSeed = sSeed * 1103515245L + 12345;
    return (word) (sSeed >> 16) % n;
}

/* Verlauf t / dur von 0 bis 256, mit sanftem Anfang und Ende */
/* Ease macht aus gleichfoermiger Zeit eine Bewegung mit sanftem Anfang und
 * Ende (Kosinusform), Rueckgabe 0 bis 256; MIX mischt damit zwei Orte.
 * Fliegende Schrauben, Specht und Zurueckgleiten benutzen denselben
 * Verlauf. */
static sword
Ease(sword t, sword dur)
{
    if (t >= dur) return 256;
    return 128 - (Cos((word) ((dword) 32768L * (word) t / (word) dur)) >> 7);
}
#define MIX(a, b, k)    ((a) + Mul8((b) - (a), (k)))

/***********************************************************************
 *              Sterne, Konfetti, Spaene, Staub
 ***********************************************************************/

/* Ein Stern bei x, y (Bildpunkte) */
/* Sterne, Konfetti und Staub sind feste Felder mit Ringzeiger: Neue
 * Teilchen ueberschreiben die aeltesten, statt Speicher zu fordern. Ein
 * Effekt kann so nie fehlschlagen, hoechstens verschwinden alte Teilchen
 * frueher. */
static void
Sparkle(sword x, sword y)
{
    static word next;
    Star *s = &stars[next];

    if (++next == NUM_STARS) next = 0;
    s->on = TRUE;
    s->t = 9 + Rnd(6);
    s->x = FIX(x);
    s->y = FIX(y);
    s->vx = (sword) Rnd(FIX(Z(4))) - FIX(Z(2));
    s->vy = (sword) Rnd(FIX(Z(4))) - FIX(Z(3));
}

/* n Schnipsel bei x, y; Farben ab first, num Stueck */
static void
Scatter(sword x, sword y, word n, byte first, byte num, sword speed)
{
    static word next;
    Bit *c;

    while (n--) {
        c = &bits[next];
        if (++next == NUM_BITS) next = 0;
        c->on = TRUE;
        c->col = first + (byte) Rnd(num);
        c->x = FIX(x);
        c->y = FIX(y);
        c->vx = (sword) Rnd(FIX(Z(speed * 2))) - FIX(Z(speed));
        c->vy = -(sword) Rnd(FIX(Z(speed + 2)));
        c->turn = Rnd(60000);
        c->spin = 1500 + Rnd(5000);
    }
}
#define CHIPS(x, y, n)  Scatter(x, y, n, NUM_CONFETTI, NUM_BITCOL - NUM_CONFETTI, 4)

static void
Dust(sword x, sword y)
{
    static word next;
    Puff *u = &puffs[next];

    if (++next == NUM_PUFFS) next = 0;
    u->on = TRUE;
    u->t = 0;
    u->x = x;
    u->y = y;
}

/* Alle Teilchen einen Schritt: Sterne sinken und schrumpfen, Konfetti
 * faellt langsamer als Holzspaene und wird gebremst, Staub steigt und
 * loescht sich nach festen Schritten. Die Zahlen sind Anschauungswerte
 * ohne Herkunft im Code. */
static void
StepBits(void)
{
    Star *s;
    Bit  *c;
    Puff *u;

    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on) continue;
        if (!--s->t) s->on = FALSE;
        s->x += s->vx;
        s->y += s->vy;
        s->vy += Z(3);
        s->size = (byte) (s->t > 8 ? 2 : s->t > 4 ? 1 : 0);
    }
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        c->x += c->vx;
        c->y += c->vy;
        c->vy += Z(c->col < NUM_CONFETTI ? 3 : 7);
        if (c->col < NUM_CONFETTI && c->vy > FIX(Z(3))) c->vy = FIX(Z(3));
        c->vx -= c->vx / 32;
        c->turn += c->spin;
        if (PIX(c->y) > H || c->x < 0 || PIX(c->x) > W) c->on = FALSE;
    }
    for (u = puffs; u < puffs + NUM_PUFFS; u++) {
        if (u->on && ++u->t >= 12) u->on = FALSE;
        if (u->on && u->t % 3 == 0) u->y -= Z(1);
    }
}

/***********************************************************************
 *              Schrauben in der Luft
 ***********************************************************************/

/* Schraube aus Loch b heben; sie schwebt, bis Launch oder PutBack kommt */
/* Die aufgenommene Schraube heben: In der Physik steckt sie noch im Loch,
 * nur holeAir sagt dem Zeichner, dass sie schwebt. Erst DoMove aendert die
 * Physik wirklich. */
static void
Lift(word b)
{
    Flight *f = &flights[FL_HELD];
    sword   x, y;

    x = HoleX(b);
    y = HoleY(b);
    f->on = TRUE;
    f->to = NO_HOLE;
    f->t = 0;
    f->x = FIX(x);
    f->y = FIX(y);
    f->z = 0;
    holeAir[b] = TRUE;
}

/* Ankunft: Schraube dreht sich in Loch b hinein */
static void
Arrive(Flight *f)
{
    sword x, y;

    f->on = FALSE;
    holeAir[f->to] = FALSE;
    holeSpin[f->to] = 8;
    x = HoleX(f->to);
    y = HoleY(f->to);
    Sparkle(x + Z(6), y - Z(6));
    Sparkle(x - Z(6), y - Z(4));
    SndSoft(SND_IN);
}

/* Schraube von Punkt x, y, z zum Loch b schicken */
/* Eine Schraube sichtbar zu ihrem Loch schicken. Sind alle Flugplaetze
 * besetzt, landet die aelteste sofort (Arrive), statt den neuen Flug zu
 * verwerfen. */
static void
Launch(sword x, sword y, sword z, word b)
{
    Flight *f;

    for (f = flights + 1; f < flights + NUM_FLIGHTS - 1 && f->on; f++) ;
    if (f->on) Arrive(f);
    f->on = TRUE;
    f->to = (byte) b;
    f->t = 0;
    f->sx = f->x = x;
    f->sy = f->y = y;
    f->sz = f->z = z;
    holeAir[b] = TRUE;
}

/* Schwebende und fliegende Schrauben: Die aufgenommene steigt und wippt,
 * fliegende folgen einer Ease-Bahn mit Hoehenbogen und drehen sich. sFocus
 * folgt dem Flug, damit der Specht hinterherschaut. Angekommene drehen
 * sich im Loch noch kurz weiter (holeSpin). */
static void
StepFlights(void)
{
    Flight *f = &flights[FL_HELD];
    sword   k, x, y;
    word    i;

    if (f->on) {                        /* schwebt ueber dem Loch */
        f->t++;
        k = (f->t < 6) ? (sword) f->t : 6;
        f->z = FIX(Z(9)) * k / 6 + (Z(24) * (Sin(f->t * 1400) >> 7)) / 128;
        f->turn = (f->t < 8) ? (byte) (f->t % 6) : (byte) (f->t / 5 % 6);
    }
    for (f = flights + 1; f < flights + NUM_FLIGHTS; f++) {
        if (!f->on) continue;
        if (++f->t >= FLY_STEPS) {
            Arrive(f);
            continue;
        }
        x = HoleX(f->to);
        y = HoleY(f->to);
        k = Ease(f->t, FLY_STEPS);
        f->x = MIX(f->sx, FIX(x), k);
        f->y = MIX(f->sy, FIX(y), k);
        f->z = MIX(f->sz, 0, k) + Mul14(FIX(Z(30)), Sin((word) ((dword) 32768L * f->t / FLY_STEPS)));
        f->turn = (byte) (f->t % 6);
        sFocusX = PIX(f->x);
        sFocusY = PIX(f->y);
    }
    for (i = 0; i < wd.nHole; i++) {
        if (!holeSpin[i]) continue;
        holeSpin[i]--;
        holeTurn[i] = (byte) ((holeTurn[i] + 5) % 6);
    }
}

static Boolean
AnyFlight(void)
{
    word i;

    for (i = 1; i < NUM_FLIGHTS; i++) if (flights[i].on) return TRUE;
    return FALSE;
}

/***********************************************************************
 *              Der Specht
 ***********************************************************************/

/* Er sagt etwas; NULL = still */
static void
Say(const char *text, word t)
{
    if (bird.mode != BM_SIT) return;
    sBubText = text;
    sBubT = t;
    sBubNew = TRUE;
}

/* Stimmung MD_... fuer t Schritte */
static void
Mood(byte mood, word t)
{
    bird.mood = mood;
    bird.moodT = t;
}

/* Er fliegt los, um das Zusatzloch zu bohren */
static void
SendBird(void)
{
    Say(NULL, 0);
    bird.mode = BM_GO;
    bird.t = 0;
    bird.hop = 0;
}

static void
SetBird(byte pic, sword x, sword y)
{
    if (bird.pic != pic || bird.x != x || bird.y != y) bird.moved = TRUE;
    bird.pic = pic;
    bird.x = x;
    bird.y = y;
}

/* Der Specht als Zustandsmaschine: sitzen, zum Brett fliegen, bohren,
 * zurueck. Beim Sitzen schaut er zum sFocus, blinzelt in festen Abstaenden
 * und zeigt seine Stimmung; beim Sprechen bewegt sich der Schnabel im Takt
 * der Restzeit. Nach 40 Bohrschritten meldet Drilled das fertige Loch. */
static void
StepBird(void)
{
    static const byte hop[10] = { 3, 6, 8, 9, 9, 8, 6, 3, 0, 0 };
    byte  eye, beak = 0;
    sword hx, hy, k, x, y;

    bird.t++;
    if (bird.mode != BM_SIT) {
        hx = HoleX(wd.drill);
        hy = HoleY(wd.drill);
        hx += Z(26);                            /* Koerpermitte im Flug */
        hy += Z(8);
        if (bird.mode == BM_PECK) {
            k = bird.t % 5;
            SetBird(k < 2 ? SP_PECK1 : SP_PECK0, hx - Z(26), hy - Z(8));
            if (k == 0) {
                Snd(SND_PECK);
                CHIPS(hx - Z(26), hy - Z(8), 3);
            }
            if (bird.t >= 40) {
                bird.mode = BM_BACK;
                bird.t = 0;
                wd.drilled = TRUE;
                Dust(hx - Z(26), hy - Z(8));
                Drilled();
            }
            return;
        }
        k = Ease(bird.t, 26);
        if (bird.mode == BM_BACK) k = 256 - k;
        x = MIX(perchX, hx, k);
        y = MIX(perchY - Z(50), hy, k) - Mul14(Z(36), Sin((word) (k * 128)));
        SetBird((bird.mode == BM_GO ? SP_FLYL0 : SP_FLYR0) + ((bird.t >> 1) & 1), x, y);
        if (bird.t >= 26) {
            bird.t = 0;
            if (bird.mode == BM_GO) bird.mode = BM_PECK;
            else {
                bird.mode = BM_SIT;
                Mood(MD_HAPPY, 40);
            }
        }
        return;
    }

    if (bird.moodT && !--bird.moodT) bird.mood = MD_NONE;
    /* wohin schaut er? */
    x = sFocusX - bird.x;
    y = sFocusY - (bird.y - Z(68));
    eye = EY_FRONT;
    if (x < -Z(40)) eye = EY_LEFT;
    else if (x > Z(30)) eye = EY_RIGHT;
    else if (y > Z(40)) eye = EY_DOWN;
    else if (y < -Z(20)) eye = EY_UP;
    if (sClock % 97 < 30 && !AnyFlight() && !sSel) eye = EY_FRONT;
    if (sClock % 83 < 4) eye = EY_CLOSED;       /* blinzeln */
    k = 0;
    switch (bird.mood) {
    case MD_HAPPY:
        eye = EY_HAPPY;
        beak = 1;
        break;
    case MD_SAD:
        eye = EY_SAD;
        break;
    case MD_CHEER:
        eye = EY_HAPPY;
        beak = 1;
        k = hop[bird.t % 10];
        break;
    case MD_SLEEP:
        eye = EY_CLOSED;
        if (bird.t % 90 == 0) Say(StrZzz, 50);
        break;
    }
    if (sBubText && sBubT > 20 && bird.mood != MD_SLEEP) beak = (byte) ((sBubT >> 2) & 1);
    if (eye != bird.eye || beak != bird.beak) bird.face = TRUE;
    bird.eye = eye;
    bird.beak = beak;
    SetBird(bird.mood == MD_CHEER && bird.t % 20 < 14 ? SP_CHEER : SP_SIT, perchX, perchY - Z(k));
}

/***********************************************************************
 *              Holzwurm, Schmetterling, Wolken
 ***********************************************************************/

static void
WormAway(void)
{
    if (worm.on) worm.moved = TRUE;
    worm.on = FALSE;
    worm.wait = 200 + Rnd(400);
}

/* Der Holzwurm ist Verzierung mit Regeln: nur bei Ruhe, nur in ein freies
 * Loch, und weg, sobald dort eine Schraube landet oder es unruhig wird.
 * Seine Bildfolge und Zeiten sind Anschauungswerte. */
static void
StepWorm(void)
{
    byte pic = 0;
    word b;

    if (!worm.on) {
        if (worm.wait) {
            worm.wait--;
            return;
        }
        if (!(sOpts & OPT_GUESTS) || sMode == M_TITLE || !IsCalm()) return;
        b = Rnd(wd.nHole);
        if (Blocker(b) != NO_HOLE || holeAir[b]) {
            worm.wait = 20;
            return;
        }
        worm.on = TRUE;
        worm.hole = (byte) b;
        worm.t = 0;
        worm.laugh = 0;
        worm.pic = 0xff;
    }
    if (wd.has[worm.hole] || !IsCalm()) {       /* schnell weg! */
        WormAway();
        return;
    }
    worm.t++;
    if (worm.laugh) {
        worm.laugh--;
        pic = 4;
    } else if (worm.t < 8 || worm.t > 152) pic = 0;
    else if (worm.t < 14 || worm.t > 146) pic = 1;
    else pic = (byte) (2 + ((worm.t / 24) & 1));
    if (worm.t > 160 && !worm.laugh) {
        WormAway();
        return;
    }
    if (pic != worm.pic) worm.moved = TRUE;
    worm.pic = pic;
}

/* Schmetterling und Wolken nur mit Option: Der Schmetterling fliegt mit
 * zwei ueberlagerten Sinuswellen quer durchs Fenster, Wolken bewegen sich
 * nur jeden achten Schritt und abwechselnd, damit sie kaum Neuzeichnen
 * kosten. */
static void
StepGuests(void)
{
    static const byte wings[4] = { 0, 1, 2, 1 };
    word i;

    StepWorm();
    if (fly.on) {
        fly.t++;
        fly.x += FIX(Z(2));
        fly.y = FIX(fly.ground) + Mul14(FIX(Z(22)), Sin(fly.t * 900)) +
                Mul14(FIX(Z(5)), Sin(fly.t * 3300));
        fly.dir = wings[(fly.t >> 1) & 3];
        if (PIX(fly.x) > W + Z(16)) {
            fly.on = FALSE;
            fly.wait = 400 + Rnd(700);
        }
    } else if (fly.wait) fly.wait--;
    else if ((sOpts & OPT_GUESTS) && !sPanel) {
        fly.on = TRUE;
        fly.t = 0;
        fly.x = -FIX(Z(14));
        fly.ground = hudH + Z(50) + (sword) Rnd(H - hudH - Z(120));
    }
    if (!(sOpts & OPT_GUESTS) || sClock % 8) return;
    for (i = 0; i < NUM_CLOUDS; i++) {          /* ziehen gemaechlich */
        if (((sClock >> 3) + i) & 1) continue;
        clouds[i].x++;
        if (clouds[i].x > W) clouds[i].x = -SPR_W(SP_CLOUD0);
        clouds[i].moved = TRUE;
    }
}
