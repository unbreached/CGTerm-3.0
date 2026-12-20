/* A little five-page diskmag. The terminal and the network are never
 * used to render the sample board, release label or demo effects. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "signal_draw.h"
#include "signal_scene.h"
#include "signal_logo.h"
#include "version.h"
#include "config.h"

#define T(en, sv, de) (cfg_language == 1 ? (sv) : cfg_language == 2 ? (de) : (en))
static const Uint32 colors[] = {ACCENT, MINT, 0xffcb82, 0xff95bc, VIOLET};
static void stars(int x, int y, int w, int h, unsigned ticks) {
  rect(x, y, w, h, 0, 0x080c19);
  for (unsigned i = 0; i < 110; i++) {
    int pos = (i * 429u + ticks / (7 + i % 21)) % (w - 5);
    rect(x + 2 + pos, y + 2 + (i * 103 % (h - 4)), i % 4 ? 1 : 3, 1, 0, i % 3 ? OUTLINE : DIM);
  }
}

/* Copper bars and a seven-row chrome logo. */
static void cover(unsigned ticks) {
  stars(61, 131, 838, 142, ticks);
  for (int i = 0; i < 7; i++) {
    int y = 192 + (int)(51 * sin(ticks * .002 + i * .12));
    rect(61, y + i * 3, 838, 3, 0, i == 3 ? 0x875fe0 : i % 2 ? 0x553384 : 0x30264b);
  }
  static const Uint32 ramp[] = {0xffffff, 0xaffffc, 0x60edff, 0x24adff, 0x806aff, 0xc089ff, 0xffb0e8};
  for (int depth = 6; depth >= 0; depth -= 3)
    for (int c = 0; c < 6; c++)
      for (int row = 0; row < 7; row++)
        for (int x = 0; x < 5; x++) {
          if (!(signal_letters[c][row] & (16 >> x))) continue;
          int left = 234 + c * 81 + x * 13 + 3 * (6 - row) - depth;
          int y = 151 + row * 13 + depth;
          rect(left, y, 14, 14, 0, depth == 6 ? 0x54309b : depth ? 0x221843 : ramp[row]);
          if (!depth) rect(left, y + 11, 14, 2, 0, 0x353663);
        }
  label(90, 302, "CGTerm Signal", 23, CODE, ACCENT, 450);
  char v[80];
  snprintf(v, sizeof v, "v%s   /   BSD 2-Clause", CGTERM_VERSION_LABEL);
  right(868, 302, v, 15, MONO, MINT);
  label(90, 341,
        T("02:13. The house is asleep. A line opens on your favorite board.",
          "02:13. Huset sover. En linje blir ledig på din favorit-BBS.",
          "02:13 Uhr. Das Haus schläft. Auf deiner Lieblingsbox wird eine Leitung frei."),
        16, UI, INK, 780);
  label(90, 369,
        T("You call for disk two. An hour later you're still chatting with the sysop.",
          "Du ringer för att hämta disk två. En timme senare chattar du än med sysopen.",
          "Du willst Diskette zwei. Eine Stunde später chattest du noch mit dem Sysop."),
        16, UI, INK, 780);
  rect(90, 399, 778, 1, 0, EDGE);
  label(90, 432, "2003", 17, CODE, PEACH, 68);
  label(161, 432, "Per Olofsson (MagerValp)", 17, BOLD, INK, 306);
  right(868, 432,
        T("Original C64 BBS terminal", "Ursprunglig BBS-terminal för C64",
          "Originales C64-Mailboxterminal"),
        15, MONO, DIM);
  label(90, 472, "2026", 17, CODE, VIOLET, 68);
  label(161, 472, "The Genesis Project", 17, BOLD, INK, 306);
  right(868, 472, "CGTerm 3.0   /   Scene Edition", 15, MONO, DIM);
}

static void modem_art(unsigned ticks) {
  label(93, 187, "ATDT 5550148", 22, CODE, MINT, 243);
  for (int i = 0; i < 8; i++)
    rect(94, 213 + i * 13, 260, 1, 0, 0x16243c);
  for (int i = 0; i < 130; i++) {
    double t = i * .10 + ticks * .002;
    int a = (int)(4 + 36 * fabs(sin(t * .59) * cos(t * .83)));
    rect(94 + i * 2, 260 - a, 1, 2 * a, 0, i % 5 ? MINT : INK);
  }
  label(93, 339, "CONNECT 14400", 19, CODE, ACCENT, 242);
  if (ticks % 1100 < 640) rect(253, 329, 10, 19, 0, ACCENT);
  modem_panel(79, 367, 1, 0, 1);
}

