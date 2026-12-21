/* Loopback harness: scripted peer + virtual clock for xmodem.c / punter.c / xfer.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <sys/stat.h>
#include <unistd.h>
#include "diskimage.h"
#include "xfer.h"
#include "xmodem.h"
#include "punter.h"
#include "crc.h"
#include "keyboard.h"

/* ---- stubs for the UI / config / net / timer the transfer code touches ---- */
int cfg_debugmode = 0;
int cfg_transferlog = 0;
char cfg_connect_name[128] = "";
char *cfg_host = NULL;
void cfg_user_file(char *out, size_t sz, const char *name) { snprintf(out, sz, "/tmp/%s", name); }
FILE *cfg_private_append(const char *p) { (void)p; return NULL; }
char cfg_dldir[256] = "/tmp";
char cfg_xferdir[256] = "/tmp";
char *cfg_homedir = NULL;
Focus kbd_focus;
static char last_progress[80] = "";
void menu_update_xfer_progress(const char *m, int a, int b) { (void)a; (void)b; if (m && m[0]) snprintf(last_progress, sizeof last_progress, "%s", m); }
const char *menu_xfer_last_message(void) { return last_progress; }
void menu_update_xfer_block_progress(const char *m, const char *p, int a, int b) { (void)m; (void)p; (void)a; (void)b; }
void menu_xfer_feed_byte(unsigned char c) { (void)c; }
void menu_draw_message(const char *m) { printf("    [msg] %s\n", m); }
void menu_draw_message_timed(const char *m, int t) { (void)t; printf("    [msg] %s\n", m); }
void menu_draw_xfer_progress(const char *f, int d, int p) { (void)f; (void)d; (void)p; }
void menu_show(void) {}
void gfx_vbl(void) {}
void ui_inputcall(int w, char *t, char *x, void (*cb)(char *), Focus f) { (void)w; (void)t; (void)x; (void)cb; (void)f; }
void ui_inputcall_on_cancel(void (*cb)(void)) { (void)cb; }

static unsigned int vclock = 0;
unsigned int timer_get_ticks(void) { return vclock; }
void timer_delay(unsigned int ms) { vclock += ms; }

/* scripted peer */
static unsigned char inq[1 << 20]; static int inq_head = 0, inq_tail = 0;
static unsigned char outq[1 << 20]; static int outq_len = 0;
static int disconnected = 0;
static void feed(const unsigned char *p, int n) { memcpy(inq + inq_tail, p, n); inq_tail += n; }
static void feedb(int c) { unsigned char b = (unsigned char)c; feed(&b, 1); }
static void (*peer_on_byte)(unsigned char) = NULL;
signed int net_receive_raw(void) {
  if (disconnected) return -2;
  if (inq_head < inq_tail) return inq[inq_head++];
  return -1;
}
void net_send(unsigned char c) { outq[outq_len++] = c; if (peer_on_byte) peer_on_byte(c); }
int net_connected(void) { return !disconnected; }
static void peer_reset(void) { inq_head = inq_tail = 0; outq_len = 0; disconnected = 0; vclock = 0; peer_on_byte = NULL; }

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) printf("  ok   %s\n", msg); else { printf("  FAIL %s\n", msg); fails++; } } while (0)

