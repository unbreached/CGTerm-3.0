#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#ifdef WINDOWS
#include <direct.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#include <limits.h>
#endif
#include "config.h"
#include "replace.h"
#include "paths.h"
#include "gfx.h"


#ifdef WINDOWS
#define DIRCHAR '\\'
#else
#define DIRCHAR '/'
#endif

/* Helper function to validate hostname */
int cfg_valid_host(const char *hostname) {
  if (!hostname || strlen(hostname) >= 256) return 0;
  if (!strncmp(hostname, "tls://", 6)) hostname += 6;
  size_t len = strlen(hostname);
  const char *p;

  if (len == 0 || len > 253) return 0;  /* RFC limits */

  for (p = hostname; *p; p++) {
    /* '_' occurs in real hostnames, ':' in IPv6 literals; the connect
     * dialog and net.c accept both, so a bookmark must survive a restart */
    if (!isalnum((unsigned char)*p) && *p != '.' && *p != '-' && *p != '_' && *p != ':') {
      return 0;  /* Invalid character */
    }
  }

  /* Don't allow hostname to start/end with hyphen or be all dots */
  if (hostname[0] == '-' || hostname[len-1] == '-' || strspn(hostname, ".") == len) {
    return 0;
  }

  return 1;
}

/* Helper function to validate alias */
static int validate_alias(const char *alias) {
  size_t len = strlen(alias);
  const char *p;

  if (len == 0 || len > 64) return 0;  /* Reasonable limit */

  for (p = alias; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c < 32 || c == 127) {  /* No control characters (bytes >= 0x80 are fine) */
      return 0;
    }
  }

  return 1;
}


/* Return zero on malformed or out-of-range input. Check before narrowing. */
int cfg_parse_port(const char *text) {
  int n = 0;
  if (!text) return 0;
  for (; *text; text++) {
    if (*text < '0' || *text > '9') return 0;
    n = 10 * n + *text - '0';
    if (n > 65535) return 0;
  }
  return n;
}

int cfg_find_bookmark(const char *host, int port) {
  int b;
  if (!host) return -1;
  for (b = 0; b < cfg_numbookmarks; b++) {
    if (port == cfg_bookmark_port[b] && cfg_bookmark_host[b] &&
        strcmp(host, cfg_bookmark_host[b]) == 0) return b;
  }
  return -1;
}

int cfg_read = 0;

char *cfg_prefix = NULL;
char *cfg_homedir = NULL;

char *cfg_host = NULL;
unsigned int cfg_port = 23;
char *cfg_keyboard = NULL;
int cfg_zoom = 2;
char *cfg_logfile = NULL;
int cfg_fullscreen = 0;
int cfg_localecho = 0;
int cfg_senddelay = 0;
int cfg_recvdelay = 0;
char cfg_vice[512];
char cfg_ultimate[22];
int cfg_reconnect = 0;
unsigned int cfg_nextreconnect = 0;
int cfg_columns = 40;
int cfg_rows = 25;
int cfg_display, cfg_crt;
const char *const platform_names[4]={"C64","Amiga","Atari","PC/DOS"};
const DisplayProfile profiles[PROFILE_COUNT]={
  {"petscii","C64 ROM","C64 ROM",PLATFORM_C64,40,25,8,8},
  {"ansi","DOS ANSI","IBM VGA",PLATFORM_PC,80,25,8,16},
  {"c64-pro","Commodore 64","C64 Pro Mono",PLATFORM_C64,40,25,8,8},
  {"amiga-plus","Amiga Underground","Topaz Plus",PLATFORM_AMIGA,80,25,8,8},
  {"amiga-scene","Amiga Scene","MicroKnight Plus",PLATFORM_AMIGA,80,25,8,8},
  {"topaz","Amiga Topaz","Topaz 8",PLATFORM_AMIGA,80,25,8,8},
  {"microknight","Amiga MicroKnight","MicroKnight",PLATFORM_AMIGA,80,25,8,8},
  {"mosoul","Amiga Mo'Soul","Mo'Soul",PLATFORM_AMIGA,80,25,8,8},
  {"atari-st","Atari ST","ST-compatible",PLATFORM_ATARI,80,25,8,16},
  {"atari-st8","Atari ST Low","ST-compatible",PLATFORM_ATARI,80,25,8,8},
  {"atari-800","Atari 800","8-bit compatible",PLATFORM_ATARI,40,24,8,8},
  {"dos-classic","DOS Classic","IBM VGA",PLATFORM_PC,80,25,9,16},
  {"dos-high","DOS High Resolution","IBM VGA",PLATFORM_PC,80,50,8,8},
  {"ega","DOS EGA","IBM EGA",PLATFORM_PC,80,25,8,14},
  {"cga","DOS CGA","IBM CGA",PLATFORM_PC,80,25,8,8}
};
int cfg_sound = 1;
int cfg_numbookmarks = 0;
char *cfg_bookmark_alias[MAX_BOOKMARKS];
char *cfg_bookmark_host[MAX_BOOKMARKS];
int cfg_bookmark_port[MAX_BOOKMARKS];
char cfg_xferdir[256];
char cfg_dldir[256];
char cfg_seqdir[256];
char cfg_screendir[256];
int cfg_termmode = 0;
char cfg_connect_name[128] = "";
int cfg_charset = 0;
int cfg_signal_profile;
int cfg_language = 0; /* Signal interface only. Independent of the ROM. */
int cfg_case = 1;

/* First problem found while reading a config file. A bad line is skipped
 * with a warning instead of aborting startup; cgterm shows this on screen
 * because stdout is invisible when launched from Finder or Explorer. */
char cfg_warning[160] = "";
int cfg_warnings = 0;

static int finish_replacement(FILE *out, const char *temp, const char *path, int ok) {
  if (ferror(out)) ok = 0;
  if (fclose(out) != 0) ok = 0;
  if (ok && file_replace(temp, path) == 0) return 1;
  remove(temp);
  return 0;
}

/* Publish a completed portable backup without overwriting an existing file. */
int cfg_new_file(const char *path, const void *bytes, size_t size) {
  char temp[1200];
  FILE *fp = open_replacement_mode(path, temp, sizeof temp, 1);
  if (!fp) return 0;
  int ok = fwrite(bytes, 1, size, fp) == size;
  if (fclose(fp)) ok = 0;
#ifdef WINDOWS
  if (ok && MoveFileExA(temp, path, MOVEFILE_WRITE_THROUGH)) return 1;
  ok = 0;
#else
  if (ok) ok = !link(temp, path);
#endif
  remove(temp);
  return ok;
}

int cfg_replace_binary(const char *path, const char *header, const void *bytes, size_t size) {
  char temp[1024];
  FILE *out = open_replacement_mode(path, temp, sizeof temp, 1);
  if (!out) return 0;
  return finish_replacement(out, temp, path,
                            fputs(header, out) >= 0 && fwrite(bytes, 1, size, out) == size);
}

#ifdef WINDOWS
/* Inspect the opened handle before any I/O. Reject reparse points, device
 * handles and shared hard links even when opening an existing file. */
FILE *cfg_windows_file(const char *path, int append) {
  BY_HANDLE_FILE_INFORMATION info;
  HANDLE h = CreateFileA(path, append ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ,
                         NULL, append ? OPEN_ALWAYS : OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT, NULL);
  if (h == INVALID_HANDLE_VALUE) {
    DWORD code = GetLastError();
    errno = code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND ? ENOENT : EACCES;
    return NULL;
  }
  if (GetFileType(h) != FILE_TYPE_DISK || !GetFileInformationByHandle(h, &info) ||
      (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
      info.nNumberOfLinks != 1) {
    CloseHandle(h);
    errno = EACCES;
    return NULL;
  }
  int fd = _open_osfhandle((intptr_t)h, _O_BINARY | _O_NOINHERIT |
                           (append ? (_O_WRONLY | _O_APPEND) : _O_RDONLY));
  if (fd < 0) { CloseHandle(h); return NULL; }
  FILE *f = _fdopen(fd, append ? "ab" : "rb");
  if (!f) _close(fd);
  return f;
}
#endif

FILE *cfg_private_read(const char *path) {
#ifdef WINDOWS
  return cfg_windows_file(path, 0);
#else
  int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
  struct stat st;
  FILE *in;
  if (fd < 0) return NULL;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
      st.st_nlink != 1 || !(in = fdopen(fd, "rb"))) {
    close(fd);
    return NULL;
  }
  return in;
#endif
}

FILE *cfg_private_append(const char *path) {
#ifdef WINDOWS
  return cfg_windows_file(path, 1);
#else
  int fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600);
  struct stat st;
  FILE *out;
  if (fd < 0) return NULL;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
      st.st_nlink != 1 || fchmod(fd, 0600)) {
    close(fd);
    return NULL;
  }
  out = fdopen(fd, "ab");
  if (!out) close(fd);
  return out;
#endif
}

