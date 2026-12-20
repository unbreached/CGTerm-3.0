#include <stdio.h>
#include "paths.h"
#include "profiles.h"
extern char *cfg_prefix;
extern char *cfg_homedir;

extern int cfg_read;

extern char *cfg_host;
extern unsigned int cfg_port;
extern char *cfg_keyboard;
extern int cfg_zoom;
extern char *cfg_logfile;
extern int cfg_fullscreen;
extern int cfg_localecho;
extern int cfg_senddelay;
extern int cfg_recvdelay;
extern char cfg_vice[512];
extern char cfg_ultimate[22];
extern int cfg_reconnect;
extern unsigned int cfg_nextreconnect;
extern int cfg_columns;
extern int cfg_rows;
#define MAX_BOOKMARKS 512
#define BOOKMARK_LIMIT (cfg_signal_profile ? MAX_BOOKMARKS : 40)
extern int cfg_numbookmarks;
extern int cfg_sound;
extern char *cfg_bookmark_alias[];
extern char *cfg_bookmark_host[];
extern int cfg_bookmark_port[];
extern char cfg_xferdir[];
extern char cfg_dldir[];
extern char cfg_seqdir[];
extern char cfg_screendir[];
extern int cfg_editmode;
extern int cfg_debugmode;
extern int cfg_splash;
extern int cfg_modem;
extern int cfg_splashfont;
extern int cfg_menufont;
extern int cfg_mono_ui;
extern char cfg_board_tab[16];
extern int cfg_gallery, cfg_theme, cfg_recovery;
#define SIGNAL_THEME_COUNT 5
extern char cfg_bookmarkfile[256];
extern int cfg_termmode;
extern int cfg_bookmark_termmode[];
extern unsigned char cfg_favorite[MAX_BOOKMARKS];
extern char cfg_connect_name[];
extern int cfg_signal_profile;
extern int cfg_language;
extern int cfg_charset;  /* 0=standard, 1=swedish, 2=german */
extern int cfg_case;
extern char cfg_warning[160];   /* first config problem, "" if none */
extern int cfg_warnings;
extern int cfg_statusline;    /* show the status row under the terminal */
extern int cfg_autozmodem;    /* start a ZMODEM receive when the board sends ZRQINIT */
extern int cfg_lastprotocol;  /* Protocol enum value preselected in the transfer menu */
extern int cfg_lastdirection; /* Direction enum value preselected in the transfer menu */
extern int cfg_musicvolume;   /* 0-128 */
extern int cfg_transferlog;   /* append a line per transfer to the transfer log */
extern char *cfg_userdir;     /* per-user data directory (Windows: %APPDATA%\CGTerm) */


int cfg_init(char *argv0);
int cfg_file_exists(char *filename);
signed int cfg_readconfig(char *configfile);
void cfg_sethost(char *h);
int cfg_parse_port(const char *text);
int cfg_find_bookmark(const char *host, int port);
int cfg_new_file(const char *path, const void *bytes, size_t size);
int cfg_replace_binary(const char *path, const char *header, const void *bytes, size_t size);
#ifdef WINDOWS
FILE *cfg_windows_file(const char *path, int append);
#endif
FILE *cfg_private_read(const char *path);
FILE *cfg_private_append(const char *path);
int cfg_change_dir(char *dirbuffer, const char *newdir);
void cfg_writeconfig(char **data, char *configfile);
int cfg_disable_splash(void);   /* 0 when the setting could not be written */
int cfg_save_setting(const char *key, const char *value);
void cfg_debug(const char *s);
int addhost(int num, char *alias, char *hostname, int port);
void cfg_load_bookmarks(void);
int cfg_write_bookmarks(void);
int cfg_board_forgets_login(int index, const char *host, int port);
int cfg_update_board(int index, const char *name, const char *host, int port, int ansi, int confirmed);
void cfg_save_bookmark(char *alias, char *host, int port);
int cfg_append_bookmark(const char *alias, const char *host, int port, int ansi);
int cfg_migrate_bookmarks(const char *userconfig);
extern int cfg_skip_cfg_bookmarks;
void cfg_resolve_bookmarkfile(char *resolved, size_t size);
void cfg_log_connection(const char *host, int port);
const char *cfg_get_bookmark_note(const char *host, int port);
int cfg_set_bookmark_note(const char *host, int port, const char *note);
#include "vault.h"
#define LOGIN_ERROR -1
#define LOGIN_NONE 0
#define LOGIN_SAVED 1
#define LOGIN_LEGACY 2
#define LOGIN_HELD 3
int cfg_login_state(const char *host, int port);
int cfg_load_login(const char *host, int port, char *out);
int cfg_store_login(const char *host, int port, const char *script);
int cfg_forget_login(const char *host, int port);
int cfg_migrate_login(const char *host, int port);
int cfg_migrate_logins(void);
int cfg_valid_host(const char *hostname);
/* Receive-speed limit, presented as a baud rate (issue #3) */
const char *cfg_recvspeed_label(int ms);
int cfg_recvspeed_next(int ms);
/* Text macros, sent on Meta+0..9 (issue #8) */
extern char cfg_macros[10][256];
/* 0 = crisp integer zoom, 1 = stretch to fill the window (issue #1) */
extern int cfg_smoothscale;

/* Per-user data file: Unix "$HOME/.<name>", Windows "%APPDATA%\CGTerm\<name>". */
void cfg_user_file(char *out, size_t size, const char *name);
char *cfg_user_path(char *out, size_t size, const char *name);   /* same, returns out */

typedef struct cfg_history_entry {
  char when[20];
  char host[256];
  int port;
} CfgHistoryEntry;
/* Newest-first list of distinct host:port from the connection history. */
int cfg_read_history(CfgHistoryEntry *entries, int max);
