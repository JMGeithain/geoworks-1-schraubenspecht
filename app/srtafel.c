/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     srtafel.c  -  Leiste, Knoepfe, Sprechblase und Tafel
 *
 *  Alles mit Schrift zeichnet GEOS direkt. Die Leiste oben sagt, was zu
 *  tun ist; die Tafel liegt ueber dem Brett: Titel, Auswahl der Bretter
 *  und "Geschafft!".
 *
 ***********************************************************************/

/***********************************************************************
 *              Farben
 ***********************************************************************/

/* Schrift und Flaechen haben immer die 16 Standardfarben, passend zu den
 * Fenstern von GeoWorks */
#define CL_BLACK    C_BLACK
#define CL_WHITE    C_WHITE
#define CL_BAR      C_LIGHT_GRAY        /* GEOS-Grau */
#define CL_BARD     C_DARK_GRAY         /* Schattenkante */
#define CL_TITLE    C_BLUE              /* Kopfzeilen */
#define CL_ACCENT   C_RED               /* hervorgehobener Text */
#define CL_GOLD     C_YELLOW            /* Sterne */

#define TextColor(c)    KTextColor(c)
static void
Fill(word c, sword l, sword t, sword r, sword b)
{
    if (l >= r || t >= b) return;
    KAreaColor(c);
    KFillRect(l, t, r - 1, b - 1);      /* GeoWorks 1 zaehlt den Rand mit */
}

/***********************************************************************
 *              Text
 ***********************************************************************/

static char  tBuf[80];                  /* hier werden Texte zusammengesetzt */
static word  tLen;

static void
TNew(void)
{
    tLen = 0;
    tBuf[0] = 0;
}

/* Text anhaengen */
static void
TStr(const char *s)
{
    while (*s && tLen < sizeof(tBuf) - 1) tBuf[tLen++] = *s++;
    tBuf[tLen] = 0;
}

/* Zahl anhaengen */
static void
TNum(word v)
{
    static char d[6];
    word n = 5;

    d[5] = 0;
    do {
        d[--n] = (char) ('0' + v % 10);
        v /= 10;
    } while (v);
    TStr(d + n);
}

/***********************************************************************
 *              Font
 ***********************************************************************
 * ZWECK:       Schrift Berkeley einstellen; sie waechst mit dem Fenster.
 * PARAMETER:   size    Punktgroesse bei 1fach
 * HINWEIS:     Berkeley ist Punkt fuer Punkt gezeichnet und nur in den
 *              Groessen aus points[] vorhanden. Genommen wird die groesste,
 *              die nicht ueber die gewuenschte hinausgeht. fontDY rueckt den
 *              Text um den halben Unterschied nach unten, damit er in seiner
 *              Zeile mittig bleibt. Die Breiten der Zeichen stehen in
 *              berkwidth.inc.
 ***********************************************************************/
static const byte *fontW;               /* Breiten der Zeichen ab ' ' */
static sword       fontDY;
static word        fontN = 0xffff;      /* zuletzt gewaehlt: Index in points */
static const byte  points[4] = { 10, 12, 14, 18 };

static void
Font(word size)
{
    static const byte *const widths[4] = { bw10, bw12, bw14, bw18 };
    word n, want = Z(size);

    for (n = 3; n && points[n] > want; n--) ;
    fontW = widths[n];
    fontDY = ((sword) want - (sword) points[n]) / 2;
    fontN = n;
    KSetFont(points[n]);
}

/* Breite von tBuf */
static sword
TWidth(void)
{
    word i, w = 0;

    for (i = 0; i < tLen; i++) w += fontW[(byte) tBuf[i] - ' '];
    return (sword) w;
}

/* tBuf zeichnen: ab x, um x zentriert oder bis x */
#define AT_LEFT     0
#define AT_MID      1
#define AT_RIGHT    2
static void
TDraw(word how, sword x, sword y)
{
    sword w = TWidth();

    if (how == AT_MID) x -= w / 2;
    if (how == AT_RIGHT) x -= w;
    if (tLen) KDrawText(x, y + fontDY, tBuf, tLen);
}

/* tBuf in die Breite einpassen: erst kleiner schreiben, dann kuerzen */
static void
TFit(sword width, word size)
{
    while (fontN && TWidth() > width) Font(--size);
    while (tLen > 1 && TWidth() > width) tBuf[--tLen] = 0;
}

/* Einen Text zeichnen */
static void
TLine(word how, sword x, sword y, word col, const char *text)
{
    TextColor(col);
    TNew();
    TStr(text);
    TDraw(how, x, y);
}

/***********************************************************************
 *              Leiste oben und Knoepfe
 ***********************************************************************/

/* Kasten mit Kante wie die GEOS-Bedienelemente: raised = erhaben,
 * sonst eingelassen; fill = Farbe innen */
