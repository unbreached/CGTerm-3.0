/* Config file parser (config.c): a bad file must never stop CGTerm from
 * starting, and what the program saves it must be able to read back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "config.h"

/* ---- what config.c needs from the rest of the program ---- */
void gfx_setfont(int f) { (void)f; }

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) printf("  ok   %s\n", msg); else { printf("  FAIL %s\n", msg); fails++; } } while (0)

static char dir[64], cfgpath[512];

static void write_cfg(const char *text) {
  FILE *f = fopen(cfgpath, "w");
  if (!f) { perror(cfgpath); exit(2); }
  fputs(text, f);
  fclose(f);
}
static int has_bookmark(const char *host, int port) {
  int i;
  for (i = 0; i < cfg_numbookmarks; i++)
    if (cfg_bookmark_host[i] && strcmp(cfg_bookmark_host[i], host) == 0 && cfg_bookmark_port[i] == port) return 1;
  return 0;
}

/* Empty the bookmark list the way a fresh start would find it (the program
 * itself only ever loads it once, so config.c has no call for this). */
static void clear_bookmarks(void) {
  int i;
  for (i = 0; i < cfg_numbookmarks; i++) {
    free(cfg_bookmark_host[i]); cfg_bookmark_host[i] = NULL;
    free(cfg_bookmark_alias[i]); cfg_bookmark_alias[i] = NULL;
  }
  cfg_numbookmarks = 0;
}