static void cfg_warn(const char *fmt, ...) {
  char msg[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  printf("%s\n", msg);
  if (cfg_warnings++ == 0) {
    snprintf(cfg_warning, sizeof(cfg_warning), "%s", msg);
  }
}
   /* 1 = lower/upper (CGTerm default, what PETSCII boards expect), 0 = upper/graphics */
int cfg_bookmark_termmode[MAX_BOOKMARKS];
unsigned char cfg_favorite[MAX_BOOKMARKS];
char cfg_macros[10][256];   /* text macros, sent on Meta+0..9 (issue #8) */
int cfg_smoothscale = 0;    /* 0 = crisp integer zoom, 1 = stretch to fill window (issue #1) */
int cfg_editmode = 0;
int cfg_debugmode = 0;
int cfg_splash = 1;
int cfg_modem = 0;
int cfg_splashfont = 6;  /* C64 Pro Mono */
int cfg_gallery, cfg_theme, cfg_recovery;
int cfg_mono_ui = 1;  /* Use the bundled terminal typeface unless Inter was selected. */
char cfg_board_tab[16];  /* Signal directory category, empty for automatic selection. */
int cfg_menufont = 8;  /* Edit Undo */
int cfg_statusline = 1;
int cfg_skip_cfg_bookmarks = 0;
static int cfg_bookmarks_from_cfg = 0;
static int cfg_bookmark_errors = 0;
int cfg_autozmodem = 1;
int cfg_lastprotocol = 0;
int cfg_lastdirection = 0;
int cfg_musicvolume = 64;
int cfg_transferlog = 1;
char *cfg_userdir = NULL;
static char userdir[512];
#ifdef WINDOWS
char cfg_bookmarkfile[256] = "cgterm-bookmarks.cfg";
#else
char cfg_bookmarkfile[256] = "~/.cgterm-bookmarks";
#endif

char host[256];
char keyboard[256];
char logfile[256];
char prefix[256];

FILE *fh = NULL;


static const char *cfg_default_keyboard_profile(void) {
  /* With unicode-first input, one keyboard file works for all
   * platforms and languages. Language is handled by charset ROM
   * selection and SDL unicode input. */
  return "default.kbd";
}

int cfg_init(char *argv0) {
#ifdef WINDOWS
  /* Try USERPROFILE first, then HOMEDRIVE+HOMEPATH, then current dir */
  if ((cfg_homedir = getenv("USERPROFILE")) == NULL) {
    const char *homedrive = getenv("HOMEDRIVE");
    const char *homepath = getenv("HOMEPATH");
    static char win_home[512];
    if (homedrive && homepath) {
      snprintf(win_home, sizeof(win_home), "%s%s", homedrive, homepath);
      cfg_homedir = win_home;
    } else {
      printf("No home directory found, using current directory\n");
      cfg_homedir = ".";
    }
  }
#else
  if ((cfg_homedir = getenv("HOME")) == NULL) {
    printf("$HOME is not set, using current directory\n");
    cfg_homedir = ".";
  }
#endif

  /* Per-user data directory. On Windows the config, bookmarks, notes and
   * history used to be bare relative names resolved against the current
   * directory, so launching from another folder "lost" them. They now live
   * under %APPDATA%\CGTerm; an existing set in the start folder is copied
   * over once. */
#ifdef WINDOWS
  {
    const char *appdata = getenv("APPDATA");
    const char *userprofile = getenv("USERPROFILE");
    if (cfg_signal_profile) {
      const char *base = appdata && *appdata ? appdata : userprofile;
      if (!base || !*base || strlen(base) > sizeof(userdir)-64) return 1;
      snprintf(userdir, sizeof(userdir), "%s\\CGTerm Signal", base);
      if (_mkdir(userdir) && errno != EEXIST) return 1;
    } else if (appdata && appdata[0]) {
      snprintf(userdir, sizeof(userdir), "%s\\CGTerm", appdata);
      _mkdir(userdir);
    } else if (userprofile && userprofile[0]) {
      /* APPDATA missing (stripped service account, some sandboxes): keep the
       * per-user files under the profile, not the launch directory, so
       * bookmarks and config are not "lost" when started from elsewhere. */
      snprintf(userdir, sizeof(userdir), "%s\\CGTerm", userprofile);
      _mkdir(userdir);
    } else {
      snprintf(userdir, sizeof(userdir), ".");
    }
    cfg_userdir = userdir;
    if (!cfg_signal_profile) {
      static const char *legacy[] = { "cgterm.cfg", "cgterm-bookmarks.cfg", "cgterm-notes.cfg", "cgterm-history.log", "cgchat.cfg", "cgedit.cfg", NULL };
      int i;
      /* Old versions kept these files next to the program. Take them from
       * there, never from the current directory: started inside an
       * unpacked archive or a share, a planted cgterm.cfg or notes file
       * would otherwise become the user's own for good. */
      char exedir[MAX_PATH] = "";
      DWORD got = GetModuleFileNameA(NULL, exedir, sizeof(exedir));
      char *slash = (got > 0 && got < sizeof(exedir)) ? strrchr(exedir, '\\') : NULL;
      if (slash) *slash = 0; else exedir[0] = 0;
      for (i = 0; exedir[0] && legacy[i]; i++) {
        char dst[600], src[600];
        snprintf(dst, sizeof(dst), "%s\\%s", userdir, legacy[i]);
        snprintf(src, sizeof(src), "%s\\%s", exedir, legacy[i]);
        if (!cfg_file_exists(dst) && cfg_file_exists(src)) {
          CopyFileA(src, dst, TRUE);
        }
      }
    }
  }
#else
  if (cfg_signal_profile) {
    struct stat st;
    if (*cfg_homedir != '/' || strlen(cfg_homedir) > sizeof(userdir)-64) return 1;
    snprintf(userdir, sizeof(userdir), "%s/.cgterm-signal", cfg_homedir);
    if (mkdir(userdir, 0700) && errno != EEXIST) return 1;
    if (lstat(userdir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) return 1;
  } else snprintf(userdir, sizeof(userdir), "%s", cfg_homedir);
  cfg_userdir = userdir;
#endif

  path_init(argv0);
  snprintf(prefix, sizeof(prefix), "%s", path_asset_root());
  cfg_prefix = prefix;
  path_build_asset(keyboard, sizeof(keyboard), cfg_default_keyboard_profile());
  cfg_keyboard = keyboard;

  /* Charset defaults to US/UK (0). Swedish/German ROMs replace PETSCII
   * graphics chars with ÅÖÄ/ÄÖÜ which breaks PETSCII art on most BBSes.
   * Users can switch charset via menu (H) or config: charset = swedish */

  /* Upload default: home directory */
#ifdef WINDOWS
  {
    const char *userprofile = getenv("USERPROFILE");
    if (userprofile) {
      snprintf(cfg_xferdir, sizeof(cfg_xferdir), "%s", userprofile);
    } else {
      if (getcwd(cfg_xferdir, sizeof(cfg_xferdir)) == NULL) snprintf(cfg_xferdir, sizeof(cfg_xferdir), ".");
    }
  }
#else
  if (cfg_homedir && cfg_homedir[0] != '.') {
    snprintf(cfg_xferdir, sizeof(cfg_xferdir), "%s", cfg_homedir);
  } else {
    if (getcwd(cfg_xferdir, sizeof(cfg_xferdir)) == NULL) snprintf(cfg_xferdir, sizeof(cfg_xferdir), ".");
  }
#endif

  /* Download default: ~/Downloads or %USERPROFILE%\Downloads */
#ifdef WINDOWS
  {
    const char *userprofile = getenv("USERPROFILE");
    if (userprofile) {
      snprintf(cfg_dldir, sizeof(cfg_dldir), "%s\\Downloads", userprofile);
    } else {
      if (getcwd(cfg_dldir, sizeof(cfg_dldir)) == NULL) snprintf(cfg_dldir, sizeof(cfg_dldir), ".");
    }
  }
#else
  if (cfg_homedir && cfg_homedir[0] != '.') {
    snprintf(cfg_dldir, sizeof(cfg_dldir), "%s/Downloads", cfg_homedir);
  } else {
    if (getcwd(cfg_dldir, sizeof(cfg_dldir)) == NULL) snprintf(cfg_dldir, sizeof(cfg_dldir), ".");
  }
#endif

  /* SEQ files and screenshots default to the download directory */
  snprintf(cfg_seqdir, sizeof(cfg_seqdir), "%s", cfg_dldir);
  snprintf(cfg_screendir, sizeof(cfg_screendir), "%s", cfg_dldir);

  return(0);
}


int cfg_change_dir(char *dirbuffer, const char *newdir) {
  int l, n;
  char *p;
  char newdirbuf[256];
  if (!newdir || strlen(newdir) >= sizeof(newdirbuf)) return 0;

  snprintf(newdirbuf, sizeof(newdirbuf), "%s", newdir);
  newdir = newdirbuf;

  n = strlen(newdir);
  if (n == 0 || (n == 1 && strcmp(".", newdir) == 0)) {
    return 1;
  }
#ifdef WINDOWS
  /* Strip brackets from drive entries like [D:\] */
  if (n > 2 && newdirbuf[0] == '[' && newdirbuf[n-1] == ']') {
    memmove(newdirbuf, newdirbuf + 1, n - 2);
    newdirbuf[n - 2] = 0;
    n -= 2;
    newdir = newdirbuf;
  }
  if (n > 0 && newdir[n - 1] == DIRCHAR) {
    newdirbuf[n - 1] = 0;
    n--;
  }
  if (n > 1 && newdir[1] == ':' && isalpha((unsigned char)newdir[0])) {
    /* Keep a drive root absolute. A disk image must retain its extension
     * so a saved Windows download target is recognized on the next run. */
    memcpy(dirbuffer, newdir, n);
    if (n == 2) dirbuffer[n++] = DIRCHAR;
    dirbuffer[n] = 0;
    return 1;
  }
#else
  // Replaces dir if first char is / or ~
  if (newdir[0] == '/' || newdir[0] == '~') {
    snprintf(dirbuffer, 256, "%s", newdir);
    return 1;
  }
  if (newdir[n - 1] == DIRCHAR) {
    newdirbuf[n - 1] = 0;
    n--;
  }
#endif
  l = strlen(dirbuffer);
  if (l == 0 || (l == 1 && strcmp(".", dirbuffer) == 0)) {
    snprintf(dirbuffer, 256, "%s", newdir);
    return 1;
  }
  if (n == 2 && strcmp("..", newdir) == 0) {
    if ((p = strrchr(dirbuffer, DIRCHAR))) {
      if (p != dirbuffer) {
#ifdef WINDOWS
	if (p == dirbuffer + 2 && dirbuffer[1] == ':') {
	  dirbuffer[3] = 0;
	  return 1;
	}
#endif
	*p = 0;
	return 1;
      } else {
	dirbuffer[1] = 0;
	return 1;
      }
    }
  }
  /* Reject overlong paths before changing any part of the destination. */
  if (l + (dirbuffer[l-1] != DIRCHAR) + n >= 256) return 0;
  if (dirbuffer[l-1] != DIRCHAR) dirbuffer[l++] = DIRCHAR;
  memcpy(dirbuffer+l, newdir, n+1);
  return 1;
}


int cfg_file_exists(char *filename) {
  if ((fh = fopen(filename, "r")) == NULL) {
    return(0);
  } else {
    fclose(fh);
    return(1);
  }
}


void cfg_sethost(char *h) {
  snprintf(host, sizeof(host), "%s", h);
  cfg_host = host;
}


int addhost(int num, char *alias, char *hostname, int port) {
    char *ptr;
    char *chr;
    char _debugMsg[256];

  if (num < 0 || num >= BOOKMARK_LIMIT || !alias || !hostname) return 0;
  snprintf(_debugMsg, sizeof(_debugMsg), "adding %s (%s:%d)", alias, hostname, port);
    cfg_debug(_debugMsg);
  if ((ptr = malloc(strlen(hostname) + 1)) == NULL) {
    printf("addhost: malloc failed for hostname\n");
    cfg_bookmark_host[num] = NULL;
    cfg_bookmark_alias[num] = NULL;
    cfg_bookmark_port[num] = 0;
    return(0);
  }
  strcpy(ptr, hostname);
  if ((chr = strchr(ptr, ','))) {
    *chr = 0;
  }
  cfg_bookmark_host[num] = ptr;

  if ((ptr = malloc(strlen(alias) + 1)) == NULL) {
    printf("addhost: malloc failed for alias\n");
    free(cfg_bookmark_host[num]);
    cfg_bookmark_host[num] = NULL;
    cfg_bookmark_alias[num] = NULL;
    cfg_bookmark_port[num] = 0;
    return(0);
  }
  strcpy(ptr, alias);
  if (strlen(alias) > 27) {
    ptr[27] = 0;
  }
  if ((chr = strchr(ptr, ','))) {
    *chr = 0;
  }
  cfg_bookmark_alias[num] = ptr;

  cfg_bookmark_port[num] = port;
  return(1);
}


/* Match whole fields. A failed parse must never dial a prefix of a host
 * or silently replace a malformed port with the Telnet default. */
static char *trim_field(char *s) {
  char *end;
  while (isspace((unsigned char)*s)) s++;
  end = s + strlen(s);
  while (end > s && isspace((unsigned char)end[-1])) *--end = 0;
  return s;
}

static int parse_bookmark(char *line, char **alias, char **hostname, int *port, int *ansi, unsigned char *favorite) {
  char *field[5], *p = strchr(line, '=');
  int n = 0;
  if (!p) return 0;
  *p++ = 0;
  if (strcmp(trim_field(line), "bookmark")) return 0;
  while (p) {
    char *start = p;
    if (n == 5) return 0;
    p = strchr(p, ',');
    if (p) *p++ = 0;
    field[n++] = trim_field(start);
    if (!field[n-1][0]) return 0;
  }
  if (n == 5 && strcmp(field[4],"favorite")) return 0;
  if (favorite) *favorite = n == 5;
  *alias = *hostname = field[0];
  *port = 23;
  *ansi = 0;
  if (n == 2 && strspn(field[1], "0123456789") == strlen(field[1])) {
    *port = cfg_parse_port(field[1]);
  } else if (n >= 2) {
    *hostname = field[1];
    if (n >= 3) *port = cfg_parse_port(field[2]);
    if (n >= 4) {
      int p = 0;
      while (p < PROFILE_COUNT && strcmp(field[3], profiles[p].token)) ++p;
      if (p == PROFILE_COUNT) return 0;
      *ansi = p;
    }
  }
  if ((n == 1 || (n == 2 && *hostname != *alias)) && !strncmp(*hostname, "tls://", 6)) *port = 992;
  return *port && cfg_valid_host(*hostname) && (*alias == *hostname || validate_alias(*alias));
}

static int addbookmark(char *line) {
  char *alias, *hostname;
  int port, ansi;
  if (cfg_numbookmarks >= BOOKMARK_LIMIT || !parse_bookmark(line, &alias, &hostname, &port, &ansi, &cfg_favorite[cfg_numbookmarks]) ||
      !addhost(cfg_numbookmarks, alias, hostname, port)) return 0;
  cfg_bookmark_termmode[cfg_numbookmarks++] = ansi;
  return 1;
}


/* Split "key = value" into key (<= 15 chars) and value (rest of the line,
 * leading/trailing blanks and CR/LF removed). Unlike the old
 * sscanf("%15s = %255s") this keeps values that contain spaces, e.g. a
 * Windows "C:\\Users\\John Smith\\Downloads" download directory, which
 * cfg_save_setting() writes and which was then silently truncated at the
 * first space on the next start. A leading "~/" is expanded to $HOME. */
static int cfg_parse_line(const char *linebuf, char *key, size_t keysz, char *value, size_t valsz) {
  const char *p = linebuf;
  size_t n = 0;

  while (*p == ' ' || *p == '\t') p++;
  while (*p && *p != ' ' && *p != '\t' && *p != '=' && *p != '\r' && *p != '\n') {
    if (n + 1 < keysz) key[n++] = *p;
    p++;
  }
  key[n] = 0;
  if (n == 0) return 0;
  while (*p == ' ' || *p == '\t') p++;
  if (*p != '=') return 0;
  p++;
  while (*p == ' ' || *p == '\t') p++;
  n = 0;
  if (p[0] == '~' && (p[1] == '/' || p[1] == '\\') && cfg_homedir) {
    n = strlen(cfg_homedir);
    if (n >= valsz) n = valsz - 1;
    memcpy(value, cfg_homedir, n);
    p++;
  }
  while (*p && *p != '\r' && *p != '\n') {
    /* Bookmark records are parsed from the original full line. A truncated
     * path, hostname or macro would target something the user did not enter. */
    if (n + 1 < valsz) value[n++] = *p;
    else if (strcmp(key, "bookmark")) return 0;
    p++;
  }
  while (n && (value[n - 1] == ' ' || value[n - 1] == '\t')) n--;
  value[n] = 0;
  /* A key with an "=" but an empty value is valid, e.g. an empty macro slot
   * ("macro0 = ") that cfg_save_setting writes. Returning 0 here made the
   * reader treat that line as a fatal error and refuse the whole config. */
  return 2;
}


signed int cfg_readconfig(char *configfile) {
  FILE *cfg;
  char linebuf[1024], key[16], value[256];   /* line: room for "macroN = " + a 255-char value */
  int line = 0;

  if ((cfg = fopen(configfile, "r")) == NULL) {
    return(0);
  } else {
    cfg_read = 1;
  }

  while (fgets(linebuf, sizeof(linebuf), cfg) != NULL) {

    if (strlen(linebuf) >= sizeof(linebuf) - 1) {
      /* Too long to be a valid setting. Skip the rest of the physical line
       * and carry on: refusing to start over one bad line locked users out
       * (a long macro or directory path was enough). */
      int ch;
      cfg_warn("Line %d in %s is too long, ignored", line + 1, configfile);
      if (linebuf[strlen(linebuf) - 1] != '\n') {
        while ((ch = fgetc(cfg)) != EOF && ch != '\n') {
        }
      }
      ++line;
      continue;
    }

    if (linebuf[0] == '#') {
    } else if (strlen(linebuf) >= 3) {

      if (cfg_parse_line(linebuf, key, sizeof(key), value, sizeof(value)) == 2) {

	if (strcmp(key, "host") == 0) {
	  /* let the resolver decide: "localhost" and tunnel aliases have no dot */
	  if (*value) cfg_sethost(value); else cfg_host = NULL;
	} else if (strcmp(key, "port") == 0) {
	  {
	    int old = cfg_port;
	    cfg_port = cfg_parse_port(value);
	    if (cfg_port <= 0 || cfg_port > 65535) {
	      cfg_warn("Invalid port number in %s: %s", configfile, value);
	      cfg_port = old;
	    }
	  }
	} else if (strcmp(key, "senddelay") == 0) {
	  {
	    int old = cfg_senddelay;
	    cfg_senddelay = strtol(value, (char **)NULL, 10);
	    if (cfg_senddelay < 0 || cfg_senddelay > 10000) {
	      cfg_warn("Invalid send delay in %s: %s", configfile, value);
	      cfg_senddelay = old;
	    }
	  }
	} else if (strcmp(key, "ultimate") == 0) {
          if (strlen(value)<sizeof cfg_ultimate && !value[strspn(value,"0123456789.:")])
            strcpy(cfg_ultimate,value);
        } else if (strcmp(key, "vice") == 0) {
          if (path_is_absolute(value) && strlen(value)<sizeof cfg_vice) strcpy(cfg_vice,value);
        } else if (strcmp(key, "crt") == 0) {
          if (strlen(value) == 1 && *value >= '0' && *value <= '7') cfg_crt = *value - '0';
        } else if (strcmp(key, "receivedelay") == 0) {
	  {
	    int old = cfg_recvdelay;
	    cfg_recvdelay = strtol(value, (char **)NULL, 10);
	    if (cfg_recvdelay < 0 || (cfg_recvdelay > 10000 && cfg_recvdelay != 14400 && cfg_recvdelay != 28800 && cfg_recvdelay != 57600)) {
	      cfg_warn("Invalid receive delay in %s: %s", configfile, value);
	      cfg_recvdelay = old;
	    }
	  }
	} else if (strcmp(key, "keyboard") == 0) {
          if (path_is_absolute(value)) {
            strncpy(keyboard, value, sizeof(keyboard) - 1);
            keyboard[sizeof(keyboard) - 1] = 0;
          } else {
            path_build_asset(keyboard, sizeof(keyboard), value);
          }
	  cfg_keyboard = keyboard;
	} else if (strcmp(key, "logfile") == 0) {
	  snprintf(logfile, sizeof(logfile), "%s", value);
	  cfg_logfile = logfile;
	} else if (strcmp(key, "xferdir") == 0) {
	  cfg_change_dir(cfg_xferdir, value);
	} else if (strcmp(key, "dldir") == 0) {
	  cfg_change_dir(cfg_dldir, value);
	} else if (strcmp(key, "seqdir") == 0) {
	  cfg_change_dir(cfg_seqdir, value);
	} else if (strcmp(key, "screendir") == 0) {
	  cfg_change_dir(cfg_screendir, value);
	} else if (strcmp(key, "localecho") == 0) {
	  if (strcmp("yes", value) == 0) {
	    cfg_localecho = 1;
	  } else if (strcmp("no", value) == 0) {
	    cfg_localecho = 0;
	  } else {
	    cfg_warn("Invalid localecho value in %s: %s", configfile, value);
	  }
	} else if (strcmp(key, "fullscreen") == 0) {
	  if (strcmp("yes", value) == 0) {
	    cfg_fullscreen = 1;
	  } else if (strcmp("no", value) == 0) {
	    cfg_fullscreen = 0;
	  } else {
	    cfg_warn("Invalid fullscreen value in %s: %s", configfile, value);
	  }
	} else if (strcmp(key, "sound") == 0) {
	  if (strcmp("yes", value) == 0) {
	    cfg_sound = 1;
	  } else if (strcmp("no", value) == 0) {
	    cfg_sound = 0;
	  } else {
	    cfg_warn("Invalid sound value in %s: %s", configfile, value);
	  }
        
    } else if (strcmp(key, "debug") == 0) {
        if (strcmp("yes", value) == 0) {
            cfg_debugmode = 1;
        } else if (strcmp("no", value) == 0) {
            cfg_debugmode = 0;
        } else {
            cfg_warn("Invalid debug mode value in %s: %s", configfile, value);
        }

    } else if (strcmp(key, "splash") == 0) {
        if (strcmp("yes", value) == 0) {
            cfg_splash = 1;
        } else if (strcmp("no", value) == 0) {
            cfg_splash = 0;
        } else {
            cfg_warn("Invalid splash value in %s: %s", configfile, value);
        }

    } else if (strcmp(key, "splashfont") == 0) {
        cfg_splashfont = strtol(value, (char **)NULL, 10);
        if (cfg_splashfont < 0 || cfg_splashfont > 20) cfg_splashfont = 0;

    } else if (!strcmp(key, "tabrecovery")) {
        cfg_recovery = !strcmp(value, "1");
    } else if (!strcmp(key, "boardview")) {
        cfg_gallery = !strcmp(value, "gallery");
    } else if (!strcmp(key, "uitheme")) {
        cfg_theme = *value >= '0' && *value < '0' + SIGNAL_THEME_COUNT && !value[1] ? *value - '0' : 0;
    } else if (strcmp(key, "boardtab") == 0) {
        snprintf(cfg_board_tab, sizeof(cfg_board_tab), "%.15s", value);
    } else if (strcmp(key, "titlefont") == 0) {
        cfg_mono_ui = strcmp(value, "inter") != 0;
    } else if (strcmp(key, "menufont") == 0) {
        cfg_menufont = strtol(value, (char **)NULL, 10);
        if (cfg_menufont < 0 || cfg_menufont > 20) cfg_menufont = 0;

    } else if (strcmp(key, "charset") == 0) {
        if (strcmp("swedish", value) == 0 || strcmp("se", value) == 0) {
            cfg_charset = 1;
        } else if (strcmp("german", value) == 0 || strcmp("de", value) == 0) {
            cfg_charset = 2;
        } else {
            cfg_charset = 0;
        }

    } else if (strcmp(key, "modem") == 0) {
        if (strcmp("yes", value) == 0) {
            cfg_modem = 1;
        } else if (strcmp("no", value) == 0) {
            cfg_modem = 0;
        }

    } else if (strcmp(key, "smoothscale") == 0) {
        cfg_smoothscale = (strcmp("yes", value) == 0 || strcmp("1", value) == 0) ? 1 : 0;

    } else if (strncmp(key, "macro", 5) == 0 && key[5] >= '0' && key[5] <= '9' && key[6] == 0) {
        /* macro0..macro9: text sent on Meta+0..9 (issue #8) */
        int slot = key[5] - '0';
        snprintf(cfg_macros[slot], sizeof(cfg_macros[slot]), "%s", value);

	} else if (strcmp(key, "zoom") == 0) {
	  {
	    int old = cfg_zoom;
	    cfg_zoom = strtol(value, (char **)NULL, 10);
	    if (cfg_zoom <= 0 || cfg_zoom > 8) {
	      cfg_warn("Invalid zoom value in %s: %s", configfile, value);
	      cfg_zoom = old;
	    }
	  }
	} else if (strcmp(key, "reconnect") == 0) {
	  {
	    int old = cfg_reconnect;
	    cfg_reconnect = strtol(value, (char **)NULL, 10);
	    if (cfg_reconnect < 0 || cfg_reconnect > 10000) {
	      cfg_warn("Invalid reconnect delay in %s: %s", configfile, value);
	      cfg_reconnect = old;
	    }
	  }
	} else if (strcmp(key, "columns") == 0) {
	  {
	    int old = cfg_columns;
	    cfg_columns = strtol(value, (char **)NULL, 10);
	    if (cfg_columns != 40 && cfg_columns != 80) {
	      cfg_warn("Invalid number of columns in %s: %s", configfile, value);
	      cfg_columns = old;
	    }
	  }
	} else if (strcmp(key, "bookmarkfile") == 0) {
	  snprintf(cfg_bookmarkfile, sizeof(cfg_bookmarkfile), "%s", value);
	} else if (strcmp(key, "bookmark") == 0) {
	  if (cfg_skip_cfg_bookmarks) {
	    /* system config seeds only a first run; the user's own file rules */
	  } else if (addbookmark(linebuf) == 0) {
	    cfg_bookmark_errors++;
	    cfg_warn("Syntax error in %s line %d", configfile, line + 1);
	  } else {
	    cfg_bookmarks_from_cfg++;
	  }
	} else if (strcmp(key, "case") == 0) {
	  if (strcmp(value, "upper") == 0) {
	    cfg_case = 0;
	    gfx_setfont(0);
	  } else if (strcmp(value, "lower") == 0) {
	    cfg_case = 1;
	    gfx_setfont(1);
	  } else {
	    cfg_warn("Invalid case value in %s line %d: %s", configfile, line + 1, value);
	  }
	} else if (strcmp(key, "statusline") == 0) {
	  cfg_statusline = (strcmp("yes", value) == 0);
	} else if (strcmp(key, "autozmodem") == 0) {
	  cfg_autozmodem = (strcmp("yes", value) == 0);
	} else if (strcmp(key, "transferlog") == 0) {
	  cfg_transferlog = (strcmp("yes", value) == 0);
	} else if (strcmp(key, "lastprotocol") == 0) {
	  cfg_lastprotocol = (int)strtol(value, (char **)NULL, 10);
	  if (cfg_lastprotocol < 0 || cfg_lastprotocol > 16) cfg_lastprotocol = 0;
	} else if (strcmp(key, "lastdirection") == 0) {
	  cfg_lastdirection = (int)strtol(value, (char **)NULL, 10);
	  if (cfg_lastdirection < 0 || cfg_lastdirection > 2) cfg_lastdirection = 0;
	} else if (strcmp(key, "musicvolume") == 0) {
	  cfg_musicvolume = (int)strtol(value, (char **)NULL, 10);
	  if (cfg_musicvolume < 0) cfg_musicvolume = 0;
	  if (cfg_musicvolume > 128) cfg_musicvolume = 128;
	} else if (strcmp(key, "language") == 0) {
      cfg_language = !strcmp(value, "sv") ? 1 : !strcmp(value, "de") ? 2 : 0;
    } else if (strcmp(key, "termmode") == 0) {
	  if (strcmp(value, "ansi") == 0) {
	    cfg_termmode = 1;
	  } else if (strcmp(value, "petscii") == 0) {
	    cfg_termmode = 0;
	  } else {
	    cfg_warn("Invalid termmode value in %s line %d: %s", configfile, line + 1, value);
	  }
	} else {
	  cfg_warn("Unknown config key in %s line %d", configfile, line + 1);
	}

      } else {
	cfg_warn("Error in %s line %d", configfile, line + 1);
      }

    } else {

      /* parse into a separate buffer — sscanf with overlapping source and
       * destination (linebuf into linebuf) is undefined behaviour */
      char tok[256];
      if (sscanf(linebuf, "%255s", tok) == 0) {
	cfg_warn("Syntax error in %s line %d", configfile, line + 1);
      }

    }

    ++line;
  }

  if (ferror(cfg)) {
    printf("read error\n");
    fclose(cfg);
    return(-1);
  }


  fclose(cfg);
  return(0);
}


void cfg_writeconfig(char **data, char *configfile) {
  FILE *cfg;

  char temp[1100];
  if ((cfg = open_replacement(configfile, temp, sizeof temp)) == NULL) {
    return;
  }

  while (*data) {
    fprintf(cfg, "%s\n", *data++);
  }

  finish_replacement(cfg, temp, configfile, 1);
}

/* Get the config file path */
static void cfg_get_config_path(char *out, size_t outsz) {
#ifdef WINDOWS
  cfg_user_file(out, outsz, "cgterm.cfg");
#else
  cfg_user_file(out, outsz, "cgtermrc");
#endif
}


/* Save a single setting to the config file.
 * If the key already exists, update it in place.
 * If not, append it at the end. */
/* A config that is a symlink (a dotfiles checkout) is rewritten where it
 * really lives, instead of being replaced by a regular file. */
static void cfg_resolve_link(char *path, size_t size) {
#if !defined(WINDOWS) && !defined(__WIN32__)
  struct stat st;
  char real[PATH_MAX];
  if (lstat(path, &st) == 0 && S_ISLNK(st.st_mode) && realpath(path, real) != NULL) {
    snprintf(path, size, "%.*s", (int)size - 1, real);
  }
#else
  (void)path; (void)size;
#endif
}

/* Give the rewritten file the permissions of the one it replaces: a config
 * the user made private (macros can hold passwords) must stay private. */
static void cfg_copy_mode(const char *original, FILE *out) {
#if !defined(WINDOWS) && !defined(__WIN32__)
  struct stat st;
  if (out != NULL && stat(original, &st) == 0) {
    fchmod(fileno(out), st.st_mode & 0777);
  }
#else
  (void)original; (void)out;
#endif
}

int cfg_save_setting(const char *key, const char *value) {
  char fname[512];
  char tmpname[560];
  char linebuf[1024];
  FILE *in, *out;
  int found = 0;
  int ends_nl = 1;
  int keylen = (int)strlen(key);

  cfg_get_config_path(fname, sizeof(fname));
  cfg_resolve_link(fname, sizeof(fname));
  in = fopen(fname, "r");
  if (!in && errno != ENOENT) return 0;
  out = open_replacement(fname, tmpname, sizeof(tmpname));
  if (!out) {
    if (in) fclose(in);   /* don't leak the input handle when temp open fails */
    return(0);
  }
  cfg_copy_mode(fname, out);

  if (in) {
    while (fgets(linebuf, sizeof(linebuf), in)) {
      /* Check if this line has our key */
      char *p = linebuf;
      while (*p == ' ' || *p == '\t') p++;
      if (*p != '#' && strncmp(p, key, keylen) == 0) {
        char *eq = p + keylen;
        while (*eq == ' ' || *eq == '\t') eq++;
        if (*eq == '=') {
          /* Found it — write updated value */
          fprintf(out, "%s = %s\n", key, value);
          found = 1;
          ends_nl = 1;
          continue;
        }
      }
      fputs(linebuf, out);
      if (linebuf[0]) ends_nl = (linebuf[strlen(linebuf) - 1] == '\n');
    }
    if (ferror(in)) {
      fclose(in);
      return finish_replacement(out, tmpname, fname, 0);
    }
    fclose(in);
  }

  if (!found) {
    /* a last line without a newline (Notepad, TextEdit) must not be glued
     * to the new setting */
    if (!ends_nl) fputc('\n', out);
    fprintf(out, "%s = %s\n", key, value);
  }
  return finish_replacement(out, tmpname, fname, 1);
}


int cfg_disable_splash(void) {
  cfg_splash = 0;
  return cfg_save_setting("splash", "no");
}

void cfg_debug(const char *s){
    //Prints a debug message to output
    if(cfg_debugmode == 1){
        puts(s);
    }
}


void cfg_user_file(char *out, size_t size, const char *name) {
#ifdef WINDOWS
  snprintf(out, size, "%s\\%s", cfg_userdir ? cfg_userdir : ".", name);
#else
  snprintf(out, size, "%s/.%s", cfg_userdir ? cfg_userdir : ".", name);
#endif
}


char *cfg_user_path(char *out, size_t size, const char *name) {
  cfg_user_file(out, size, name);
  return out;
}


void cfg_resolve_bookmarkfile(char *resolved, size_t size) {
  if (cfg_signal_profile && !strcmp(cfg_bookmarkfile, "~/.cgterm-bookmarks")) {
    cfg_user_file(resolved, size, "cgterm-bookmarks");
    return;
  }
#ifdef WINDOWS
  if (!path_is_absolute(cfg_bookmarkfile) && cfg_bookmarkfile[0] != '~') {
    cfg_user_file(resolved, size, cfg_bookmarkfile);
    return;
  }
#endif
  if (cfg_bookmarkfile[0] == '~') {
#ifdef WINDOWS
    if (cfg_bookmarkfile[1] == '/' || cfg_bookmarkfile[1] == '\\') {
      snprintf(resolved, size, "%s\\%s", cfg_homedir, cfg_bookmarkfile + 2);
    } else {
      snprintf(resolved, size, "%s", cfg_bookmarkfile);
    }
#else
    if (cfg_bookmarkfile[1] == '/') {
      snprintf(resolved, size, "%s%s", cfg_homedir, cfg_bookmarkfile + 1);
    } else {
      snprintf(resolved, size, "%s", cfg_bookmarkfile);
    }
#endif
  } else {
    snprintf(resolved, size, "%s", cfg_bookmarkfile);
  }
}


void cfg_load_bookmarks(void) {
  FILE *bf;
  char linebuf[1024];
  char resolved[512];

  cfg_resolve_bookmarkfile(resolved, sizeof(resolved));

  if ((bf = fopen(resolved, "r")) == NULL) {
    return;
  }

  while (fgets(linebuf, sizeof(linebuf), bf) != NULL) {
    if (linebuf[0] == '#' || strlen(linebuf) < 3) {
      continue;
    }
    if (!strchr(linebuf, '\n') && !feof(bf)) {
      int c;
      while ((c = fgetc(bf)) != EOF && c != '\n') {}
      continue;
    }
    if (cfg_numbookmarks < BOOKMARK_LIMIT && !addbookmark(linebuf))
      cfg_warn("Ignoring invalid bookmark in %s", resolved);
  }

  fclose(bf);
}


int cfg_append_bookmark(const char *alias, const char *host, int port, int ansi) {
  if ((unsigned)ansi >= PROFILE_COUNT) return 0;
  FILE *bf;
  char resolved[512];
  char safe_alias[28];
  int i;

  /* The alias is written into a comma-separated record; a comma in it would
   * shift the fields on reload (the text after it parses as the host). Map
   * commas to spaces so the bookmark round-trips. */
  for (i = 0; alias[i] && i < (int)sizeof(safe_alias) - 1; i++) {
    safe_alias[i] = (alias[i] == ',') ? ' ' : alias[i];
  }
  safe_alias[i] = 0;

  cfg_resolve_bookmarkfile(resolved, sizeof(resolved));

  {
    int need_nl = 0, ok;
    FILE *rf = fopen(resolved, "rb");
    if (rf) {
      if (fseek(rf, -1L, SEEK_END) == 0) {
        int last = fgetc(rf);
        need_nl = last != EOF && last != '\n';
      }
      fclose(rf);
    } else if (errno != ENOENT) return 0;
    bf = cfg_private_append(resolved);
    if (!bf) return 0;
    ok = fprintf(bf, "%sbookmark = %s, %s, %d%s%s\n", need_nl ? "\n" : "",
                 safe_alias, host, port, ansi ? ", " : "", ansi ? profiles[ansi].token : "") >= 0;
    return fclose(bf) == 0 && ok;
  }
}

int cfg_write_bookmarks(void) {
  char path[512], temp[560];
  FILE *out;
  int i;
  cfg_resolve_bookmarkfile(path, sizeof(path));
  cfg_resolve_link(path, sizeof(path));
  out = open_replacement(path, temp, sizeof(temp));
  if (!out) return 0;
  cfg_copy_mode(path, out);
  for (i = 0; i < cfg_numbookmarks; i++) {
    int p = cfg_bookmark_termmode[i];
    if ((unsigned)p >= PROFILE_COUNT) return finish_replacement(out, temp, path, 0);
    int explicit = p || cfg_favorite[i];
    fprintf(out, "bookmark = %s, %s, %d%s%s%s\n", cfg_bookmark_alias[i], cfg_bookmark_host[i],
            cfg_bookmark_port[i], explicit ? ", " : "", explicit ? profiles[p].token : "",
            cfg_favorite[i] ? ", favorite" : "");
  }
  return finish_replacement(out, temp, path, 1);
}

/* A saved login belongs to the exact endpoint. Only the last alias can
 * retire it. Check this again at commit time, after the confirmation UI. */
int cfg_board_forgets_login(int index, const char *host, int port) {
  if (index < 0 || index >= cfg_numbookmarks) return 0;
  const char *old = cfg_bookmark_host[index];
  int number = cfg_bookmark_port[index];
  if (host && number == port && !strcmp(host, old)) return 0;
  for (int i = 0; i < cfg_numbookmarks; ++i)
    if (i != index && cfg_bookmark_port[i] == number && !strcmp(cfg_bookmark_host[i], old))
      return 0;
  return cfg_login_state(old, number) != LOGIN_NONE;
}

/* Index -1 adds a row. A null host removes it. Revert the in-memory list
 * on a failed rewrite. Never delete a credential before a successful write. */
int cfg_update_board(int index, const char *name, const char *host, int port, int ansi, int confirmed) {
  if ((unsigned)ansi >= PROFILE_COUNT) return 0;
  int n = cfg_numbookmarks, adding = index == -1;
  if (adding) index = n;
  if (index < 0 || index >= BOOKMARK_LIMIT || (!adding && index >= n)) return 0;
  if (host && (!name || !validate_alias(name) || strlen(name) > 27 || strchr(name, ',') ||
               !cfg_valid_host(host) || port < 1 || port > 65535)) return 0;
  int retire = cfg_board_forgets_login(index, host, port);
  if ((!host && (adding || !confirmed)) || (retire && !confirmed)) return 0;

  char *names[MAX_BOOKMARKS], *hosts[MAX_BOOKMARKS];
  int ports[MAX_BOOKMARKS], modes[MAX_BOOKMARKS];
  unsigned char stars[MAX_BOOKMARKS];
  memcpy(stars, cfg_favorite, sizeof stars);
  memcpy(names, cfg_bookmark_alias, sizeof names);
  memcpy(hosts, cfg_bookmark_host, sizeof hosts);
  memcpy(ports, cfg_bookmark_port, sizeof ports);
  memcpy(modes, cfg_bookmark_termmode, sizeof modes);
  if (host) {
    char *alias = strdup(name), *address = strdup(host);
    if (!alias || !address) { free(alias); free(address); return 0; }
    cfg_bookmark_alias[index] = alias;
    cfg_bookmark_host[index] = address;
    cfg_bookmark_port[index] = port;
    cfg_bookmark_termmode[index] = ansi;
    if (adding) { cfg_favorite[index]=0; ++cfg_numbookmarks; }
  } else {
    --cfg_numbookmarks;
    for (int i = index; i < cfg_numbookmarks; ++i) {
      cfg_bookmark_alias[i] = names[i+1];
      cfg_bookmark_host[i] = hosts[i+1];
      cfg_bookmark_port[i] = ports[i+1];
      cfg_bookmark_termmode[i] = modes[i+1];
      cfg_favorite[i] = stars[i+1];
    }
    cfg_bookmark_alias[n-1] = cfg_bookmark_host[n-1] = NULL;
    cfg_bookmark_port[n-1] = cfg_bookmark_termmode[n-1] = cfg_favorite[n-1] = 0;
  }
  int written = cfg_write_bookmarks();
  if (!written || (retire && !cfg_forget_login(hosts[index], ports[index]))) {
    if (host) {
      free(cfg_bookmark_alias[index]);
      free(cfg_bookmark_host[index]);
    }
    memcpy(cfg_bookmark_alias, names, sizeof names);
    memcpy(cfg_bookmark_host, hosts, sizeof hosts);
    memcpy(cfg_bookmark_port, ports, sizeof ports);
    memcpy(cfg_bookmark_termmode, modes, sizeof modes);
    memcpy(cfg_favorite, stars, sizeof stars);
    cfg_numbookmarks = n;
    if (written && !cfg_write_bookmarks()) cfg_warn("Cannot restore board directory. Check file permissions.");
    return 0;
  }
  if (!adding) { free(names[index]); free(hosts[index]); }
  return 1;
}

void cfg_save_bookmark(char *alias, char *host, int port) {
  cfg_append_bookmark(alias, host, port, cfg_termmode == 1);
}


/* Does the bookmark file already hold host:port? */
static int cfg_bookmarkfile_has(const char *host, int port) {
  FILE *bf;
  char resolved[512], line[512];
  int found = 0;

  cfg_resolve_bookmarkfile(resolved, sizeof(resolved));
  if ((bf = fopen(resolved, "r")) == NULL) return 0;
  while (!found && fgets(line, sizeof(line), bf)) {
    char *name, *address;
    int number, mode;
    if (parse_bookmark(line, &name, &address, &number, &mode, NULL) &&
        !strcmp(host, address) && port == number) found = 1;
  }
  fclose(bf);
  return found;
}


/* "bookmark =" lines in the per-user config were loaded on every start,
 * while Delete in the bookmark list only rewrote the bookmark file, so
 * deleted boards came back next launch. Move them to the bookmark file
 * once (skipping ones already there) and strip them from the config.
 * The in-memory list is cleared; the caller loads the bookmark file. */
int cfg_migrate_bookmarks(const char *userconfig) {
  int i, moved = 0, failed = cfg_bookmark_errors;
  FILE *in, *out;
  char tmpname[600], line[1024];

  if (cfg_bookmarks_from_cfg == 0) {
    return 0;
  }
  for (i = 0; i < cfg_numbookmarks; i++) {
    if (cfg_bookmark_host[i] && !cfg_bookmarkfile_has(cfg_bookmark_host[i], cfg_bookmark_port[i])) {
      if (cfg_append_bookmark(cfg_bookmark_alias[i] ? cfg_bookmark_alias[i] : cfg_bookmark_host[i],
                              cfg_bookmark_host[i], cfg_bookmark_port[i], cfg_bookmark_termmode[i]))
        moved++;
      else failed = 1;
    }
    free(cfg_bookmark_alias[i]);
    free(cfg_bookmark_host[i]);
    cfg_bookmark_alias[i] = NULL;
    cfg_bookmark_host[i] = NULL;
  }
  cfg_numbookmarks = 0;
  cfg_bookmarks_from_cfg = 0;
  cfg_bookmark_errors = 0;

  if (failed) {
    cfg_warn("Bookmark migration incomplete. Original configuration retained.");
    return moved;
  }
  /* Strip only valid, successfully migrated records from the config. */
  if (userconfig && (in = fopen(userconfig, "r")) != NULL) {
    if ((out = open_replacement(userconfig, tmpname, sizeof(tmpname))) != NULL) {
      int ok = 1;
      cfg_copy_mode(userconfig, out);
      while (fgets(line, sizeof(line), in)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "bookmark", 8) == 0 && (p[8] == ' ' || p[8] == '=' || p[8] == '\t')) {
          char copy[1024], *alias, *address;
          int number, mode;
          snprintf(copy, sizeof(copy), "%s", p);
          if (parse_bookmark(copy, &alias, &address, &number, &mode, NULL) &&
              cfg_bookmarkfile_has(address, number)) continue;
        }
        if (fputs(line, out) == EOF) ok = 0;
      }
      if (ferror(in)) ok = 0;
      fclose(in);
      if (!finish_replacement(out, tmpname, userconfig, ok))
        cfg_warn("Could not update the config after migrating bookmarks");
    } else {
      fclose(in);
    }
  }
  printf("Moved %d bookmark(s) from the config file to the bookmark file\n", moved);
  return moved;
}