static void board_art(unsigned ticks) {
  /* CRT bezel, a 40-column board drawn with text and a blinking prompt. */
  rect(102, 184, 238, 200, 4, 0x937989);
  rect(98, 180, 238, 197, 4, 0xdbc2a6);
  rect(101, 179, 229, 4, 0, 0xffefcf);
  rect(109, 191, 216, 157, 4, 0x55435b);
  rect(114, 197, 206, 146, 3, 0x6f61bf);
  rect(123, 206, 188, 128, 0, 0x352a86);
  label(135, 226, "* NIGHT SHIFT *", 18, CODE, 0xbfb5ff, 173);
  label(136, 257, "[M] MESSAGES", 15, CODE, INK, 166);
  label(136, 279, "[F] FILES", 15, CODE, INK, 166);
  label(136, 310, "SYSOP CHAT?", 16, CODE, ACCENT, 166);
  if (ticks % 1100 < 640) rect(253, 302, 9, 16, 0, ACCENT);
  for (int i = 0; i < 7; i++)
    rect(116 + 6 * i, 355, 3, 12, 0, 0x897681);
  rect(299, 357, 12, 6, 0, 0xe14247);
  rect(141, 384, 157, 16, 0, 0x715b72);
  for (int i = 0; i < 6; i++)
    rect(104 - i * 5, 397 + i * 7, 229 + i * 10, 8, 0, i == 5 ? 0x857186 : 0xd9bfa3);
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 14; i++)
      rect(111 + i * 16 - j * 3, 400 + j * 9, 13, 7, 0, 0x4c3b53);
  rect(159, 427, 110, 5, 0, 0x413148);
}

static void warez_art(void) {
  rect(128, 194, 204, 217, 0, 0x562e66);
  rect(114, 181, 201, 218, 0, 0xd36591);
  rect(114, 193, 213, 206, 0, 0xd36591);
  rect(119, 185, 193, 3, 0, 0xffb0cd);
  rect(140, 181, 151, 82, 0, 0x783356);
  rect(150, 181, 134, 77, 0, 0xb1b5d4);
  rect(153, 183, 129, 4, 0, INK);
  rect(245, 193, 24, 54, 0, 0x34223e);
  rect(132, 279, 176, 120, 0, 0x412841);
  rect(136, 283, 168, 116, 0, 0xfce6cb);
  rect(136, 283, 168, 24, 0, 0x463d90);
  label(146, 295, "D I S K   2 / 2", 14, CODE, INK, 155);
  label(148, 334, "NIGHT SHIFT", 21, CODE, 0x2b274d, 154);
  rect(145, 351, 150, 2, 0, 0xd79789);
  label(148, 369, "03:47   /   PRG", 15, CODE, 0x544263, 155);
  rect(119, 377, 9, 11, 0, 0x2e1d36);
  rect(313, 377, 9, 11, 0, 0x2e1d36);
  label(130, 449, "FILE_ID.DIZ", 17, CODE, colors[WAREZ], 153);
}

/* Rotate a cube in 3D and project its twelve edges into a pixel grid. */
static void demo_art(unsigned ticks) {
  double t = ticks * .00085 + .44, u = t * .73;
  int x[8], y[8];
  for (int i = 0; i < 8; i++) {
    int a = i & 1 ? 1 : -1, b = i & 2 ? 1 : -1, c = i & 4 ? 1 : -1;
    double z = c * cos(t) - a * sin(t), depth = 5 + z * cos(u) + b * sin(u);
    x[i] = 221 + (int)(254 * (a * cos(t) + c * sin(t)) / depth);
    y[i] = 270 + (int)(254 * (b * cos(u) - z * sin(u)) / depth);
  }
  for (int i = 0; i < 8; i++)
    for (int j = 1; j <= 4; j *= 2) {
      if (i & j) continue;
      for (int k = 0; k <= 136; k++)
        rect(x[i] + (x[i + j] - x[i]) * k / 136, y[i] + (y[i + j] - y[i]) * k / 136, 3, 3, 0,
             j == 1   ? MINT
             : j == 2 ? VIOLET
                      : 0xff95bc);
    }
  for (int i = 0; i < 8; i++)
    rect(x[i] - 2, y[i] - 2, 7, 7, 0, INK);
  const char *notes[] = {"C-3 01 000   G-3 02 037", "--- 00 000   --- 00 000",
                         "G-2 03 000   C-4 02 047", "--- 00 000   --- 00 000"};
  rect(87, 402, 266, 25, 0, 0x362459);
  for (int i = 0; i < 3; i++)
    label(101, 388 + 26 * i, notes[(i + ticks / 210) % 4], 16, CODE, i == 1 ? INK : VIOLET, 247);
}