/* ---------------- XMODEM scripted sender ---------------- */
static unsigned char xfile[4096]; static int xfile_len;
static int xs_block, xs_crc, xs_corrupt_block, xs_dup_block, xs_ignore_C, xs_eot_sent;
static void xs_send_block(int blk) {
  unsigned char b[135]; int i, off = (blk - 1) * 128; unsigned char ck = 0;
  if (off >= xfile_len) { feedb(0x04); xs_eot_sent = 1; return; }
  b[0] = 0x01; b[1] = blk & 0xff; b[2] = 0xff - (blk & 0xff);
  for (i = 0; i < 128; i++) b[3 + i] = off + i < xfile_len ? xfile[off + i] : 0x1a;
  if (xs_crc) { unsigned short c = crc16_calc(b + 3, 128); b[131] = c >> 8; b[132] = c & 0xff; }
  else { for (i = 0; i < 128; i++) ck += b[3 + i]; b[131] = ck; }
  if (xs_corrupt_block == blk) { b[10] ^= 0x55; xs_corrupt_block = 0; }   /* corrupt AFTER the check bytes */
  feed(b, xs_crc ? 133 : 132);
}
static int xs_stray_can;   /* one 0x18 right in front of the first block */
static int xc_count, xc_sent;   /* cancel peer: answer the first 'C' with xc_count CANs */
static void xc_peer(unsigned char c) {
  int i;
  if (c == 'C' && !xc_sent) { xc_sent = 1; for (i = 0; i < xc_count; i++) feedb(0x18); }
}
static void xs_peer(unsigned char c) {
  if (c == 'C' && xs_block == 0) { if (xs_ignore_C) { feedb('C'); return; } xs_crc = 1; xs_block = 1; if (xs_stray_can) feedb(0x18); xs_send_block(1); }
  else if (c == 0x15 && xs_block == 0) { xs_crc = 0; xs_block = 1; xs_send_block(1); }
  else if (c == 0x15 && xs_block > 0) { xs_send_block(xs_block); }
  else if (c == 0x06 && xs_block > 0 && !xs_eot_sent) {
    if (xs_dup_block == xs_block) { xs_dup_block = 0; xs_send_block(xs_block); return; }  /* lost ACK: resend */
    xs_block++; xs_send_block(xs_block);
  }
}
static int tempfile_matches(const unsigned char *data, int len) {
  extern FILE *xfer_recvfile; FILE *f = xfer_recvfile; unsigned char buf[8192]; int n;
  if (!f || fseek(f, 0, SEEK_SET)) return 0;
  n = (int)fread(buf, 1, sizeof buf, f);
  return n == len && memcmp(buf, data, len) == 0;
}
static void run_xmodem_recv(const char *label, int usecrc, int ignoreC, int corrupt, int dup, int lead_garbage) {
  int rc, i;
  peer_reset();
  xfile_len = 300; for (i = 0; i < xfile_len; i++) xfile[i] = (unsigned char)(i * 7 + 3);
  xfile[150] = 0x1a; xfile[299] = 0x1a;   /* real 0x1a bytes inside the data and at the end */
  xs_block = 0; xs_corrupt_block = corrupt; xs_dup_block = dup; xs_ignore_C = ignoreC; xs_eot_sent = 0; xs_crc = 0;
  if (lead_garbage == 1) feed((const unsigned char *)"\r\nStart your download now\r\n", 27);
  xs_stray_can = (lead_garbage == 2);   /* one stray CAN, then the real data */
  peer_on_byte = xs_peer;
  xfer_protocol = usecrc ? PROT_XMODEMCRC : PROT_XMODEM; xfer_direction = DIR_RECV;
  rc = xfer_recv();
  printf("  [%s] rc=%d saved=%d vclock=%us\n", label, rc, xfer_saved_bytes, vclock / 1000);
  /* XMODEM pads to 128: trailing 0x1a of the last block is trimmed, so a file
   * that genuinely ends in 0x1a loses it (inherent to the protocol). */
  CHECK(rc == 1 && xfer_saved_bytes == 299 && tempfile_matches(xfile, 299), label);
}

/* ---------------- Punter scripted sender (BBS side) ----------------
 * Response table driven by what punter_recv() sends:
 *   GOO -> ACK (always)      SYN -> S/B      BAD -> ACK (and resend)
 *   S/B #1 -> filetype block, #2 -> SYN, #3 -> 7-byte header, then data
 *   blocks in order; after the last data block S/B -> SYN. */
static unsigned char pfile[4096]; static int pfile_len;
static int ps_sb, ps_blk, ps_resend_once, ps_last_sent, ps_done;
static char ps_acc[4];
static int ps_noisy;   /* stray bytes before every 3-letter reply, like a real board's status output */
static void ps_word(const char *w) { if (ps_noisy) feed((const unsigned char *)"A.", 2); feed((const unsigned char *)w, 3); }
static void ps_build(unsigned char *buf, int datalen, int blknum, int nextsize) {
  unsigned short ck = 0, clc = 0; int i; int len = datalen + 7;
  buf[4] = (unsigned char)nextsize; buf[5] = blknum & 0xff; buf[6] = (blknum >> 8) & 0xff;
  for (i = 4; i < len; i++) { ck += buf[i]; clc ^= buf[i]; clc = (clc << 1) | (clc >> 15); }
  buf[0] = ck & 0xff; buf[1] = ck >> 8; buf[2] = clc & 0xff; buf[3] = clc >> 8;
}
static int ps_datalen(int blk) { int off = (blk - 1) * 247, left = pfile_len - off; return left > 247 ? 247 : (left > 0 ? left : 0); }
static void ps_send_data_block(int blk) {
  unsigned char buf[260]; int dl = ps_datalen(blk), ndl = ps_datalen(blk + 1);
  memcpy(buf + 7, pfile + (blk - 1) * 247, dl);
  if (ndl == 0) { ps_build(buf, dl, 0xffff, 0); ps_done = 1; } else ps_build(buf, dl, blk, ndl + 7);
  feed(buf, dl + 7);
  ps_last_sent = blk;
}
static void ps_peer(unsigned char c) {
  unsigned char buf[16];
  ps_acc[0] = ps_acc[1]; ps_acc[1] = ps_acc[2]; ps_acc[2] = (char)c; ps_acc[3] = 0;
  if (strcmp(ps_acc, "GOO") == 0 || strcmp(ps_acc, "BAD") == 0) { ps_word("ACK"); memset(ps_acc, 0, 4); return; }
  if (strcmp(ps_acc, "SYN") == 0) { ps_word("S/B"); memset(ps_acc, 0, 4); return; }
  if (strcmp(ps_acc, "S/B") != 0) return;
  memset(ps_acc, 0, 4);
  ps_sb++;
  if (ps_sb == 1) { memset(buf, 0, 8); buf[7] = 2; ps_build(buf, 1, 0xffff, 0); feed(buf, 8); return; }
  if (ps_sb == 2) { ps_word("SYN"); return; }
  if (ps_sb == 3) { memset(buf, 0, 7); ps_build(buf, 0, 0, ps_datalen(1) + 7); feed(buf, 7); ps_blk = 1; return; }
  if (ps_done) { ps_word("SYN"); return; }
  if (ps_resend_once && ps_last_sent == 1) { ps_resend_once = 0; ps_send_data_block(1); return; }  /* sender missed our GOO: same block again */
  ps_send_data_block(ps_blk++);
}
static void run_punter_recv(const char *label, int len, int resend) {
  int rc, i;
  peer_reset();
  pfile_len = len; for (i = 0; i < len; i++) pfile[i] = (unsigned char)(i * 13 + 1);
  ps_sb = 0; ps_blk = 0; ps_resend_once = resend; ps_last_sent = 0; ps_done = 0; memset(ps_acc, 0, 4);
  peer_on_byte = ps_peer;
  xfer_protocol = PROT_PUNTER; xfer_direction = DIR_RECV;
  rc = xfer_recv();
  printf("  [%s] rc=%d saved=%d vclock=%us sb=%d\n", label, rc, xfer_saved_bytes, vclock / 1000, ps_sb);
  CHECK(rc == 1 && xfer_saved_bytes == len && tempfile_matches(pfile, len), label);
}