/* ---- Bookmark notes ----
 * Stored in ~/.cgterm-notes as:
 *   [host:port]
 *   line 1 of note
 *   line 2 of note
 *   [next_host:port]
 *   ...
 */

static char notes_path[640];
static void cfg_notes_path(void) {
#ifdef WINDOWS
  cfg_user_file(notes_path, sizeof(notes_path), "cgterm-notes.cfg");
#else
  cfg_user_file(notes_path, sizeof(notes_path), "cgterm-notes");
#endif
}

static FILE *open_notes(void) {
#ifdef WINDOWS
  return cfg_windows_file(notes_path, 0);
#else
  struct stat st;
  int fd = open(notes_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return NULL;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
      st.st_nlink != 1 || fchmod(fd, 0600)) {
    close(fd);
    errno = EACCES;
    return NULL;
  }
  FILE *f = fdopen(fd, "r");
  if (!f) close(fd);
  return f;
#endif
}

/* Values above 10000 select exact high baud presets. Legacy receive limits use ms per character
 * (one byte is pulled off the socket at most that often), but boards these days
 * fly by far too fast to read, so the Options panel presents it as an old-modem
 * baud rate instead (GitHub issue #3). 10 bits/byte (8N1) -> ms/char = 10000/baud. */
const char *cfg_recvspeed_label(int ms) {
  if (ms == 14400) return "14400 baud";
  if (ms == 28800) return "28800 baud";
  if (ms == 57600) return "57600 baud";
  if (ms <= 0)  return "unlimited";
  if (ms <= 1)  return "9600 baud";
  if (ms <= 4)  return "2400 baud";
  if (ms <= 8)  return "1200 baud";
  if (ms <= 33) return "300 baud";
  return "slow";
}

