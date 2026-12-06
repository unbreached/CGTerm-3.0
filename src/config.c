#include <stdio.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#ifdef WINDOWS
#include <direct.h>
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
static int validate_hostname(const char *hostname) {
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
int cfg_reconnect = 0;
unsigned int cfg_nextreconnect = 0;
int cfg_columns = 40;
int cfg_rows = 25;
int cfg_sound = 1;
int cfg_numbookmarks = 0;
char *cfg_bookmark_alias[40];
char *cfg_bookmark_host[40];
int cfg_bookmark_port[40];
char cfg_xferdir[256];
char cfg_dldir[256];
char cfg_seqdir[256];
char cfg_screendir[256];
int cfg_termmode = 0;
char cfg_connect_name[128] = "";
int cfg_charset = 0;
int cfg_case = 1;

/* First problem found while reading a config file. A bad line is skipped
 * with a warning instead of aborting startup; cgterm shows this on screen
 * because stdout is invisible when launched from Finder or Explorer. */
char cfg_warning[160] = "";
int cfg_warnings = 0;

/* Restrict a file we just opened for writing to its owner. The notes file
 * holds auto-login passwords in plaintext, and captures and the debug trace
 * contain whatever was typed; with a default umask they were world-readable. */
void cfg_make_private(FILE *f) {
#if !defined(WINDOWS) && !defined(__WIN32__)
  if (f) fchmod(fileno(f), S_IRUSR | S_IWUSR);
#else
  (void)f;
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
int cfg_bookmark_termmode[40];
char cfg_macros[10][256];   /* text macros, sent on Meta+0..9 (issue #8) */
int cfg_smoothscale = 0;    /* 0 = crisp integer zoom, 1 = stretch to fill window (issue #1) */
int cfg_editmode = 0;
int cfg_debugmode = 0;
int cfg_splash = 1;
int cfg_modem = 0;
int cfg_splashfont = 6;  /* C64 Pro Mono */
int cfg_menufont = 8;  /* Edit Undo */
int cfg_statusline = 1;
int cfg_skip_cfg_bookmarks = 0;
static int cfg_bookmarks_from_cfg = 0;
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
    if (appdata && appdata[0]) {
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
    {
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
  snprintf(userdir, sizeof(userdir), "%s", cfg_homedir);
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


void real_cfg_change_dir(char *dirbuffer, const char *newdir) {
  int l, n;
  char *p;
  char newdirbuf[1024];

  snprintf(newdirbuf, sizeof(newdirbuf), "%s", newdir);
  newdir = newdirbuf;

  n = strlen(newdir);
  if (n == 0 || (n == 1 && strcmp(".", newdir) == 0)) {
    return;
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
    snprintf(dirbuffer, 256, "%s\\", newdir);
    return;
  }
#else
  // Replaces dir if first char is / or ~
  if (newdir[0] == '/' || newdir[0] == '~') {
    snprintf(dirbuffer, 256, "%s", newdir);
    return;
  }
  if (newdir[n - 1] == DIRCHAR) {
    newdirbuf[n - 1] = 0;
    n--;
  }
#endif
  l = strlen(dirbuffer);
  if (l == 0 || (l == 1 && strcmp(".", dirbuffer) == 0)) {
    snprintf(dirbuffer, 256, "%s", newdir);
    return;
  }
  if (n == 2 && strcmp("..", newdir) == 0) {
    if ((p = strrchr(dirbuffer, DIRCHAR))) {
      if (p != dirbuffer) {
#ifdef WINDOWS
	if (p == dirbuffer + 2 && dirbuffer[1] == ':') {
	  dirbuffer[3] = 0;
	  return;
	}
#endif
	*p = 0;
	return;
      } else {
	dirbuffer[1] = 0;
	return;
      }
    }
  }
  if (dirbuffer[l - 1] != DIRCHAR) {
    /* Need room for separator + null. dirbuffer is a 256-byte fixed array. */
    if (l + 1 >= 256) {
      return;
    }
    dirbuffer[l++] = DIRCHAR;
    dirbuffer[l] = 0;
  }
  {
    size_t used = strlen(dirbuffer);
    if (used + 1 < 256) {
      /* bounded append; truncation of an over-long path is intended */
      snprintf(dirbuffer + used, 256 - used, "%s", newdir);
    }
  }
}

int cfg_change_dir(char *dirbuffer, const char *newdir) {
  real_cfg_change_dir(dirbuffer, newdir);
  return(1);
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


int addbookmark(char *line) {
  char alias[256], hostname[256];
  int port;

  if (cfg_numbookmarks >= 40) {
    printf("Too many bookmarks\n");
    return(0);
  }

  port = 23;

  // scanf is a piece of poop!
  if (sscanf(line, "bookmark = %255[^,] , %255[a-zA-Z0-9._:-] , %d \n", alias, hostname, &port) == 3) {
  } else if (sscanf(line, "bookmark = %255[a-zA-Z0-9._:-] , %d \n", hostname, &port) == 2) {
    snprintf(alias, sizeof(alias), "%s", hostname);
  } else if (sscanf(line, "bookmark = %255[^,] , %255[a-zA-Z0-9._:-] \n", alias, hostname) == 2) {
  } else if (sscanf(line, "bookmark = %255[a-zA-Z0-9._:-] \n", hostname) == 1) {
    snprintf(alias, sizeof(alias), "%s", hostname);
  } else {
    return(0);
  }

  /* Validate parsed data before using */
  if (!validate_hostname(hostname)) {
    printf("Invalid hostname in config: %s\n", hostname);
    return(0);
  }

  if (!validate_alias(alias)) {
    printf("Invalid alias in config: %s\n", alias);
    return(0);
  }

  if (port <= 0 || port > 65535) {
    printf("Invalid port in config: %d\n", port);
    return(0);
  }

  if (!addhost(cfg_numbookmarks, alias, hostname, port)) {
    /* allocation failed — don't register a NULL bookmark slot */
    return(0);
  }

  /* Check for optional mode field: "bookmark = alias, host, port, ansi" */
  cfg_bookmark_termmode[cfg_numbookmarks] = 0;  /* default: PETSCII */
  {
    char *p = line;
    int commas = 0;
    while (*p) {
      if (*p == ',') commas++;
      if (commas == 3) {
        p++;
        while (*p == ' ') p++;
        if (strncmp(p, "ansi", 4) == 0) {
          cfg_bookmark_termmode[cfg_numbookmarks] = 1;
        }
        break;
      }
      p++;
    }
  }

  ++cfg_numbookmarks;
  return(1);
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
    if (n + 1 < valsz) value[n++] = *p;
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
	  cfg_sethost(value);
	} else if (strcmp(key, "port") == 0) {
	  {
	    int old = cfg_port;
	    cfg_port = strtol(value, (char **)NULL, 10);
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
	} else if (strcmp(key, "receivedelay") == 0) {
	  {
	    int old = cfg_recvdelay;
	    cfg_recvdelay = strtol(value, (char **)NULL, 10);
	    if (cfg_recvdelay < 0 || cfg_recvdelay > 10000) {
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

  if ((cfg = fopen(configfile, "w")) == NULL) {
    return;
  }

  while (*data) {
    fprintf(cfg, "%s\n", *data++);
  }

  fclose(cfg);
}

/* Get the config file path */
static void cfg_get_config_path(char *out, size_t outsz) {
#ifdef WINDOWS
  cfg_user_file(out, outsz, "cgterm.cfg");
#else
  snprintf(out, outsz, "%s/.cgtermrc", cfg_homedir);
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
  char tmpname[512];
  char linebuf[1024];
  FILE *in, *out;
  int found = 0;
  int ends_nl = 1;
  int keylen = (int)strlen(key);

  cfg_get_config_path(fname, sizeof(fname));
  cfg_resolve_link(fname, sizeof(fname));
  snprintf(tmpname, sizeof(tmpname), "%.*s.tmp", (int)sizeof(tmpname) - 5, fname);

  in = fopen(fname, "r");
  out = fopen(tmpname, "w");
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
    fclose(in);
  }

  if (!found) {
    /* a last line without a newline (Notepad, TextEdit) must not be glued
     * to the new setting */
    if (!ends_nl) fputc('\n', out);
    fprintf(out, "%s = %s\n", key, value);
  }
  if (ferror(out) || fclose(out) != 0) {
    /* disk full / I/O error: keep the original config untouched */
    remove(tmpname);
    return(0);
  }

  if (file_replace(tmpname, fname) != 0) {
    remove(tmpname);   /* the original is still in place */
    return(0);
  }
  return(1);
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
  snprintf(out, size, "%s/.%s", cfg_homedir ? cfg_homedir : ".", name);
#endif
}


char *cfg_user_path(char *out, size_t size, const char *name) {
  cfg_user_file(out, size, name);
  return out;
}


void cfg_resolve_bookmarkfile(char *resolved, size_t size) {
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
  char linebuf[256];
  char resolved[512];

  cfg_resolve_bookmarkfile(resolved, sizeof(resolved));

  if ((bf = fopen(resolved, "r")) == NULL) {
    return;
  }

  while (fgets(linebuf, sizeof(linebuf), bf) != NULL) {
    if (linebuf[0] == '#' || strlen(linebuf) < 3) {
      continue;
    }
    addbookmark(linebuf);
  }

  fclose(bf);
}


void cfg_append_bookmark(const char *alias, const char *host, int port, int ansi) {
  FILE *bf;
  char resolved[512];
  char safe_alias[256];
  int i;

  /* The alias is written into a comma-separated record; a comma in it would
   * shift the fields on reload (the text after it parses as the host). Map
   * commas to spaces so the bookmark round-trips. */
  for (i = 0; alias[i] && i < (int)sizeof(safe_alias) - 1; i++) {
    safe_alias[i] = (alias[i] == ',') ? ' ' : alias[i];
  }
  safe_alias[i] = 0;

  cfg_resolve_bookmarkfile(resolved, sizeof(resolved));

  /* a last line without a newline must not be glued to the new record */
  {
    int need_nl = 0;
    FILE *rf = fopen(resolved, "rb");
    if (rf != NULL) {
      if (fseek(rf, -1L, SEEK_END) == 0) {
        int last = fgetc(rf);
        need_nl = (last != EOF && last != '\n');
      }
      fclose(rf);
    }
    if (need_nl && (bf = fopen(resolved, "a")) != NULL) {
      fputc('\n', bf);
      fclose(bf);
    }
  }

  if ((bf = fopen(resolved, "a")) != NULL) {
    if (ansi) {
      fprintf(bf, "bookmark = %s, %s, %d, ansi\n", safe_alias, host, port);
    } else {
      fprintf(bf, "bookmark = %s, %s, %d\n", safe_alias, host, port);
    }
    fclose(bf);
  }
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
    char *p = strchr(line, '='), *c1, *c2;
    if (!p || (c1 = strchr(p, ',')) == NULL) continue;
    c1++;
    while (*c1 == ' ') c1++;
    if ((c2 = strchr(c1, ',')) == NULL) continue;
    {
      size_t hl = (size_t)(c2 - c1);
      while (hl && c1[hl - 1] == ' ') hl--;
      if (hl == strlen(host) && strncmp(c1, host, hl) == 0 && strtol(c2 + 1, NULL, 10) == port) found = 1;
    }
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
  int i, moved = 0;
  FILE *in, *out;
  char tmpname[600], line[1024];

  if (cfg_bookmarks_from_cfg == 0) {
    return 0;
  }
  for (i = 0; i < cfg_numbookmarks; i++) {
    if (cfg_bookmark_host[i] && !cfg_bookmarkfile_has(cfg_bookmark_host[i], cfg_bookmark_port[i])) {
      cfg_append_bookmark(cfg_bookmark_alias[i] ? cfg_bookmark_alias[i] : cfg_bookmark_host[i],
                          cfg_bookmark_host[i], cfg_bookmark_port[i], cfg_bookmark_termmode[i] == 1);
      moved++;
    }
    free(cfg_bookmark_alias[i]);
    free(cfg_bookmark_host[i]);
    cfg_bookmark_alias[i] = NULL;
    cfg_bookmark_host[i] = NULL;
  }
  cfg_numbookmarks = 0;
  cfg_bookmarks_from_cfg = 0;

  /* strip the lines from the user config */
  if (userconfig && (in = fopen(userconfig, "r")) != NULL) {
    snprintf(tmpname, sizeof(tmpname), "%s.tmp", userconfig);
    if ((out = fopen(tmpname, "w")) != NULL) {
      int ok = 1;
      cfg_copy_mode(userconfig, out);
      while (fgets(line, sizeof(line), in)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "bookmark", 8) == 0 && (p[8] == ' ' || p[8] == '=' || p[8] == '\t')) continue;
        if (fputs(line, out) == EOF) ok = 0;
      }
      if (fclose(out) != 0) ok = 0;
      fclose(in);
      if (ok) {
        if (file_replace(tmpname, userconfig) != 0) remove(tmpname);
      } else {
        remove(tmpname);
      }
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

static char notes_path[512];
static int notes_path_inited = 0;

static void cfg_notes_path(void) {
  if (!notes_path_inited) {
#ifdef WINDOWS
    cfg_user_file(notes_path, sizeof(notes_path), "cgterm-notes.cfg");
#else
    cfg_user_file(notes_path, sizeof(notes_path), "cgterm-notes");
#endif
    notes_path_inited = 1;
  }
}

/* Read note for a given host:port. Returns static buffer or "" if none.
 * Note lines are stored with one leading space (see cfg_set_bookmark_note)
 * so a note line that itself starts with '[' is not read as a section
 * header; the space is stripped here (old files without it still load). */
static char note_buf[2048];

const char *cfg_get_bookmark_note(const char *host, int port) {
  FILE *f;
  char key[256], line[2048];
  int found = 0;

  cfg_notes_path();
  note_buf[0] = 0;

  snprintf(key, sizeof(key), "[%s:%d]", host, port);

  if ((f = fopen(notes_path, "r")) == NULL) return note_buf;
  cfg_make_private(f);   /* tighten a notes file written by an older version */

  while (fgets(line, sizeof(line), f)) {
    /* Strip trailing newline */
    int len = strlen(line);
    const char *text = line;
    while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;

    /* A section header is "[host:port]"; require the closing ']' so a note
     * line beginning with '[' (from a pre-fix file) is not misread. */
    if (line[0] == '[' && len > 0 && line[len-1] == ']') {
      if (found) break;  /* hit next section, done */
      if (strcmp(line, key) == 0) found = 1;
    } else if (found) {
      if (text[0] == ' ') text++;
      if (strlen(note_buf) + strlen(text) + 2 < sizeof(note_buf)) {
        if (note_buf[0]) strcat(note_buf, "\n");
        strcat(note_buf, text);
      }
    }
  }
  fclose(f);
  return note_buf;
}


const char *cfg_get_bookmark_login(const char *host, int port) {
  static char login_buf[1024];
  const char *note = cfg_get_bookmark_note(host, port);
  const char *p = note;

  login_buf[0] = 0;
  while (p && *p) {
    const char *eol = strchr(p, '\n');
    size_t len = eol ? (size_t)(eol - p) : strlen(p);
    if ((len > 6 && strncmp(p, "login=", 6) == 0) || (len > 6 && strncmp(p, "login:", 6) == 0)) {
      size_t n = len - 6;
      if (n >= sizeof(login_buf)) n = sizeof(login_buf) - 1;
      memcpy(login_buf, p + 6, n);
      login_buf[n] = 0;
      break;
    }
    p = eol ? eol + 1 : NULL;
  }
  return login_buf;
}


/* Receive-speed limit. cfg_recvdelay is stored as milliseconds per character
 * (one byte is pulled off the socket at most that often), but boards these days
 * fly by far too fast to read, so the Options panel presents it as an old-modem
 * baud rate instead (GitHub issue #3). 10 bits/byte (8N1) -> ms/char = 10000/baud. */
const char *cfg_recvspeed_label(int ms) {
  if (ms <= 0)  return "unlimited";
  if (ms <= 1)  return "9600 baud";
  if (ms <= 4)  return "2400 baud";
  if (ms <= 8)  return "1200 baud";
  if (ms <= 33) return "300 baud";
  return "slow";
}

/* Next value when the user presses [R]: unlimited -> 2400 -> 1200 -> 300 ->
 * 9600 -> unlimited. Any off-preset value drops back to unlimited. */
int cfg_recvspeed_next(int ms) {
  switch (ms) {
    case 0:  return 4;    /* unlimited -> 2400 baud */
    case 4:  return 8;    /* 2400 -> 1200 */
    case 8:  return 33;   /* 1200 -> 300 */
    case 33: return 1;    /* 300 -> 9600 */
    case 1:  return 0;    /* 9600 -> unlimited */
    default: return 0;
  }
}


/* Save/overwrite note for a given host:port */
void cfg_set_bookmark_note(const char *host, int port, const char *note) {
  FILE *f, *tmp;
  char key[256], line[2048];   /* as long as the reader's: a login script is one long line */
  char tmppath[520];
  int skipping = 0;
  int line_start = 1;   /* this piece begins a physical line */
  int ends_nl = 1;

  cfg_notes_path();
  snprintf(key, sizeof(key), "[%s:%d]", host, port);
  snprintf(tmppath, sizeof(tmppath), "%s.tmp", notes_path);

  tmp = fopen(tmppath, "w");
  cfg_make_private(tmp);   /* login= lines are credentials */
  if (!tmp) return;

  /* Copy existing notes, skipping the one we're replacing */
  f = fopen(notes_path, "r");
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
    fclose(f);
  }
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

  if (ferror(tmp) || fclose(tmp) != 0) {
    /* disk full / I/O error: keep the original notes file untouched rather
     * than renaming a truncated temp over it (losing every note). */
    remove(tmppath);
    return;
  }
  if (file_replace(tmppath, notes_path) != 0) {
    remove(tmppath);   /* the old notes file is still in place */
  }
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
        char tmpname[530];
        FILE *out;
        snprintf(tmpname, sizeof(tmpname), "%.*s.tmp", (int)sizeof(tmpname) - 5, fname);
        if (start != NULL && (out = fopen(tmpname, "wb")) != NULL) {
          size_t keep = got - (size_t)(start + 1 - buf);
          cfg_make_private(out);
          int wrote = (fwrite(start + 1, 1, keep, out) == keep);
          if (fclose(out) == 0 && wrote) {
            fclose(in);
            in = NULL;
            if (file_replace(tmpname, fname) != 0) remove(tmpname);
          } else {
            remove(tmpname);
          }
        }
      }
      if (in != NULL) fclose(in);
      free(buf);
    }
  }

  if (tm_info && (hf = fopen(fname, "a")) != NULL) {
    cfg_make_private(hf);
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
    CfgHistoryEntry *e = &all[n % cap];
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
      if (hl >= sizeof(e->host)) hl = sizeof(e->host) - 1;
      memcpy(e->host, sep, hl);
      e->host[hl] = 0;
    }
    e->port = (int)strtol(colon + 1, NULL, 10);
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