/* ---------------- XMODEM send to a scripted receiver ---------------- */
static int xr_state, xr_expect, xr_got_eot; static unsigned char xr_data[8192]; static int xr_datalen;
static void xr_peer(unsigned char c) {
  static unsigned char blk[1030]; static int n = 0;
  if (xr_got_eot) return;
  if (n == 0 && c == 0x04) { xr_got_eot = 1; feedb(0x06); return; }
  blk[n++] = c;
  if (n == 133) { /* SOH blk ~blk 128 crc2 */
    unsigned short crc = crc16_calc(blk + 3, 128), rc = (blk[131] << 8) | blk[132];
    if (blk[0] == 1 && blk[1] == (xr_expect & 0xff) && crc == rc) { memcpy(xr_data + xr_datalen, blk + 3, 128); xr_datalen += 128; xr_expect++; feedb(0x06); }
    else if (blk[0] == 1 && blk[1] == ((xr_expect - 1) & 0xff) && crc == rc) feedb(0x06);   /* duplicate: ACK again, like a real receiver */
    else feedb(0x15);
    n = 0;
  }
}

/* ---------------- Multi Punter upload: scripted C*Base receiver ----------------
 * Mirrors bbs.bas: the board waits for 0x09 + name + CR (get#5 loop), then
 * runs initrecv2 (8-byte filetype block, $ffff -> SYN exchange) and
 * receive2 (7-byte header, data blocks, $ffff last block -> SYN exchange),
 * then returns to the get#5 loop. 0x09 0x04 ends the batch. */
#include "diskimage.h"
#include "dir.h"
#include "fileselector.h"
static unsigned char mp_rx[3][8192]; static int mp_rx_len[3]; static char mp_names[3][64]; static int mp_files;
static int mp_batch_end, mp_filetypes[3];
static int mp_state, mp_blklen, mp_blkpos, mp_nextsize, mp_badchecksum_once, mp_bad_done;
static unsigned char mp_blk[300];
static char mp_acc[4];
static int mp_namepos;
static int mp_checksum_ok(const unsigned char *b, int len) {
  unsigned short ck = 0, clc = 0; int i;
  for (i = 4; i < len; i++) { ck += b[i]; clc ^= b[i]; clc = (clc << 1) | (clc >> 15); }
  return ck == (b[0] | (b[1] << 8)) && clc == (b[2] | (b[3] << 8));
}
static int mp_noisy = 0;
static void mp_send(const char *s) {
  if (mp_noisy) {
    /* A real board prints status text to the user between protocol bytes. Inject
       a couple of stray bytes (count NOT a multiple of 3, so a rigid 3-byte read
       desyncs) before each 3-byte response, to mimic that. A correct scanner
       skips them; the old fixed-window reader fails the upload. */
    static const unsigned char noise[2] = { '.', ' ' };
    feed(noise, 2);
  }
  feed((const unsigned char *)s, 3);
}
/* states: 0 wait TAB, 1 reading name, 2 wait ACK(after GOO) phase1, 3 wait S/B? no: we send S/B and read 8 bytes (state 3 = reading block),
 * 4 wait ACK after GOO (block accepted), 5 wait SYN, 6 wait S/B (end of SYN exchange), 7 wait ACK (phase 2 GOO),
 * 8 reading header/data block, 9 wait ACK after GOO for data block, 10 wait SYN (final), 11 wait S/B (final) */