/* Next value when the user presses [R]: unlimited -> 2400 -> 1200 -> 300 ->
 * 9600 -> 14400 -> 28800 -> 57600 -> unlimited. Any off-preset value drops back to unlimited. */
int cfg_recvspeed_next(int ms) {
  switch (ms) {
    case 0:  return 4;    /* unlimited -> 2400 baud */
    case 4:  return 8;    /* 2400 -> 1200 */
    case 8:  return 33;   /* 1200 -> 300 */
    case 33: return 1;    /* 300 -> 9600 */
    case 1: return 14400;
    case 14400: return 28800;
    case 28800: return 57600;
    case 57600: return 0;
    default: return 0;
  }
}


/* Save/overwrite note for a given host:port */
static int write_note(const char *host, int port, const char *note) {
  FILE *f, *tmp;
  char key[272], line[2048];   /* as long as the reader's: a login script is one long line */
  char tmppath[680];
  int skipping = 0;
  int line_start = 1;   /* this piece begins a physical line */
  int ends_nl = 1;

  cfg_notes_path();
  snprintf(key, sizeof(key), "[%s:%d]", host, port);
  tmp = open_replacement(notes_path, tmppath, sizeof(tmppath));
  if (!tmp) return 0;

  /* Copy existing notes, skipping the one we're replacing. */
  f = open_notes();
  if (!f && errno != ENOENT) return finish_replacement(tmp, tmppath, notes_path, 0);
  if (f) {
    while (fgets(line, sizeof(line), f)) {
      int is_hdr = 0;
      int piece_start = line_start;
      line_start = (line[0] && line[strlen(line) - 1] == '\n');
      if (piece_start && line[0] == '[') {
        int t = strlen(line);
        while (t > 0 && (line[t-1] == '\n' || line[t-1] == '\r')) t--;
        if (t > 0 && line[t-1] == ']') is_hdr = 1;  /* real "[host:port]" */
      }
      if (is_hdr) {
        int len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
        if (strcmp(line, key) == 0) {
          skipping = 1;
          continue;
        } else {
          skipping = 0;
        }
        fprintf(tmp, "%s\n", line);
        ends_nl = 1;
      } else if (!skipping) {
        fputs(line, tmp);
        if (line[0]) ends_nl = (line[strlen(line) - 1] == '\n');
      }
    }
    if (ferror(f)) {
      fclose(f);
      return finish_replacement(tmp, tmppath, notes_path, 0);
    }
    fclose(f);
  }
  secret_clear(line, sizeof line);
  /* never glue a new section onto a last line that has no newline: that
   * turned "s:password" into "s:password[other.board:23]" */
  if (!ends_nl) fputc('\n', tmp);

  /* Append new note, one leading space per line (see cfg_get_bookmark_note) */
  if (note && note[0]) {
    const char *p = note;
    fprintf(tmp, "%s\n", key);
    while (*p) {
      const char *eol = strchr(p, '\n');
      size_t len = eol ? (size_t)(eol - p) : strlen(p);
      fprintf(tmp, " %.*s\n", (int)len, p);
      p = eol ? eol + 1 : p + len;
    }
  }

  return finish_replacement(tmp, tmppath, notes_path, 1);
}