int main(void) {
  char longline[2100];
  char text[4096];
  struct stat st;
  FILE *f;
  int rc, i;

  strcpy(dir, "/tmp/cgt-config-test-XXXXXX");
  if (!mkdtemp(dir)) return 2;
  setenv("HOME", dir, 1);
  snprintf(cfgpath, sizeof cfgpath, "%s/.cgtermrc", dir);
  cfg_init("cgterm");

  memset(longline, 'x', sizeof(longline)-1); longline[sizeof(longline)-1]=0;
  strcpy(text, "/original");
  CHECK(!cfg_change_dir(text,longline) && !strcmp(text,"/original"), "long paths never partially change the transfer destination");
  puts("[bad lines are skipped, not fatal]");
  memset(longline, 'x', sizeof longline - 1); longline[sizeof longline - 1] = 0;
  snprintf(text, sizeof text,
           "zoom = 3\n"
           "nosuchkey = 1\n"
           "macro1 = %s\n"                 /* far too long */
           "zoom = 99\n"                   /* out of range: keeps 3 */
           "port = 70000\n"
           "columns = 123\n"
           "this line has no equals sign\n"
           "reconnect = 0\n"
           "localecho = maybe\n"
           "receivedelay = 5\n", longline);
  write_cfg(text);
  cfg_warnings = 0; cfg_warning[0] = 0;
  rc = cfg_readconfig(cfgpath);
  CHECK(rc == 0, "a file full of mistakes still loads");
  CHECK(cfg_zoom == 3, "a valid setting before the mistakes is applied, and a bad value does not replace it");
  CHECK(cfg_columns == 40, "an invalid column count keeps the old value");
  CHECK(cfg_port >= 1 && cfg_port <= 65535, "an invalid port keeps a valid one");
  CHECK(cfg_reconnect == 0, "reconnect = 0 is accepted");
  CHECK(cfg_recvdelay == 5, "settings after the mistakes are still read");
  CHECK(cfg_warnings >= 4 && cfg_warning[0] != 0, "the problems are counted and the first is kept for the screen");

  memset(longline, 'x', 350); longline[350]=0;
  snprintf(text, sizeof(text), "host = %s\n", longline);
  write_cfg(text);
  cfg_readconfig(cfgpath);
  CHECK(!cfg_host, "an overlong host setting is never dialed as a prefix");

  puts("[what CGTerm saves, it reads back]");
  write_cfg("zoom = 2\n");
  CHECK(cfg_save_setting("macro3", "hello world") != 0, "a macro is saved");
  memset(longline, 'm', 250); longline[250] = 0;
  CHECK(cfg_save_setting("macro4", longline) != 0, "a 250-character macro is saved");
  cfg_warnings = 0;
  rc = cfg_readconfig(cfgpath);
  CHECK(rc == 0 && cfg_warnings == 0, "and the file loads again without a warning");
  CHECK(strcmp(cfg_macros[3], "hello world") == 0, "macro text survives, spaces included");
  CHECK(strlen(cfg_macros[4]) == 250, "the long macro survives in full");
  CHECK(cfg_save_setting("zoom", "4") != 0, "an existing key is replaced, not duplicated");
  f = fopen(cfgpath, "r"); i = 0;
  while (f && fgets(text, sizeof text, f)) if (strncmp(text, "zoom", 4) == 0) i++;
  if (f) fclose(f);
  CHECK(i == 1, "one zoom line in the file");

  puts("[bookmarks]");
  write_cfg("bookmark = My Board, bbs.example.org, 6400\n"
            "bookmark = Default, tls://default.test\n"
            "bookmark = Secure, tls://secure.test, 992, ansi\n"
            "bookmark = under_score.example.org, 23\n"
            "bookmark = V6, 2001:db8::1, 6400\n"
            "bookmark = Bad, host with spaces, 23\n"
            "bookmark = bad;host, 23\n");
  clear_bookmarks();
  cfg_warnings = 0;
  rc = cfg_readconfig(cfgpath);
  CHECK(rc == 0, "bookmark file loads");
  CHECK(has_bookmark("bbs.example.org", 6400), "alias, host, port");
  CHECK(has_bookmark("tls://default.test", 992), "omitted bookmark port defaults to 992 for TLS");
  CHECK(has_bookmark("tls://secure.test", 992), "TLS scheme and port survive bookmark parsing");
  CHECK(has_bookmark("under_score.example.org", 23), "underscore in a host name is kept");
  CHECK(has_bookmark("2001:db8::1", 6400), "IPv6 address is kept");
  CHECK(!has_bookmark("host with spaces", 23) && !has_bookmark("bad;host", 23), "malformed hosts are not loaded");
  for (i = 0; i < 60; i++) {
    snprintf(text, sizeof text, "bookmark = b%d.example.org, %d\n", i, 1000 + i);
    f = fopen(cfgpath, i ? "a" : "w"); fputs(text, f); fclose(f);
  }
  clear_bookmarks();
  rc = cfg_readconfig(cfgpath);
  CHECK(rc == 0 && cfg_numbookmarks == 40, "more bookmarks than the list holds: the first 40 load");

  clear_bookmarks();
  write_cfg("bookmark = Bad, host with spaces, 23\nbookmark = bad;host, 23\n"
            "bookmark = Bad, valid.board, 23x\nbookmark = host, 9999999999999\n");
  cfg_readconfig(cfgpath);
  CHECK(cfg_numbookmarks == 0, "malformed fields do not silently become shorter dial targets");
  CHECK(!cfg_parse_port("6400oops") && !cfg_parse_port("4294967319") &&
        cfg_parse_port("65535") == 65535, "port validation precedes narrowing");

  puts("[files whose last line has no newline]");
  write_cfg("columns = 40");                       /* as Notepad and TextEdit leave it */
  CHECK(cfg_save_setting("zoom", "3") != 0, "a setting is added");
  f = fopen(cfgpath, "r"); i = 0; text[0] = 0;
  while (f && fgets(text, sizeof text, f)) { if (strcmp(text, "columns = 40\n") == 0) i |= 1; if (strcmp(text, "zoom = 3\n") == 0) i |= 2; }
  if (f) fclose(f);
  CHECK(i == 3, "on its own line, not glued to the last one");
  {
    char bmpath[512];
    cfg_resolve_bookmarkfile(bmpath, sizeof bmpath);
    f = fopen(bmpath, "w");
    if (f) { fputs("bookmark = One, one.example.org, 23", f); fclose(f); }
    clear_bookmarks();
    cfg_append_bookmark("Two", "two.example.org", 6400, 0);
    cfg_readconfig(bmpath);
    remove(bmpath);
  }
  CHECK(has_bookmark("one.example.org", 23) && has_bookmark("two.example.org", 6400), "an added bookmark does not swallow the one before it");
  chmod(cfgpath, 0600);
  cfg_save_setting("zoom", "2");
  CHECK(stat(cfgpath, &st) == 0 && (st.st_mode & 0777) == 0600, "a config the user made private stays private when rewritten");

  puts("[private files]");
  extern int mock_vault_fail, mock_vault_count;
  char recovered[LOGIN_SIZE];
  cfg_set_bookmark_note("bbs.example.org", 6400, "login=w:pass;s:secret;cr");
  cfg_user_file(text, sizeof text, "cgterm-notes");
  CHECK(cfg_load_login("bbs.example.org", 6400, recovered) && strstr(recovered, "s:secret") != NULL, "login script is stored and found again");
  CHECK(stat(text, &st) == 0 && (st.st_mode & 077) == 0, "the notes file is readable by the owner only");
  /* strip the final newline, then save a note for another board */
  if (stat(text, &st) == 0 && st.st_size > 0 && truncate(text, st.st_size - 1) == 0) {
    cfg_set_bookmark_note("other.example.org", 23, "hello");
    CHECK(cfg_load_login("bbs.example.org", 6400, recovered) && strcmp(recovered, "w:pass;s:secret;cr") == 0, "a login script is not glued to the next board's section");
  }
  CHECK(cfg_set_bookmark_note("bbs.example.org", 6400, "ordinary note") &&
        cfg_load_login("bbs.example.org", 6400, recovered), "editing notes preserves the login");
  mock_vault_fail = 1;
  CHECK(!cfg_store_login("bbs.example.org", 6400, "s:new") &&
        !cfg_forget_login("bbs.example.org", 6400), "locked vault refuses replacement and deletion");
  mock_vault_fail = 2;
  CHECK(!cfg_store_login("bbs.example.org", 6400, "s:new") && mock_vault_count == 1,
        "failure to verify a new script rolls it back");
  mock_vault_fail = 0;
  CHECK(cfg_load_login("bbs.example.org", 6400, recovered) && !strcmp(recovered, "w:pass;s:secret;cr"),
        "original script survives both failures");
  f = fopen(text, "a");
  if (!f) return 2;
  fputs("[one.example.org:23]\n public\n login=s:legacy;cr\n", f);
  fclose(f);
  mock_vault_fail = 1;
  CHECK(!cfg_migrate_logins() && cfg_login_state("one.example.org",23) == LOGIN_LEGACY &&
        !cfg_load_login("one.example.org",23,recovered) && !recovered[0] &&
        !strcmp(cfg_get_bookmark_note("one.example.org",23), "public"),
        "blocked migration leaves legacy script hidden and disabled");
  mock_vault_fail = 0;
  CHECK(cfg_migrate_logins() && cfg_load_login("one.example.org",23,recovered) &&
        !strcmp(recovered,"s:legacy;cr") && mock_vault_count == 2, "verified legacy migration");
  f = fopen(text, "r");
  if (!f) return 2;
  longline[fread(longline, 1, sizeof longline - 1, f)] = 0;
  fclose(f);
  char *ref = strstr(longline, "login-ref=");
  CHECK(ref && strstr(longline,"ordinary note") && !strstr(longline,"secret") &&
        !strstr(longline,"legacy") && !strstr(longline,"s:new"), "no scripts in the saved notes file");
  if (!ref) return 2;
  f = fopen(text, "a");
  if (!f) return 2;
  fprintf(f,"[tls://bbs.example.org:6400]\n %.42s\n",ref);
  fclose(f);
  CHECK(!cfg_load_login("tls://bbs.example.org",6400,recovered), "reference is bound to the exact endpoint");
  CHECK(cfg_store_login("bbs.example.org",6400,"s:other") && mock_vault_count == 2 &&
        cfg_forget_login("bbs.example.org",6400) && mock_vault_count == 1 &&
        !strcmp(cfg_get_bookmark_note("bbs.example.org",6400),"ordinary note") &&
        !cfg_load_login("bbs.example.org",6400,recovered), "replace and forget clean up vault and preserve notes");
  f = fopen(text, "a");
  if (!f) return 2;
  fputs("[removed.example.org:23]\n login:s:disabled;cr\n", f);
  fclose(f);
  CHECK(cfg_migrate_logins() && cfg_login_state("removed.example.org",23) == LOGIN_HELD &&
        !cfg_load_login("removed.example.org",23,recovered) &&
        !cfg_migrate_login("removed.example.org",23), "orphan login is protected and held");
  CHECK(addhost(cfg_numbookmarks, "Restored", "removed.example.org", 23), "re-add old bookmark");
  cfg_numbookmarks++;
  CHECK(cfg_migrate_logins() && !cfg_load_login("removed.example.org",23,recovered) &&
        cfg_migrate_login("removed.example.org",23) && cfg_load_login("removed.example.org",23,recovered) &&
        !strcmp(recovered,"s:disabled;cr") && cfg_forget_login("removed.example.org",23),
        "re-adding alone cannot reactivate a held login");
  cfg_log_connection("bbs.example.org", 6400);
  {
    CfgHistoryEntry h[4];
    int n = cfg_read_history(h, 4);
    CHECK(n == 1 && strcmp(h[0].host, "bbs.example.org") == 0 && h[0].port == 6400, "connection history round trip");
  }

  {
    CfgHistoryEntry h[4];
    cfg_user_file(text, sizeof text, "cgterm-history");
    f = fopen(text, "a");
    if (f) {
      fputs("2026-01-02 03:04:05  test:23bad\n2026-01-02 03:04:06  valid.board:65536\n", f);
      fclose(f);
    }
    CHECK(cfg_read_history(h, 4) == 1, "invalid redial addresses are skipped");
    snprintf(text, sizeof text, "%s/.cgterm-notes.tmp", dir);
    f = fopen(text, "w");
    if (f) { fputs("reserved", f); fclose(f); }
    CHECK(cfg_set_bookmark_note("third.example.org", 23, "ok") && stat(text, &st) == 0 &&
          st.st_size == 8, "temporary notes never overwrite another writer's file");
    snprintf(text, sizeof text, "%s/link", dir);
    CHECK(symlink(cfgpath, text) == 0 && !cfg_private_append(text), "private log refuses a symbolic link");
  }
  clear_bookmarks();
  cfg_migrate_bookmarks(NULL);  /* discard parser state from the malformed file tests */
  write_cfg("bookmark = Keep, keep.example.org, 23, ansi\n");
  cfg_readconfig(cfgpath);
  strcpy(cfg_bookmarkfile, "~/missing/subdir/bookmarks");
  CHECK(cfg_migrate_bookmarks(cfgpath) == 0, "a failed append does not count as migrated");
  cfg_readconfig(cfgpath);
  CHECK(cfg_find_bookmark("keep.example.org", 23) == 0, "failed migration preserves source bookmark");
  strcpy(cfg_bookmarkfile, "~/.cgterm-bookmarks");
  CHECK(cfg_migrate_bookmarks(cfgpath)==1, "migration can retry when the destination becomes available");
  cfg_load_bookmarks();
  CHECK(cfg_numbookmarks==1 && cfg_bookmark_termmode[0]==1, "retry preserves one ANSI bookmark");
  clear_bookmarks();
  puts("[Signal reads the complete classic configuration]");
  cfg_signal_profile = 1;
  CHECK(!cfg_init("cgterm-signal"), "separate profile opens");
  cfg_user_file(cfgpath, sizeof cfgpath, "cgtermrc");
  CHECK(cfg_mono_ui, "Signal starts with a terminal typeface");
  write_cfg("titlefont = inter\n");
  CHECK(!cfg_readconfig(cfgpath) && !cfg_mono_ui, "preserve an explicit Inter preference");
  write_cfg("host = test.invalid\nport = 6500\nreconnect = 15\n"
            "keyboard = /tmp/test.kbd\ncharset = german\ncase = upper\n"
            "logfile = /tmp/test.log\nxferdir = /upload\ndldir = /download\n"
            "seqdir = /seq\nscreendir = /shots\nlocalecho = yes\ndebug = yes\n"
            "senddelay = 13\nreceivedelay = 23\nfullscreen = yes\nsmoothscale = yes\n"
            "zoom = 2\nsplash = yes\nsound = no\nmusicvolume = 37\nmodem = yes\n"
            "splashfont = 4\nmenufont = 5\ntitlefont = mono\ncolumns = 80\ntermmode = petscii\n"
            "statusline = no\nautozmodem = no\ntransferlog = no\nlastprotocol = 2\n"
            "lastdirection = 1\nbookmarkfile = /tmp/test-bookmarks\n"
            "bookmark = Local, test.invalid, 6500, ansi\nlanguage = sv\n");
  cfg_warnings = 0;
  CHECK(!cfg_readconfig(cfgpath) && !cfg_warnings, "all classic keys and language accepted");
  CHECK(cfg_host && !strcmp(cfg_host, "test.invalid") && cfg_port == 6500 && cfg_reconnect == 15 &&
        cfg_senddelay == 13 && cfg_recvdelay == 23 && cfg_localecho && cfg_debugmode, "dial and timing");
  CHECK(!strcmp(cfg_keyboard, "/tmp/test.kbd") && cfg_charset == 2 && !cfg_case && cfg_language == 1,
        "layout, character set, case and desktop language are independent");
  CHECK(!strcmp(cfg_xferdir, "/upload") && !strcmp(cfg_dldir, "/download") &&
        !strcmp(cfg_seqdir, "/seq") && !strcmp(cfg_screendir, "/shots") &&
        cfg_logfile && !strcmp(cfg_logfile, "/tmp/test.log"), "transfer, SEQ, screenshot and log paths");
  CHECK(cfg_zoom == 2 && cfg_splash && cfg_fullscreen && cfg_smoothscale && !cfg_statusline &&
        cfg_columns == 80 && !cfg_termmode && cfg_mono_ui && cfg_menufont == 5 && cfg_splashfont == 4, "display settings");
  CHECK(!cfg_sound && cfg_musicvolume == 37 && cfg_modem, "sound, music and modem");
  CHECK(!cfg_autozmodem && !cfg_transferlog && cfg_lastprotocol == 2 && cfg_lastdirection == 1, "transfer defaults");
  CHECK(cfg_find_bookmark("test.invalid", 6500) == 0 && cfg_bookmark_termmode[0] &&
        !strcmp(cfg_bookmarkfile, "/tmp/test-bookmarks"), "bookmark format, location and mode");
  clear_bookmarks();
  write_cfg("");
  for (i = 0; i < 10; i++) {
    char slot[24];
    snprintf(slot, sizeof slot, "macro%d", i);
    CHECK(cfg_save_setting(slot, slot), "macro saved in Signal profile");
  }
  CHECK(!cfg_readconfig(cfgpath), "load all macro slots");
  for (i = 0; i < 10; i++) {
    char slot[24];
    snprintf(slot, sizeof slot, "macro%d", i);
    CHECK(!strcmp(cfg_macros[i], slot), "macro value restored");
  }
  snprintf(cfg_bookmarkfile,sizeof cfg_bookmarkfile,"%s/boards",dir);
  FILE *many = fopen(cfg_bookmarkfile,"w");
  CHECK(many!=NULL,"open Signal directory");
  if (many) {
    for(i=0;i<MAX_BOOKMARKS+1;i++)
      fprintf(many,"bookmark = B%d, b%d.test, 23, %s%s\n",i,i,profiles[i%PROFILE_COUNT].token,i==40?", favorite":"");
    fclose(many);
    cfg_load_bookmarks();
    CHECK(cfg_numbookmarks==MAX_BOOKMARKS && cfg_favorite[40],"Signal loads beyond 40 and caps the directory");
    CHECK(cfg_write_bookmarks(),"save profiles and favorites");
    clear_bookmarks();
    cfg_load_bookmarks();
    int correct = cfg_numbookmarks==MAX_BOOKMARKS && cfg_favorite[40];
    for(i=0;i<cfg_numbookmarks;i++) if(cfg_bookmark_termmode[i]!=i%PROFILE_COUNT) correct=0;
    CHECK(correct,"all profiles and the favorite round-trip");
    CHECK(cfg_update_board(0,NULL,NULL,0,0,1) && cfg_favorite[39] && !cfg_favorite[40],"favorites follow the correct board on deletion");
    clear_bookmarks();
  }
  write_cfg("crt = 7\nreceivedelay = 57600\nultimate = 192.168.1.64:80\n");
  CHECK(!cfg_readconfig(cfgpath) && cfg_crt==7 && cfg_recvdelay==57600,"CRT and high receive speed settings");
  CHECK(!strcmp(cfg_ultimate,"192.168.1.64:80"),"Ultimate local address");
  snprintf(text, sizeof text, "rm -rf '%s'", dir);
  if (strncmp(dir, "/tmp/cgt-config-test-", 21) == 0 && system(text) != 0) { /* leave it */ }
  printf("\n%s (%d failures)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
  return fails != 0;
}