static int mp_phase;   /* 1 = filetype block, 2 = header, 3 = data */
static void mp_expect_block(int len) { mp_blklen = len; mp_blkpos = 0; mp_state = 8; mp_send("S/B"); }
static void mp_peer(unsigned char c) {
  if (mp_state == 0) {
    if (c == 0x09) { mp_state = 1; mp_namepos = 0; }
    return;
  }
  if (mp_state == 1) {
    if (c == 0x04 && mp_namepos == 0) { mp_batch_end = 1; mp_state = 0; return; }
    if (c == 0x09) return;
    if (c == '\r' || c == '\n') {
      mp_names[mp_files][mp_namepos] = 0;
      mp_rx_len[mp_files] = 0;
      mp_phase = 1;
      mp_state = 2;
      mp_send("GOO");          /* initrecv2 -> recvblk: GOO, wait ACK */
      return;
    }
    if (mp_namepos < 63) mp_names[mp_files][mp_namepos++] = (char)c;
    return;
  }
  if (mp_state == 8) {
    mp_blk[mp_blkpos++] = c;
    if (mp_blkpos < mp_blklen) return;
    /* whole block in */
    if (!mp_checksum_ok(mp_blk, mp_blklen) || (mp_badchecksum_once && !mp_bad_done && mp_phase == 3)) {
      mp_bad_done = 1;
      mp_state = 12;            /* BAD, wait ACK, then S/B again */
      mp_send("BAD");
      return;
    }
    if (mp_phase == 1) { mp_filetypes[mp_files] = mp_blk[7]; }
    if (mp_phase == 3 && mp_blklen > 7) {
      memcpy(mp_rx[mp_files] + mp_rx_len[mp_files], mp_blk + 7, mp_blklen - 7);
      mp_rx_len[mp_files] += mp_blklen - 7;
    }
    mp_nextsize = mp_blk[4];
    mp_state = 9;
    mp_send("GOO");
    return;
  }
  mp_acc[0] = mp_acc[1]; mp_acc[1] = mp_acc[2]; mp_acc[2] = (char)c; mp_acc[3] = 0;
  switch (mp_state) {
  case 2:  /* ACK to our GOO (phase 1 or 2 entry) */
    if (strcmp(mp_acc, "ACK") == 0) { memset(mp_acc, 0, 4); mp_expect_block(mp_phase == 1 ? 8 : 7); mp_phase = (mp_phase == 1) ? 1 : 2; }
    break;
  case 12: /* ACK to our BAD */
    if (strcmp(mp_acc, "ACK") == 0) { memset(mp_acc, 0, 4); mp_expect_block(mp_blklen); }
    break;
  case 9:  /* ACK to our GOO after a good block */
    if (strcmp(mp_acc, "ACK") != 0) break;
    memset(mp_acc, 0, 4);
    if (mp_phase == 1 || (mp_phase >= 2 && mp_blk[5] == 0xff && mp_blk[6] == 0xff)) {
      /* recvblk sets lastblkflag on ANY $ffff block, the 7-byte header included */
      /* lastblkflag: S/B, wait SYN, SYN, wait S/B */
      mp_state = 10; mp_send("S/B");
    } else if (mp_phase == 2) {
      mp_phase = 3; mp_expect_block(mp_nextsize);
    } else {
      mp_expect_block(mp_nextsize);
    }
    break;
  case 10:
    if (strcmp(mp_acc, "SYN") == 0) { memset(mp_acc, 0, 4); mp_state = 11; mp_send("SYN"); }
    break;
  case 11:
    if (strcmp(mp_acc, "S/B") == 0) {
      memset(mp_acc, 0, 4);
      if (mp_phase == 1) { mp_phase = 2; mp_state = 2; mp_send("GOO"); }   /* receive2 -> recvblk */
      else { mp_files++; mp_state = 0; }                                    /* back to get#5 */
    }
    break;
  default: break;
  }
}
static void run_multipunter_send(const char *label, int nfiles, const int *sizes, int badonce) {
  static DirEntry ents[3]; static Dir dir; static FileSelector fs;
  static unsigned char data[3][8192];
  char path[64]; int i, ok = 1;
  peer_reset();
  memset(&mp_rx_len, 0, sizeof(mp_rx_len)); mp_files = 0; mp_batch_end = 0; mp_state = 0; mp_bad_done = 0; mp_badchecksum_once = badonce;
  memset(mp_acc, 0, 4);
  snprintf(cfg_xferdir, 256, "/tmp/cgt-mp");
  mkdir("/tmp/cgt-mp", 0755);
  memset(&dir, 0, sizeof(dir)); memset(ents, 0, sizeof(ents)); memset(&fs, 0, sizeof(fs));
  for (i = 0; i < nfiles; i++) {
    int k; FILE *f;
    for (k = 0; k < sizes[i]; k++) data[i][k] = (unsigned char)(k * 31 + i * 7 + 1);
    snprintf(path, sizeof(path), "/tmp/cgt-mp/file%d.prg", i);
    f = fopen(path, "wb"); fwrite(data[i], 1, sizes[i], f); fclose(f);
    ents[i].name = malloc(32); snprintf(ents[i].name, 32, "file%d.prg", i);
    ents[i].type = T_PRG; ents[i].tagged = 1; ents[i].size = sizes[i];
    if (i) ents[i - 1].next = &ents[i];
  }
  dir.firstentry = &ents[0]; dir.numentries = nfiles; dir.blocksfree = -1;
  fs.dir = &dir; fs.numtagged = nfiles; fs.selectedfile = &ents[0];
  peer_on_byte = mp_peer;
  xfer_send_multipunter(&fs);
  printf("  [%s] files=%d batch_end=%d vclock=%us\n", label, mp_files, mp_batch_end, vclock / 1000);
  if (mp_files != nfiles || !mp_batch_end) ok = 0;
  for (i = 0; i < nfiles && ok; i++) {
    char want[64]; snprintf(want, sizeof(want), "FILE%d,P", i);
    if (mp_rx_len[i] != sizes[i] || memcmp(mp_rx[i], data[i], sizes[i]) != 0) { printf("    file %d: got %d bytes, want %d\n", i, mp_rx_len[i], sizes[i]); ok = 0; }
    if (strcmp(mp_names[i], want) != 0) { printf("    file %d: announced as '%s', want '%s'\n", i, mp_names[i], want); ok = 0; }
    if (mp_filetypes[i] != 1) { printf("    file %d: filetype %d, want 1 (PRG)\n", i, mp_filetypes[i]); ok = 0; }
  }
  CHECK(ok, label);
  for (i = 0; i < nfiles; i++) free(ents[i].name);
}