/* A reference, not a script, is persisted in the note. Binding it to the
 * exact endpoint (including transport) prevents copying a reference to
 * another board. Never expose a legacy login line in the notes editor. */
typedef struct {
  char note[2048], legacy[LOGIN_SIZE], id[VAULT_ID_LEN + 1];
  int state;
} Note;

static int parse_note_line(Note *n, const char *line, int allow_ref) {
  const char *p = line;
  while (*p == ' ' || *p == '\t') p++;
  if (!strncmp(p, "login-ref=", 10) || !strncmp(p, "login-held=", 11)) {
    int held = p[6] == 'h';
    p += held ? 11 : 10;
    if (!allow_ref || n->state || strlen(p) != VAULT_ID_LEN ||
        strspn(p, "0123456789abcdef") != VAULT_ID_LEN) return 0;
    strcpy(n->id, p);
    n->state = held ? LOGIN_HELD : LOGIN_SAVED;
  } else if (!strncmp(p, "login=", 6) || !strncmp(p, "login:", 6)) {
    p += 6;
    if (!*p) return 1;
    if (n->state || strlen(p) >= sizeof n->legacy) return 0;
    strcpy(n->legacy, p);
    n->state = LOGIN_LEGACY;
  } else {
    size_t used = strlen(n->note);
    if (used + strlen(line) + !!used >= sizeof n->note) return 0;
    if (used) n->note[used++] = '\n';
    strcpy(n->note + used, line);
  }
  return 1;
}