typedef struct {
  const char *title, *body, *ending;
} Story;
static Story story(enum ScenePage page) {
  switch (page) {
  case MODEMS:
    return (Story){
        T("One more redial", "Ett försök till", "Noch einmal wählen"),
        T("BUSY. Again. On a one-line BBS, the caller ahead of you had to hang up before you could get "
          "in. ATDT told the modem to dial the number using touch tones.",
          "BUSY. Igen. Hade BBS:en bara en linje fick du vänta tills den förra uppringaren lagt på. "
          "Med ATDT bad du modemet att slå numret med tonval.",
          "BUSY. Schon wieder. Hatte die Mailbox nur eine Leitung, musstest du warten, bis der andere "
          "Anrufer auflegte. ATDT wählte die Nummer per Tonwahl."),
        T("At last, a whistle and a burst of static. That handshake was the two modems testing the "
          "phone line and agreeing on a speed. Then silence. CONNECT. Now nobody pick up the kitchen "
          "phone.",
          "Äntligen ett tjut och ett brus. Under handskakningen testade modemen telefonlinjen och kom "
          "överens om hastigheten. Sedan tystnad. CONNECT. Hoppas ingen lyfter luren i köket.",
          "Endlich ein Pfeifen, dann Rauschen. Beim Handshake prüften beide Modems die Leitung und "
          "einigten sich auf ein Tempo. Stille. CONNECT. Jetzt bloß nicht in der Küche den Hörer "
          "abheben.")};
  case BOARDS_STORY:
    return (Story){
        T("Behind the handle", "Bakom aliaset", "Hinter dem Handle"),
        T("A bulletin board system might be a C64 and a pair of drives in somebody's bedroom. The "
          "sysop ran the board, set your daily time limit and might be sitting at the other end of the "
          "chat key.",
          "En BBS kunde vara en C64 med två diskettstationer i någons sovrum. Sysopen drev systemet, "
          "satte din dagliga tidsgräns och satt kanske vid tangentbordet när du bad om chatt.",
          "Eine Mailbox konnte ein C64 mit zwei Laufwerken im Kinderzimmer sein. Der Sysop betrieb die "
          "Box, legte dein tägliches Zeitlimit fest und saß mit etwas Glück selbst am Rechner."),
        T("You signed on with a handle. A PETSCII artist had built the welcome screen out of colored "
          "characters. Down in the message bases, someone had finally answered the question you left "
          "last night.",
          "Du loggade in med ditt alias. En PETSCII-grafiker hade byggt välkomstbilden av färgade "
          "tecken. I mötena hade någon äntligen svarat på frågan du skrev i går kväll.",
          "Du meldetest dich mit deinem Szenenamen an. Ein Grafiker hatte das Titelbild aus bunten "
          "PETSCII-Zeichen gebaut. Im Nachrichtenbrett stand endlich eine Antwort auf deine Frage von "
          "gestern.")};
  case WAREZ:
    return (Story){T("The race for disk two", "Jakten på disk två", "Das Rennen um Diskette zwei"),
                   T("On warez boards, groups competed to release unauthorized copies of games and "
                     "software first. Crackers removed copy protection. Modem traders, also called "
                     "couriers, raced to carry the release from board to board.",
                     "På warez-BBS:er tävlade grupper om att vara först med piratkopior av spel och "
                     "program. Crackers tog bort kopieringsskydden. Modemtraders, även kallade "
                     "kurirer, spred releasen från BBS till BBS.",
                     "Auf Warez-Boards wetteiferten Gruppen um die erste Raubkopie eines Spiels oder "
                     "Programms. Cracker entfernten den Kopierschutz. Modemtrader, auch Kuriere "
                     "genannt, brachten das Release von Box zu Box."),
                   T("Some sysops gave download credit for uploads. A duplicate earned nothing. Inside "
                     "a PC archive, FILE_ID.DIZ described the release. The .NFO carried the group's "
                     "ASCII logo, credits and a roll call of friends.",
                     "En del sysoper gav poäng för uppladdningar. En dublett gav inget. I ett PC-arkiv "
                     "beskrev FILE_ID.DIZ releasen. I .NFO-filen fanns gruppens ASCII-logga, namn på "
                     "dem som gjort jobbet och hälsningar till vänner.",
                     "Manche Sysops vergaben für Uploads Downloadpunkte. Für eine Dublette gab es "
                     "nichts. Im PC-Archiv beschrieb FILE_ID.DIZ das Release. In der .NFO standen das "
                     "ASCII-Logo, die Namen der Beteiligten und Grüße.")};
  default:
    return (Story){
        T("Nobody pressed Space", "Ingen tryckte på mellanslag", "Keiner drückte die Leertaste"),
        T("Before the game came the cracktro. A logo bounced over raster bars, a SID tune played and "
          "the scroller sent greetings to other crews. You waited for your group's name to come around "
          "again.",
          "Före spelet kom cracktrot. En logga studsade över rasterbalkar, en SID-låt spelade och "
          "scrolltexten skickade hälsningar till andra grupper. Du väntade på att se din grupps namn "
          "en gång till.",
          "Vor dem Spiel kam das Cracktro. Ein Logo hüpfte über Rasterbalken, ein SID-Stück lief und "
          "im Scrolltext zogen Grüße an andere Gruppen vorbei. Du wartetest auf den Namen deiner "
          "Crew."),
        T("Some crews dropped the game entirely. Coders, pixel artists and tracker musicians made "
          "standalone demos. At parties like Assembly in Finland, the compo meant seeing your code run "
          "in real time on the big screen.",
          "Vissa grupper skippade spelet helt. Kodare, grafiker och trackermusiker gjorde fristående "
          "demon. På partyn som Assembly i Finland fick du se din kod köras i realtid på storbild "
          "under tävlingen.",
          "Einige Crews ließen das Spiel ganz weg. Coder, Pixelkünstler und Trackermusiker machten "
          "eigene Demos. Auf Partys wie der Assembly in Finnland lief bei der Compo dein Code in "
          "Echtzeit auf der großen Leinwand.")};
  }
}