/* ---------------- Rainbow upload: scripted receiver ----------------
 * SOH -> ACK, then blk ~blk len ~len data EOD sum ~sum -> ACK / NAK.
 * rb_nak_block: reject that block once (forces one retry).
 * rb_noisy: print a stray status byte before every reply. */
static unsigned char rb_rx[8192]; static int rb_rx_len, rb_state, rb_pos, rb_expect, rb_eot;
static int rb_nak_block, rb_nak_done, rb_noisy, rb_blocks;
static unsigned char rb_blk[300];
static void rb_reply(int c) { if (rb_noisy) feedb('.'); feedb(c); }
static void rb_peer(unsigned char c) {
  if (rb_eot) return;
  if (rb_state == 0) {
    if (c == 0x89) { rb_reply(0x81); rb_state = 1; rb_pos = 0; }
    else if (c == 0xa1) { rb_reply(0x81); rb_eot = 1; }
    return;
  }
  rb_blk[rb_pos++] = c;
  if (rb_pos == 4 && ((rb_blk[0] ^ rb_blk[1]) != 0xff || (rb_blk[2] ^ rb_blk[3]) != 0xff)) { rb_state = 0; rb_reply(0x83); return; }
  if (rb_pos >= 4 && rb_pos == 4 + rb_blk[2] + 3) {
    int len = rb_blk[2], i; unsigned char sum = 0;
    for (i = 0; i < len; i++) sum += rb_blk[4 + i];
    rb_state = 0;
    if (rb_blk[4 + len] != 0x91 || rb_blk[5 + len] != sum || (rb_blk[5 + len] ^ rb_blk[6 + len]) != 0xff) { rb_reply(0x85); return; }
    if (rb_blk[0] == rb_nak_block && !rb_nak_done) { rb_nak_done = 1; rb_reply(0x85); return; }
    if (rb_blk[0] == (unsigned char)(rb_expect - 1)) { rb_reply(0x81); return; }   /* duplicate */
    if (rb_blk[0] != (unsigned char)rb_expect) { rb_reply(0x83); return; }
    if (rb_expect > 0) { memcpy(rb_rx + rb_rx_len, rb_blk + 4, len); rb_rx_len += len; }
    rb_expect++; rb_blocks++;
    rb_reply(0x81);
  }
}
static void run_rainbow_send(const char *label, int len, int nak_block, int noisy) {
  static unsigned char data[8192]; int rc, i; FILE *f;
  peer_reset();
  for (i = 0; i < len; i++) data[i] = (unsigned char)(i * 17 + 3);
  f = fopen("/tmp/cgt-rb.prg", "wb"); fwrite(data, 1, len, f); fclose(f);
  rb_rx_len = 0; rb_state = 0; rb_pos = 0; rb_expect = 0; rb_eot = 0; rb_blocks = 0;
  rb_nak_block = nak_block; rb_nak_done = (nak_block < 0); rb_noisy = noisy;
  snprintf(cfg_xferdir, 256, "/tmp");
  peer_on_byte = rb_peer;
  xfer_protocol = PROT_RAINBOW; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-rb.prg", NULL);
  printf("  [%s] rc=%d got=%d blocks=%d eot=%d vclock=%us\n", label, rc, rb_rx_len, rb_blocks, rb_eot, vclock / 1000);
  CHECK(rc == 1 && rb_eot && rb_rx_len == len && memcmp(rb_rx, data, len) == 0, label);
}

/* ---------------- Rainbow download: scripted sender ----------------
 * Waits for GOO, then SOH -> (ACK) -> block -> (ACK), EOT at the end.
 * rs_corrupt_block: send that block once with a bad header whose payload
 * contains protocol bytes (EOT, CAN, SOH) so a receiver that fails to drain
 * the rest of the block misreads them as control bytes. */