static int read_note(const char *host, int port, Note *n) {
  char key[272], line[2050];
  int found = 0, inside = 0, ok = 1;
  memset(n, 0, sizeof *n);
  if (!cfg_valid_host(host) || port < 1 || port > 65535) return LOGIN_ERROR;
  cfg_notes_path();
  FILE *f = open_notes();
  if (!f) return errno == ENOENT ? LOGIN_NONE : LOGIN_ERROR;
  snprintf(key, sizeof key, "[%s:%d]", host, port);
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    if (!len || (line[len-1] != '\n' && !feof(f))) { ok = 0; break; }
    while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
    if (len && line[0] == '[' && line[len-1] == ']') {
      inside = !strcmp(line, key);
      if (inside && found++) { ok = 0; break; }
    } else if (inside && !parse_note_line(n, line + (line[0] == ' '), 1)) {
      ok = 0;
      break;
    }
  }
  if (ferror(f)) ok = 0;
  fclose(f);
  secret_clear(line, sizeof line);
  if (!ok) { secret_clear(n, sizeof *n); return LOGIN_ERROR; }
  return n->state;
}

static void login_account(char *account, const char *host, int port, const char *id) {
  snprintf(account, 384, "CGTerm/%s/[%s]:%d/%s", cfg_signal_profile ? "Signal" : "Classic",
           host, port, id);
}