static void
Bevel(sword l, sword t, sword r, sword b, Boolean raised, word fill)
{
    Fill(raised ? CL_WHITE : CL_BARD, l, t, r, b);
    Fill(raised ? CL_BARD : CL_WHITE, l + 1, t + 1, r, b);
    Fill(fill, l + 1, t + 1, r - 1, b - 1);
}

/* Die vier Knoepfe sind selbst gezeichnet, verhalten sich aber wie echte:
 * gedrueckt um einen Punkt verschoben, nicht benutzbar eingraviert. Ob ein
 * Knopf geht, entscheidet CanButton in der Logik. */
static void
PaintButton(word n)
{
    static const char *const texts[NUM_BTN] = { StrZurueck, StrTipp, StrBohren, StrNeu };
    const Box *b = &solid[n];
    Boolean can = CanButton(n);
    sword   x = (b->l + b->r) / 2, y = (b->t + b->b) / 2 - Z(6);
    sword   i = (sBtnDown == n + 1) ? 1 : 0;

    Fill(CL_BLACK, b->l, b->t, b->r, b->b);
    Bevel(b->l + 1, b->t + 1, b->r - 1, b->b - 1, !i, CL_BAR);
    Font(10);
    if (!can) TLine(AT_MID, x + 1, y + 1, CL_WHITE, texts[n]);  /* nicht waehlbar */
    TLine(AT_MID, x + i, y + i, can ? CL_BLACK : CL_BARD, texts[n]);
}

/* Teile von HUD_... neu zeichnen */
/* Die Leiste: links Brettnummer und Mitteilung, rechts Zuege und Vorgabe.
 * Das Zeichen # im Text wird durch sMsgNum ersetzt, damit die Texte
 * uebersetzbar bleiben und die Zahl trotzdem im Satz steht. */
static void
PaintHud(word parts)
{
    sword x = W - Z(8);
    word  i;

    if (parts & HUD_MSG) {
        Fill(CL_BAR, 0, 0, W, hudH - 1);
        Fill(CL_WHITE, 0, 0, W, 1);
        Fill(CL_BLACK, 0, hudH - 1, W, hudH);
        Font(12);
        if (sMode != M_TITLE) {                 /* rechts: Zuege und Vorgabe */
            TNew();
            TStr(StrZuege);
            TNum(sMoves);
            TStr(StrZiel);
            TNum(ParMoves());
            TextColor(CL_TITLE);
            TDraw(AT_RIGHT, x, Z(2));
            x -= Z(120);
        }
        TNew();
        if (sMode != M_TITLE) {
            TStr(StrBrett);
            TNum(sLevel + 1);
            TStr(":  ");
        }
        TStr(sNoteT ? sNote : sMsg);
        if (sMsgNum && !sNoteT) {                          /* Zahl fuer das Zeichen # */
            for (i = 0; i < tLen && tBuf[i] != '#'; i++) ;
            if (i < tLen) {
                static char rest[60];
                strcpy(rest, tBuf + i + 1);
                tLen = i;
                TNum(sMsgNum);
                TStr(rest);
            }
        }
        TextColor(sNoteT ? CL_TITLE : sMsgLoud ? CL_ACCENT : CL_BLACK);
        TFit(x - Z(10), 12);
        TDraw(AT_LEFT, Z(8), Z(2));
    }
    if (parts & HUD_BUTTON) {
        for (i = 0; i < NUM_BTN; i++) PaintButton(i);
    }
}

/* Sprechblase beschriften, falls Compose sie eben neu gemalt hat */
static void
PaintSpeech(void)
{
    if (!sSpeech) return;
    sSpeech = FALSE;
    if (!sBubText) return;
    Font(10);
    TNew();
    TStr(sBubText);
    TFit(bubR - bubL - Z(8), 10);
    TextColor(CL_BLACK);
    TDraw(AT_MID, (bubL + bubR) / 2, (bubT + bubB) / 2 - Z(6));
}

/***********************************************************************
 *              Tafel: Titel und Spielende
 ***********************************************************************/

/* Grundplatte wie ein GEOS-Dialog: erhabene graue Flaeche mit Kopfzeile */
static void
PanelFrame(const char *head)
{
    const Box *p = &solid[SOLID_PANEL];

    Fill(CL_BLACK, p->l, p->t, p->r, p->b);
    Bevel(p->l + 1, p->t + 1, p->r - 1, p->b - 1, TRUE, CL_BAR);
    Bevel(p->l + 5, p->t + 5, p->r - 5, p->b - 5, FALSE, CL_BAR);
    Fill(CL_TITLE, p->l + 6, p->t + 6, p->r - 6, p->t + ZP(25));
    Font(12);
    TLine(AT_MID, (p->l + p->r) / 2, p->t + ZP(9), CL_WHITE, head);
}