static unsigned char rs_file[4096]; static int rs_len, rs_blk, rs_state, rs_corrupt_block, rs_corrupt_done, rs_done;
static void rs_send_block(void) {
  unsigned char b[300]; int len, i, n = 0; unsigned char sum = 0; int bad = 0;
  if (rs_blk == 0) { b[4] = 1; b[5] = 2; b[6] = 0; b[7] = 'P'; b[8] = 0; len = 5; }
  else { int off = (rs_blk - 1) * 255; len = rs_len - off; if (len > 255) len = 255; memcpy(b + 4, rs_file + off, len); }
  b[0] = (unsigned char)rs_blk; b[1] = 0xff ^ b[0]; b[2] = (unsigned char)len; b[3] = 0xff ^ b[2];
  for (i = 0; i < len; i++) sum += b[4 + i];
  if (rs_blk == rs_corrupt_block && !rs_corrupt_done) { rs_corrupt_done = 1; bad = 1; }
  if (bad) b[3] ^= 0x40;   /* broken length complement: the whole payload is left in flight */
  n = 4 + len; b[n++] = 0x91; b[n++] = sum; b[n++] = 0xff ^ sum;
  feed(b, n);
}
static void rs_peer(unsigned char c) {
  if (rs_done) return;
  switch (rs_state) {
  case 0: if (c == 0x83) { feedb(0x89); rs_state = 1; } break;          /* GOO -> SOH */
  case 1: if (c == 0x81) { rs_send_block(); rs_state = 2; } break;      /* ACK -> block */
  case 2:                                                               /* block verdict */
    if (c == 0x81) { rs_blk++; }
    else if (c != 0x83 && c != 0x85) break;
    if ((rs_blk - 1) * 255 >= rs_len && rs_blk > 0) { feedb(0xa1); rs_done = 1; }
    else { feedb(0x89); rs_state = 1; }
    break;
  }
}
static void run_rainbow_recv(const char *label, int len, int corrupt_block) {
  int rc, i;
  peer_reset();
  rs_len = len; for (i = 0; i < len; i++) rs_file[i] = (unsigned char)((i % 3 == 0) ? 0xa1 : (i % 3 == 1) ? 0xc1 : 0x89);
  rs_blk = 0; rs_state = 0; rs_done = 0; rs_corrupt_block = corrupt_block; rs_corrupt_done = (corrupt_block < 0);
  peer_on_byte = rs_peer;
  xfer_protocol = PROT_RAINBOW; xfer_direction = DIR_RECV;
  rc = xfer_recv();
  printf("  [%s] rc=%d saved=%d vclock=%us\n", label, rc, xfer_saved_bytes, vclock / 1000);
  CHECK(rc == 1 && xfer_saved_bytes == len && tempfile_matches(rs_file, len), label);
}