const char *cfg_get_bookmark_note(const char *host, int port) {
  static char visible[2048];
  Note n;
  read_note(host, port, &n);
  strcpy(visible, n.note);
  secret_clear(&n, sizeof n);
  return visible;
}

int cfg_login_state(const char *host, int port) {
  Note n;
  int state = read_note(host, port, &n);
  secret_clear(&n, sizeof n);
  return state;
}

int cfg_load_login(const char *host, int port, char *out) {
  Note n;
  char account[384];
  int ok = 0;
  secret_clear(out, LOGIN_SIZE);
  if (read_note(host, port, &n) == LOGIN_SAVED) {
    login_account(account, host, port, n.id);
    ok = vault_get(account, out);
  }
  secret_clear(&n, sizeof n);
  return ok;
}

static int write_reference(const char *host, int port, const char *text, const char *id, int held) {
  char data[2120];
  if (!*id) return write_note(host, port, text);
  snprintf(data, sizeof data, "%s%s%s%s", text, *text ? "\n" : "", held ? "login-held=" : "login-ref=", id);
  return write_note(host, port, data);
}

/* Read back the newly stored value before replacing any old script.
 * A failed vault operation leaves the original section untouched. */
static int replace_login(const char *host, int port, const Note *old,
                         const char *text, const char *script, int held) {
  char id[VAULT_ID_LEN+1], account[384], check[LOGIN_SIZE] = {0};
  if (!script || !*script || strlen(script) >= LOGIN_SIZE || strpbrk(script, "\r\n") ||
      !vault_new_id(id)) return 0;
  login_account(account, host, port, id);
  if (!vault_put(account, script)) return 0;
  int verified = vault_get(account, check) && !strcmp(check, script);
  secret_clear(check, sizeof check);
  if (!verified || !write_reference(host, port, text, id, held)) {
    if (!vault_remove(account)) cfg_warn("Could not remove unused login from OS storage.");
    return 0;
  }
  if (old->state == LOGIN_SAVED || old->state == LOGIN_HELD) {
    login_account(account, host, port, old->id);
    if (!vault_remove(account)) cfg_warn("Login replaced. Remove old entry from OS storage.");
  }
  return 1;
}