/* Kleiner Stern aus Rechtecken, Mitte x, y (Auswahl der Bretter) */
static void
TinyStar(sword x, sword y, word col)
{
    sword e = ZP(1);

    Fill(col, x - 3 * e, y - e, x + 3 * e + 1, y + 1);
    Fill(col, x - e, y - 3 * e, x + e + 1, y + 2 * e);
    Fill(col, x - 2 * e, y, x + 2 * e + 1, y + 2 * e);
}

/* Auswahl der Bretter: Feld n auf der Tafel */
static void
LevelBox(word n, Box *b)
{
    const Box *p = &solid[SOLID_PANEL];

    b->l = p->l + ZP(12) + (sword) (n % LV_COLS) * ZP(LV_W);
    b->t = p->t + ZP(30) + (sword) (n / LV_COLS) * ZP(LV_H);
    b->r = b->l + ZP(LV_W - 3);
    b->b = b->t + ZP(LV_H - 3);
}

static void
PaintLevels(void)
{
    word i, k;
    static Box b;

    for (i = 0; i < NUM_LEVELS; i++) {
        LevelBox(i, &b);
        Fill(i == sPick ? CL_ACCENT : CL_BLACK, b.l - 1, b.t - 1, b.r + 1, b.b + 1);
        if (i == sPick) Fill(CL_ACCENT, b.l - 2, b.t - 2, b.r + 2, b.b + 2);
        Bevel(b.l, b.t, b.r, b.b, TRUE, i > LastOpen() ? CL_BARD : CL_BAR);
        Font(10);
        TNew();
        TNum(i + 1);
        TextColor(i > LastOpen() ? CL_BAR : CL_BLACK);
        TDraw(AT_MID, (b.l + b.r) / 2, b.t + ZP(1));
        for (k = 0; k < sSave.stars[i]; k++) {
            TinyStar((b.l + b.r) / 2 + ZP(8) * ((sword) k * 2 - sSave.stars[i] + 1) / 2,
                     b.b - ZP(4), CL_ACCENT);
        }
    }
}

/* Bild auf die graue Tafel setzen */
static void
PanelSprite(word nr, sword x, sword y)
{
    static Box b;

    SpriteBox(nr, x, y, &b);
    b.l &= ~7;
    b.r = (b.r + 7) & ~7;
    if (!CanvasOpen(b.l, b.t, b.r, b.b)) return;
    FillBox(b.l, b.t, b.r, b.b, COL(CR_GRAY, 10));      /* wie CL_BAR */
    DrawSprite(nr, x, y);
    CanvasShow();
}

/* Die drei Tafeln: Titel mit Anleitung, Brettauswahl und Geschafft mit
 * Sternen, Zugzahl und passendem Satz. Die Sterne erscheinen nacheinander
 * (sEndT), darum fragt die Tafel bei jedem Zeichnen die Zeit ab. */
static void
PaintPanel(void)
{
    const Box *p = &solid[SOLID_PANEL];
    sword mid = (p->l + p->r) / 2, y = p->t + ZP(30);
    word  i, n;

    switch (sPanel) {
    case PN_TITLE:
        PanelFrame(StrWillkommen);
        Font(18);
        TLine(AT_MID, mid + 1, y + 1, CL_WHITE, StrName);
        TLine(AT_MID, mid, y, CL_TITLE, StrName);
        Font(10);
        TLine(AT_MID, mid, y + ZP(24), CL_BLACK, StrTitel1);
        TLine(AT_MID, mid, y + ZP(37), CL_BLACK, StrTitel2);
        TLine(AT_MID, mid, y + ZP(50), CL_BLACK, StrTitel3);
        Font(10);
        TLine(AT_MID, mid, y + ZP(70), CL_ACCENT, StrTitel4);
        break;
    case PN_LEVELS:
        PanelFrame(StrAuswahl);
        PaintLevels();
        break;
    case PN_WIN:
        PanelFrame(StrGeschafft);
        n = sStarsNow;
        for (i = 0; i < 3; i++) {
            PanelSprite(i < n && sEndT >= 24 + i * 10 ? SP_GOLD : SP_GREY,
                        mid + ((sword) i - 1) * ZP(40), y + ZP(20));
        }
        Font(10);
        TNew();
        TNum(sMoves);
        TStr(StrZuegeEnde);
        TNum(ParMoves());
        TStr(")");
        TextColor(CL_BLACK);
        TDraw(AT_MID, mid, y + ZP(44));
        if (!n) {
            TLine(AT_MID, mid, y + ZP(57), CL_BLACK, StrGezeigt);
        } else if (n < 3) {
            TLine(AT_MID, mid, y + ZP(57), CL_BLACK, sHelped ? StrOhneHilfe : StrKuerzer);
        } else TLine(AT_MID, mid, y + ZP(57), CL_BLACK, StrPerfekt);
        Font(10);
        TLine(AT_MID, mid, y + ZP(74), CL_ACCENT,
              !n ? StrJetztDu : sLevel + 1 < NUM_LEVELS ? StrWeiter : StrAlle);
        break;
    }
}