int main(int argc, char **argv) { (void)argc; (void)argv;
  int rc, i;
  crc_init();
  puts("[XMODEM receive]");
  run_xmodem_recv("CRC, clean", 1, 0, 0, 0, 0);
  run_xmodem_recv("CRC, leading prompt text + echoed C", 1, 0, 0, 0, 1);
  run_xmodem_recv("CRC, corrupted block 2 then resend", 1, 0, 2, 0, 0);
  run_xmodem_recv("CRC, duplicate block 2 (lost ACK)", 1, 0, 0, 2, 0);
  run_xmodem_recv("checksum-only sender: falls back from C to NAK", 1, 1, 0, 0, 0);
  run_xmodem_recv("checksum mode", 0, 0, 0, 0, 0);
  run_xmodem_recv("a single stray CAN before the data is ignored", 1, 0, 0, 0, 2);
  peer_reset(); xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_RECV;
  xc_count = 5; xc_sent = 0; peer_on_byte = xc_peer;
  rc = xfer_recv(); CHECK(rc == 0 && vclock < 5000, "a run of CANs (C*Base sends five) cancels at once");
  peer_reset(); xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_RECV;
  xc_count = 1; xc_sent = 0; peer_on_byte = xc_peer;
  rc = xfer_recv(); CHECK(rc == 0 && vclock < 5000, "one CAN followed by silence cancels");

  puts("[XMODEM receive: disconnect / junk]");
  peer_reset(); xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_RECV; disconnected = 1;
  rc = xfer_recv(); CHECK(rc == 0 && vclock < 20000, "disconnected peer fails fast");
  peer_reset(); xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_RECV;
  for (i = 0; i < 5000; i++) feedb('x');
  rc = xfer_recv(); CHECK(rc == 0 && vclock < 200000, "endless junk stream aborts (no infinite loop)");

  puts("[XMODEM send]");
  peer_reset(); xfile_len = 300; for (i = 0; i < 300; i++) xfile[i] = (unsigned char)(i * 3 + 1);
  { FILE *f = fopen("/tmp/cgt-up.bin", "wb"); fwrite(xfile, 1, 300, f); fclose(f); }
  xr_state = 0; xr_expect = 1; xr_got_eot = 0; xr_datalen = 0; peer_on_byte = xr_peer; feedb('C');
  xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-up.bin", NULL);
  CHECK(rc == 1 && xr_got_eot && xr_datalen == 384 && memcmp(xr_data, xfile, 300) == 0, "CRC send delivers the file and EOT");
  /* The receiver repeated 'C' while the user picked a file. The queued
     copies used to be read as NAKs, and the duplicate ACKs then made the
     sender skip blocks the receiver never got. */
  peer_reset(); xr_state = 0; xr_expect = 1; xr_got_eot = 0; xr_datalen = 0; peer_on_byte = xr_peer;
  feedb('C'); feedb('C'); feedb('C'); feedb('C');
  xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-up.bin", NULL);
  CHECK(rc == 1 && xr_got_eot && xr_datalen == 384 && memcmp(xr_data, xfile, 300) == 0, "queued start bytes do not desync the send");
  /* A file that ends in 0x1A is padded with 0x00, so a receiver that
     strips the trailing pad run (C*Base does) keeps the real 0x1A. */
  peer_reset(); xfile[299] = 0x1a;
  { FILE *f = fopen("/tmp/cgt-up.bin", "wb"); fwrite(xfile, 1, 300, f); fclose(f); }
  xr_state = 0; xr_expect = 1; xr_got_eot = 0; xr_datalen = 0; peer_on_byte = xr_peer; feedb('C');
  xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-up.bin", NULL);
  CHECK(rc == 1 && xr_datalen == 384 && xr_data[299] == 0x1a && xr_data[300] == 0x00 && xr_data[383] == 0x00,
        "file ending in 0x1A is padded with 0x00");
  peer_reset(); disconnected = 1; xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-up.bin", NULL); CHECK(rc == 0 && vclock < 20000, "send to a dead socket fails fast");
  peer_reset(); xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
  rc = xfer_send("cgt-up.bin", NULL); CHECK(rc == 0 && vclock >= 60000 && vclock < 120000, "silent receiver times out after ~60 s");

  puts("[Punter receive]");
  run_punter_recv("247*2 bytes", 494, 0);
  run_punter_recv("248 bytes: last block carries 1 data byte", 248, 0);
  run_punter_recv("1 byte file", 1, 0);
  run_punter_recv("block 1 retransmitted (lost GOO)", 500, 1);
  /* Fails on the old rigid 3-byte punter_handshake: one stray byte before
     SYN or S/B misaligned every following group. */
  ps_noisy = 1;
  run_punter_recv("stray status bytes before every handshake word", 600, 0);
  ps_noisy = 0;

  puts("[Multi Punter upload to a C*Base-style receiver]");
  { int sz[3] = {494, 248, 1}; run_multipunter_send("3 files (494, 248, 1 bytes)", 3, sz, 0); }
  { int sz[1] = {3000}; run_multipunter_send("1 file, one block rejected with BAD then resent", 1, sz, 1); }
  { int sz[2] = {0, 100}; run_multipunter_send("empty file followed by a normal one", 2, sz, 0); }
  /* Real boards emit status bytes around the handshake. This fails on the old
     rigid 3-byte read (the Punter/Multi Punter upload bug) and passes once
     punter_wait_handshake scans for its string. */
  mp_noisy = 1;
  { int sz[2] = {494, 200}; run_multipunter_send("stray status bytes around every handshake (real board)", 2, sz, 0); }
  mp_noisy = 0;

  puts("[Rainbow upload]");
  run_rainbow_send("clean, 600 bytes", 600, -1, 0);
  run_rainbow_send("block 2 rejected once with NAK, then resent", 600, 2, 0);
  run_rainbow_send("header block rejected once", 300, 0, 0);
  run_rainbow_send("stray status byte before every reply", 600, -1, 1);
  run_rainbow_send("empty file", 0, -1, 0);

  puts("[Rainbow download]");
  run_rainbow_recv("clean, 600 bytes of protocol-looking payload", 600, -1);
  run_rainbow_recv("block 1 corrupted once: rest of block must be drained", 600, 1);

  puts("[Saving a finished download]");
  {
    char base[64], home[96], img[128], path[256], name[64];
    static unsigned char big[254 * 700];
    struct stat st;
    DiskImage *di; ImageFile *f;
    unsigned char raw[16];

    snprintf(base, sizeof base, "/tmp/cgt-save-XXXXXX");
    if (!mkdtemp(base)) { perror("mkdtemp"); return 2; }
    snprintf(home, sizeof home, "%s/home", base); mkdir(home, 0700);
    cfg_homedir = home;

    snprintf(cfg_dldir, 256, "%s", base);
    strcpy(cfg_connect_name, "First BBS");
    run_xmodem_recv("receive for a plain save", 1, 0, 0, 0, 0);
    snprintf(name, sizeof name, "GAME.PRG");
    rc = xfer_save_file(name);
    snprintf(path, sizeof path, "%s/GAME.PRG", base);
    CHECK(rc == 1 && stat(path, &st) == 0 && st.st_size == 299 && !(st.st_mode & 077), "saved privately under its name");
    strcpy(cfg_connect_name, "Second BBS");
    run_xmodem_recv("receive the same name again", 1, 0, 0, 0, 0);
    snprintf(name, sizeof name, "GAME.PRG");
    rc = xfer_save_file(name);
    snprintf(path, sizeof path, "%s/GAME.1.PRG", base);
    CHECK(rc == 1 && stat(path, &st) == 0 && st.st_size == 299, "a second GAME.PRG becomes GAME.1.PRG, extension kept");

    CHECK(xfer_origin(base, "GAME.PRG") && !strcmp(xfer_origin(base, "GAME.PRG"), "First BBS"),
          "scene library keeps the first file source");
    CHECK(xfer_origin(base, "GAME.1.PRG") && !strcmp(xfer_origin(base, "GAME.1.PRG"), "Second BBS"),
          "scene library maps the renamed duplicate to its board");
    CHECK(!xfer_origin(home, "GAME.PRG"), "unrelated folder has no board attribution");
    cfg_connect_name[0] = 0;
    /* download folder that cannot exist: a path below a regular file */
    snprintf(cfg_dldir, 256, "%s/GAME.PRG/sub", base);
    run_xmodem_recv("receive with the download folder gone", 1, 0, 0, 0, 0);
    snprintf(name, sizeof name, "LOST.PRG");
    rc = xfer_save_file(name);
    snprintf(path, sizeof path, "%s/LOST.PRG", home);
    CHECK(rc == 1 && stat(path, &st) == 0 && st.st_size == 299, "download folder missing: the file goes to the home folder, not lost");
    CHECK(strstr(cfg_dldir, "/GAME.PRG/sub") != NULL, "and the configured path is left alone");

    /* a full disk image */
    snprintf(img, sizeof img, "%s/full.d64", base);
    di = di_create_image(img, 174848);
    memset(raw, 0xa0, 16); memcpy(raw, "FULL", 4);
    if (di) { di_format(di, raw, (const unsigned char *)"01"); }
    memset(raw, 0xa0, 16); memcpy(raw, "FILLER", 6);
    f = di ? di_open(di, raw, T_PRG, "wb") : NULL;
    if (f) { memset(big, 0x55, sizeof big); di_write(f, big, 254 * 663); di_close(f); }
    CHECK(di != NULL && f != NULL && di->blocksfree == 1 && di_free_image(di) == 0, "test image with one block free");
    snprintf(cfg_dldir, 256, "%s", img);
    run_xmodem_recv("receive into a full image", 1, 0, 0, 0, 0);
    snprintf(name, sizeof name, "TWOBLOCKS");
    rc = xfer_save_file(name);
    snprintf(path, sizeof path, "%s/TWOBLOCKS", base);
    CHECK(rc == 1 && stat(path, &st) == 0 && st.st_size == 299, "image full: the file is saved beside the image");
    di = di_load_image(img);
    CHECK(di != NULL && di->blocksfree == 1, "and the image is unchanged");
    if (di) di_free_image(di);

    /* a name that is already in the image */
    snprintf(img, sizeof img, "%s/roomy.d64", base);
    di = di_create_image(img, 174848);
    memset(raw, 0xa0, 16); memcpy(raw, "ROOMY", 5);
    if (di) { di_format(di, raw, (const unsigned char *)"02"); }
    memset(raw, 0xa0, 16); memcpy(raw, "FILLER", 6);
    f = di ? di_open(di, raw, T_PRG, "wb") : NULL;
    if (f) { di_write(f, big, 300); di_close(f); }
    if (di) di_free_image(di);
    snprintf(cfg_dldir, 256, "%s", img);
    snprintf(cfg_xferdir, 256, "%s", img);
    peer_reset(); xr_state = 0; xr_expect = 1; xr_got_eot = 0; xr_datalen = 0;
    peer_on_byte = xr_peer; feedb('C');
    xfer_protocol = PROT_XMODEMCRC; xfer_direction = DIR_SEND;
    rc = xfer_send("FILLER", raw);
    CHECK(rc == 1 && xr_got_eot && xr_datalen == 384 && memcmp(xr_data, big, 300) == 0,
          "private stream sends the selected D64 entry");
    snprintf(cfg_xferdir, 256, "/tmp");
    run_xmodem_recv("receive a name the image already has", 1, 0, 0, 0, 0);
    snprintf(name, sizeof name, "FILLER");
    rc = xfer_save_file(name);
    CHECK(rc == -1 && tempfile_matches(xfile, 299), "name exists in image: asks for another name, download kept");
    xfer_discard_download();

    snprintf(path, sizeof path, "rm -rf '%s'", base);
    if (strncmp(base, "/tmp/cgt-save-", 14) == 0 && system(path) != 0) { /* leave it */ }
    snprintf(cfg_dldir, 256, "/tmp");
  }

  printf("\n%s (%d failures)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
  return fails != 0;
}