int cfg_store_login(const char *host, int port, const char *script) {
  Note n;
  int ok = read_note(host, port, &n) >= 0 && replace_login(host, port, &n, n.note, script, 0);
  secret_clear(&n, sizeof n);
  return ok;
}

int cfg_migrate_login(const char *host, int port) {
  Note n;
  int state = read_note(host, port, &n);
  int ok = state >= 0;
  if (state == LOGIN_LEGACY)
    ok = replace_login(host, port, &n, n.note, n.legacy, cfg_find_bookmark(host, port) < 0);
  else if (state == LOGIN_HELD)
    ok = cfg_find_bookmark(host, port) >= 0 && write_reference(host, port, n.note, n.id, 0);
  secret_clear(&n, sizeof n);
  return ok;
}

/* Old releases left login lines behind when a bookmark was removed.
 * Walk the notes themselves, including those addresses. Keep orphaned
 * logins disabled until the user explicitly enables one in Notes. */
int cfg_migrate_logins(void) {
  struct { char host[256]; int port; } pending[128];
  size_t count = 0;
  char line[2050], host[256] = "";
  int port = 0, ok = 1;
  cfg_notes_path();
  FILE *f = open_notes();
  if (!f) return errno == ENOENT;
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    if (!len || (line[len-1] != '\n' && !feof(f))) { ok = 0; break; }
    while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
    if (len >= 2 && line[0] == '[' && line[len-1] == ']') {
      line[len-1] = 0;
      char *colon = strrchr(line, ':');
      port = 0;
      if (colon) {
        *colon++ = 0;
        if (cfg_valid_host(line + 1)) {
          strcpy(host, line + 1);
          port = cfg_parse_port(colon);
        }
      }
      continue;
    }
    const char *p = line + strspn(line, " \t");
    if (strncmp(p, "login=", 6) && strncmp(p, "login:", 6)) continue;
    if (!p[6]) continue;
    if (!port || count == sizeof pending / sizeof *pending) { ok = 0; break; }
    strcpy(pending[count].host, host);
    pending[count++].port = port;
  }
  if (ferror(f)) ok = 0;
  fclose(f);
  secret_clear(line, sizeof line);
  for (size_t i = 0; i < count; i++) {
    if (cfg_login_state(pending[i].host, pending[i].port) != LOGIN_LEGACY ||
        !cfg_migrate_login(pending[i].host, pending[i].port)) {
      ok = 0;
      break;
    }
  }
  if (!ok) cfg_warn("Check Auto-login. Unmigrated logins may remain in plaintext and are disabled.");
  return ok;
}

int cfg_forget_login(const char *host, int port) {
  Note n;
  char account[384];
  int state = read_note(host, port, &n);
  int ok = state >= 0;
  if (state == LOGIN_SAVED || state == LOGIN_HELD) {
    login_account(account, host, port, n.id);
    ok = vault_remove(account);
  }
  if (ok && state != LOGIN_NONE) ok = write_note(host, port, n.note);
  secret_clear(&n, sizeof n);
  return ok;
}

int cfg_set_bookmark_note(const char *host, int port, const char *note) {
  Note old, next = {0};
  char text[2048];
  int ok = 0;
  if (read_note(host, port, &old) < 0 || !note || strlen(note) >= sizeof text || strchr(note,'\r'))
    goto finish;
  strcpy(text, note);
  for (char *p = text; p; ) {
    char *end = strchr(p, '\n');
    if (end) *end++ = 0;
    if (!parse_note_line(&next, p, 0)) goto finish;
    p = end;
  }
  if (next.state == LOGIN_LEGACY)
    ok = replace_login(host, port, &old, next.note, next.legacy, 0);
  else if (old.state == LOGIN_LEGACY)
    ok = replace_login(host, port, &old, next.note, old.legacy, 0);
  else
    ok = write_reference(host, port, next.note, old.id, old.state == LOGIN_HELD);
finish:
  secret_clear(text, sizeof text);
  secret_clear(&old, sizeof old);
  secret_clear(&next, sizeof next);
  return ok;
}

void cfg_log_connection(const char *host, int port) {
  FILE *hf;
  char fname[512];
  time_t now;
  struct tm *tm_info;

#ifdef WINDOWS
  cfg_user_file(fname, sizeof(fname), "cgterm-history.log");
#else
  cfg_user_file(fname, sizeof(fname), "cgterm-history");
#endif

  now = time(NULL);
  tm_info = localtime(&now);

  /* An auto-redial against a board that accepts and drops would add a line
   * a second: the same board within a minute is one visit. */
  {
    static char last_host[256] = "";
    static int last_port = 0;
    static time_t last_time = 0;
    if (last_port == port && strcmp(last_host, host) == 0 && now - last_time < 60) {
      last_time = now;
      return;
    }
    snprintf(last_host, sizeof(last_host), "%s", host);
    last_port = port;
    last_time = now;
  }

  /* Keep the file bounded: past 256 KB, keep the newest half. */
  {
    struct stat st;
    if (stat(fname, &st) == 0 && st.st_size > 262144) {
      FILE *in = fopen(fname, "rb");
      char *buf = malloc(131072);
      if (in != NULL && buf != NULL && fseek(in, -131072L, SEEK_END) == 0) {
        size_t got = fread(buf, 1, 131072, in);
        char *start = memchr(buf, '\n', got);
        char tmpname[560];
        FILE *out;
        if (start && !ferror(in) && (out = open_replacement(fname, tmpname, sizeof(tmpname)))) {
          size_t keep = got - (size_t)(start + 1 - buf);
          int wrote = (fwrite(start + 1, 1, keep, out) == keep);
          fclose(in);
          in = NULL;
          finish_replacement(out, tmpname, fname, wrote);
        }
      }
      if (in != NULL) fclose(in);
      free(buf);
    }
  }

  if (tm_info && (hf = cfg_private_append(fname)) != NULL) {
    fprintf(hf, "%04d-%02d-%02d %02d:%02d:%02d  %s:%d\n",
            tm_info->tm_year + 1900, tm_info->tm_mon + 1, tm_info->tm_mday,
            tm_info->tm_hour, tm_info->tm_min, tm_info->tm_sec,
            host, port);
    fclose(hf);
  }
}


/* Newest-first, de-duplicated view of the connection history written by
 * cfg_log_connection(). Returns the number of entries filled. */
int cfg_read_history(CfgHistoryEntry *entries, int max) {
  FILE *hf;
  char fname[512];
  char line[512];
  CfgHistoryEntry *all;
  int n = 0, i, j, k, out = 0;
  const int cap = 4096;

#ifdef WINDOWS
  cfg_user_file(fname, sizeof(fname), "cgterm-history.log");
#else
  cfg_user_file(fname, sizeof(fname), "cgterm-history");
#endif
  if (max <= 0 || (hf = fopen(fname, "r")) == NULL) {
    return 0;
  }
  if ((all = malloc(sizeof(*all) * cap)) == NULL) {
    fclose(hf);
    return 0;
  }
  /* The file is never trimmed, so keep the newest `cap` lines in a ring:
   * stopping at the first `cap` meant new connections vanished from the
   * history list once the file grew past that. */
  while (fgets(line, sizeof(line), hf)) {
    char *sep, *colon;
    CfgHistoryEntry entry, *e = &entry;
    size_t len = strlen(line);
    while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
    if (len < 22) continue;
    sep = line + 19;              /* "YYYY-MM-DD HH:MM:SS  host:port" */
    while (*sep == ' ') sep++;
    colon = strrchr(sep, ':');
    if (!colon || colon == sep) continue;
    memcpy(e->when, line, 19);
    e->when[19] = 0;
    {
      size_t hl = (size_t)(colon - sep);
      if (hl >= sizeof(e->host)) continue;
      memcpy(e->host, sep, hl);
      e->host[hl] = 0;
    }
    e->port = cfg_parse_port(colon + 1);
    if (!e->port || !cfg_valid_host(e->host)) continue;
    all[n % cap] = entry;
    n++;
  }
  fclose(hf);
  /* walk backwards (newest last in the file), skipping repeats */
  for (k = 0; k < n && k < cap && out < max; k++) {
    int dup = 0;
    i = (n - 1 - k) % cap;
    for (j = 0; j < out; j++) {
      if (entries[j].port == all[i].port && strcmp(entries[j].host, all[i].host) == 0) {
        dup = 1;
        break;
      }
    }
    if (!dup) {
      entries[out++] = all[i];
    }
  }
  free(all);
  return out;
}