/* Wrap the editorial copy using the actual font strike at this zoom. */
static int paragraph(const char *text, int y, int size, int paint) {
  char line[128];
  while (*text) {
    size_t n = 0;
    while (text[n]) {
      size_t next = n + (n ? 1 : 0);
      next += strcspn(text + next, " ");
      if (next >= sizeof line) break;
      memcpy(line, text, next);
      line[next] = 0;
      if (measure(line, size, UI) > 478) break;
      n = next;
    }
    if (!n) return 1000;
    line[n] = 0;
    if (paint) label(397, y, line, size, UI, INK, 478);
    y += size + 7;
    text += n;
    if (*text) text++;
  }
  return y;
}

void scene_draw(enum ScenePage page, unsigned ticks) {
  if (page == COVER) {
    cover(ticks);
    return;
  }
  stars(61, 131, 318, 382, ticks);
  rect(378, 131, 1, 382, 0, EDGE);
  if (page == MODEMS) modem_art(ticks);
  if (page == BOARDS_STORY) board_art(ticks);
  if (page == WAREZ) warez_art();
  if (page == DEMOSCENE) demo_art(ticks);
  const char *tags[] = {"", "ATDT  /  CONNECT", "PETSCII  /  40 x 25", "COURIERS  /  .NFO",
                        "SID  /  MOD  /  COMPO"};
  label(397, 162, tags[page], 14, CODE, colors[page], 380);
  char number[16];
  snprintf(number, sizeof number, "0%d / 05", page + 1);
  right(875, 162, number, 14, MONO, SOFT);
  Story s = story(page);
  label(397, 203, s.title, 26, BOLD, INK, 478);
  int size = 17;
  while (size > 13) {
    int y = paragraph(s.body, 247, size, 0);
    if (paragraph(s.ending, y + 13, size, 0) <= 518) break;
    size--;
  }
  int y = paragraph(s.body, 247, size, 1);
  paragraph(s.ending, y + 13, size, 1);
}
