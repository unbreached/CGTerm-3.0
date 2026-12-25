#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef WINDOWS
#include "getopt_win.h"
#else
#include <unistd.h>
#endif
#include "SDL.h"
#include "kernal.h"
#include "gfx.h"
#include "keyboard.h"
#include "net.h"
#include "config.h"
#include "paths.h"
#include "timer.h"
#include "sound.h"
#include "crc.h"
#include "menu.h"
#include "modem.h"
#include "music.h"
#include "xfer.h"
#include "ansi.h"
#include "ui.h"
#include "session.h"
#include "login.h"
#include "macro.h"
#include "clipboard.h"
#include "orbit.h"
#include "board_tabs.h"
#include "releases.h"


#include "version.h"

int sendcrlf = 0;
static int was_connected = 0;
unsigned int lastsend = 0;
/* Ten serial bits per character. Carry fractional bytes between ticks
 * and cap catch-up after a menu, a paused connection or an idle line. */
static int paced_receive(void) {
  static unsigned last, credit;
  static int previous;
  unsigned now = timer_get_ticks();
  int delay = cfg_recvdelay;
  if (!delay) { previous = 0; return net_receive(); }
  unsigned baud = delay == 1 ? 9600 : delay == 4 ? 2400 : delay == 8 ? 1200 :
                  delay == 33 ? 300 : delay > 10000 ? (unsigned)delay : 10000u / delay;
  if (previous != delay) { last = now; credit = 10000; previous = delay; }
  unsigned elapsed = now - last;
  last = now;
  credit += (elapsed > 32 ? 32 : elapsed) * baud;
  if (credit < 10000) return -1;
  int byte = net_receive();
  if (byte < 0) credit = 0;
  else credit -= 10000;
  return byte;
}
unsigned int lastvbl = 0;
/* Seeded into the bookmark file on first run (never into the config, so
 * the user can delete them). */
static const char *default_bookmarks[] = {
  "FRoZEN FLoPPY BBS, bbs.retrohack.se, 64128",
  "OPTiCAL iLLUSiON, oi.ath.cx, 64128",
  "ANTiDOTE, antidote.triad.se, 64128",
  "Boar's Head Tavern, byob.hopto.org, 64128",
  "Dark Endless, darkendlessbbs.hopto.org, 6510",
  "Dead Zone, dzbbs.hopto.org, 64128",
  "Fria Bad BBS, friabad.hopto.org, 64128",
  "The Hidden, the-hidden.hopto.org, 64128",
  "Rapid Fire BBS, rapidfire.hopto.org, 64128",
  "Raveolution, raveolution.hopto.org, 64128",
  "The Valley, valley64.com, 6400",
  NULL
};

static const struct {const char *name,*host,*software;int port,profile;} signal_boards[]={
  {"Altar of Wares","altarofwaresbbs.hopto.org","C-Base",6464,C64_ROM},
  {"Cottonwood","cottonwoodbbs.dyndns.org","Color 64",6502,C64_ROM},
  {"13th Floor","13th.hoyvision.com","Image BBS",6400,C64_ROM},
  {"DarkForce!","darkforce-bbs.dyndns.org","Atari ST",1040,ATARI_ST},
  {"Star Fleet HQ","bbs.sfhqbbs.org","Atari ST",5983,ATARI_ST},
  {"Sanctuary / Fairlight","sanctuary.zapto.org","",1541,AMIGA_PLUS},
  {"Fastline","fastline.nu","",1541,AMIGA_PLUS},
  {"Digital Highway","digitalhighway.com.se","",1084,AMIGA_PLUS},
  {"Northern Palace","thenorthernpalace.com","",2020,AMIGA_PLUS},
  {"Phantasm","phantasm.bbs.io","",4489,AMIGA_PLUS}
};

char *default_cgterm_cfg[] = {
  "#keyboard = ",
  "#zoom = 2",
  "#fullscreen = no",
  "columns = 40",
  "#localecho = no",
  "#senddelay = 5",
  "#receivedelay = 0",
  "#reconnect = 0",
  "#logfile = ",
  "#host = ",
  "#port = ",
  "#sound = yes",
  "#debug = no",
  "#xferdir = ",
  "#debug = no",
  NULL
};


/* One line from the client itself (not from the board), in a colour.
 * In PETSCII mode it goes through the KERNAL print routine; in ANSI mode
 * that routine would draw letters as CP437 symbols and change the colour
 * behind the ANSI parser's back, so the line is sent through the parser
 * as plain text with SGR codes instead.
 *   colour: 0 = error (light red), 1 = notice (yellow) */
static void term_msg(int colour, const char *text) {
  const char *p;
  if (cfg_termmode == 1) {
    for (p = colour ? "\033[1;33m" : "\033[1;31m"; *p; p++) ansi_out((unsigned char)*p);
    for (p = text; *p; p++) ansi_out((unsigned char)*p);
    for (p = "\033[0m\r\n"; *p; p++) ansi_out((unsigned char)*p);
  } else {
    ffd2(colour ? 0x9e : 0x96);
    print_ascii((const unsigned char *)text);
    ffd2(0x05);
    ffd2(0x0d);
  }
}

void print_net_status(int code, char *message) {
  if (code == 2) {
    term_msg(0, message);
  }
}


void usage(void) {
    puts("cgterm [-4|-8] [-d delay] [-f] [-k keyboard.kbd] [-o logfile] [-r seconds]");
    puts("       [-s] [-z zoom] [-b(debug)] [-l (local echo on)] [-V (version)]");
    puts("       [host [port]]");
}


/* kbd_getkey() flags bytes coming from a "Load SEQ file" with +256: they are
 * meant to be displayed locally, never sent to the BBS. Storing the result in
 * an unsigned char dropped the flag and blasted the file to the board. */
static unsigned char main_getkey(void) {
  int kk = kbd_getkey();

  if (kk > 255) {
    ffd2((unsigned char)(kk - 256));
    return 0;
  }
  return (unsigned char)kk;
}

/* A connection started or ended: drop whatever was still queued for the
 * old peer. Without this the tail of a paste or of an auto-login "s:" step
 * (a password) was sent to the next board that answered, including an
 * automatic redial. */
static void session_reset(void) {
  session_reset_sentinel();
  if (orbit_enabled) orbit_connection_reset();
  macro_play = 0;
  clipboard_paste_clear();
  login_abort();
  ui_autostart_reset();
}

/* Signal opens with the animated ANSI logo, as classic CGTerm does. A key
 * or a click moves on to the desktop, and so do six seconds without one.
 * Skipped for the rendered preview that the package tests ask for. */
static void signal_boot_art(void) {
  const char *preview = getenv("CGTERM_ORBIT_PREVIEW");
  Uint32 start;
  int done = 0;
  if ((preview && *preview) || !gfx_show_startup_art()) return;
  start = timer_get_ticks();
  while (!done && timer_get_ticks() - start < 6000) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN || ev.type == SDL_MOUSEBUTTONDOWN) done = 1;
    }
    gfx_vbl();
    timer_delay(20);
  }
  gfx_stop_startup_art();
}

int main(int argc, char *argv[]) {
  int c = 0;
  unsigned char k;
  int opt;
  char fname[1024];
    
#ifdef CGTERM_ORBIT
  /* The preview owns a separate profile. No automatic import of scripts,
   * captures or a startup host from an existing CGTerm installation. */
  cfg_signal_profile = 1;
  /* Set defaults before parsing so users can override them. */
  cfg_splash = 0;
  cfg_zoom = 3;
#endif
  if (cfg_init(argv[0])) {
    fputs("Unable to initialize the CGTerm user profile.\n", stderr);
    return 1;
  }

  /* System-wide config first (if any: /etc/cgterm.cfg, or cgterm.cfg next
   * to the executable), then the per-user file on top. Reading only one of
   * them meant the first saved user setting hid every bookmark and default
   * from the system file for good. */
#ifdef WINDOWS
  snprintf(fname, sizeof(fname), "%s\\cgterm.cfg", path_system_config_dir());
#else
  snprintf(fname, sizeof(fname), "%s/cgterm.cfg", path_system_config_dir());
#endif
  {
    /* bookmarks in a system-wide config only seed a first run */
    char bmfile[512];
    cfg_resolve_bookmarkfile(bmfile, sizeof(bmfile));
    cfg_skip_cfg_bookmarks = cfg_file_exists(bmfile);
  }
  /* A shared config may contain an auto-dial host. Signal only inherits
   * system settings when the user explicitly requests them. */
  const char *shared = getenv("CGTERM_SIGNAL_SYSTEM_CONFIG");
  if ((!cfg_signal_profile || (shared && !strcmp(shared, "1"))) &&
      cfg_file_exists(fname) && cfg_readconfig(fname) < 0) {
    return(1);
  }
  cfg_skip_cfg_bookmarks = 0;
#ifdef WINDOWS
  cfg_user_file(fname, sizeof(fname), "cgterm.cfg");
#else
  cfg_user_file(fname, sizeof(fname), "cgtermrc");
#endif
  if (cfg_file_exists(fname)) {
    if (cfg_readconfig(fname) < 0) {
      return(1);
    }
  }
  if (cfg_read == 0) {
    cfg_writeconfig(default_cgterm_cfg, fname);
    cfg_readconfig(fname);
  }

  /* bookmarks live in the bookmark file only (see cfg_migrate_bookmarks) */
  cfg_migrate_bookmarks(fname);
  {
    char bmfile[512];
    cfg_resolve_bookmarkfile(bmfile, sizeof(bmfile));
    if (!cfg_file_exists(bmfile)) {
      int i;
      for (i = 0; default_bookmarks[i]; i++) {
        char alias[128], host[256];
        int port;
        if (sscanf(default_bookmarks[i], "%127[^,], %255[^,], %d", alias, host, &port) == 3) {
          cfg_append_bookmark(alias, host, port, 0);
        }
      }
      if (cfg_signal_profile) {
        for (size_t j=0;j<sizeof signal_boards/sizeof *signal_boards;++j) {
          const char *host=signal_boards[j].host;
          int port=signal_boards[j].port;
          if (cfg_append_bookmark(signal_boards[j].name,host,port,signal_boards[j].profile)
              && *signal_boards[j].software && !*cfg_get_bookmark_note(host,port) && cfg_login_state(host,port)==LOGIN_NONE)
            cfg_set_bookmark_note(host,port,signal_boards[j].software);
        }
      }
    }
  }
  cfg_load_bookmarks();

  while ((opt = getopt(argc, argv, "r:d:z:k:o:fs48lbV")) != -1) {
      
    switch (opt) {

    case '4':
      cfg_columns = 40;
      break;

    case '8':
      cfg_columns = 80;
      break;

    case 'd':
      cfg_senddelay = strtol(optarg, (char **)NULL, 10);
      if (cfg_senddelay < 0 || cfg_senddelay > 10000) {
	usage();
	return(13);
      }
      break;

    case 'f':
      cfg_fullscreen = 1;
      break;

    case 'k':
      cfg_keyboard = optarg;
      break;

    case 'o':
      cfg_logfile = optarg;
      break;

    case 'r':
      cfg_reconnect = strtol(optarg, (char **)NULL, 10);
      if (cfg_reconnect < 1 || cfg_reconnect > 10000) {
	usage();
	return(12);
      }
      break;

    case 's':
      cfg_sound = 0;
      break;

    case 'z':
      cfg_zoom = strtol(optarg, (char **)NULL, 10);
      if (cfg_zoom < 1 || cfg_zoom > 8) {   /* same bounds as the config file */
	usage();
	return(11);
      }
      break;

    case 'b':
            cfg_debugmode = 1;
            break;

    case 'V':
            puts("CGTerm " CGTERM_VERSION_LABEL " - Genesis Project C64 Scene Edition");
            return(0);
            
    case 'l':
            cfg_localecho = 1;
            break;
            
    case '?':
      usage();
      return(100);
    default:
      usage();
      return(100);

    }
  }
  argc -= optind;
  argv += optind;

  if (crc_init()) {
    return(14);
  }
#ifdef CGTERM_ORBIT
  orbit_enabled = 1;
  orbit_init();
#endif
  gfx_status_enable(cfg_statusline);
  if (gfx_init(cfg_fullscreen, orbit_enabled ? "CGTerm Signal" : "CGTerm")) {
      printf("Killing because of GFX");
      return(15);
  }
  if (kbd_init(cfg_keyboard)) {
    return(16);
  }
  if (kernal_init()) {
    return(17);
  }
  if (cfg_termmode == 1) {
    /* termmode = ansi in the config: set up the CP437 font, 80 columns and
     * the colour tables now; enter_ansi_mode() only ran from the menu. */
    gfx_set_columns(80);
    cfg_display = DOS_ANSI;
    ansi_init();
  }
  if (cfg_sound && !music_init_terminal(cfg_musicvolume))
    printf("Sound init failed, sound disabled\n");

  /* Splash screen — covers entire CGTerm window */
  if (cfg_splash) {
    int splash_frame = 0;
    int splash_done = 0;
    int splash_save_failed = 0;
    SDL_Event splash_event;

    /* Black out the PETSCII screen behind the overlay */
    gfx_bgcolor(0);
    ffd2(147);  /* clear screen */
    gfx_cursor_show(0);  /* hide blinking cursor */

    /* Play splash music */
    {
      path_build_asset(fname, sizeof(fname), "cgterm.xm");
      music_play(fname);
    }

    menu_show();
    while (!splash_done) {
      while (SDL_PollEvent(&splash_event)) {
        switch (splash_event.type) {
        case SDL_QUIT:
          exit(0);
          break;
        case SDL_KEYDOWN:
          if (splash_event.key.keysym.sym == SDLK_ESCAPE) {
            splash_done = 1;
          } else if (splash_event.key.keysym.sym == SDLK_x) {
            if (!cfg_disable_splash()) {
              /* 3.0 failed here silently when the config folder was not
               * writable (Program Files) and the intro came back forever */
              printf("Could not save splash = no to the config file\n");
              splash_save_failed = 1;
            }
            splash_done = 1;
          }
          break;
        }
      }
      menu_draw_splash_frame(splash_frame, cfg_dldir, cfg_xferdir);
      gfx_vbl();
      timer_delay(20);
      splash_frame++;
    }
    music_stop();
    menu_hide();
    menu_cls();
    gfx_setcursxy(0, 0);
    ffd2(147);  /* clear screen for normal use */
    if (splash_save_failed) {
      term_msg(0, "Could not save settings - config folder not writable");
    }
  }

  /* Show startup background:
   * PETSCII: background.seq → background_40.bmp → built-in banner
   * ANSI:    background.ans → background_80.bmp → black */
  if (!orbit_enabled) gfx_show_startup_bg();
  else {
    gfx_bgcolor(0);
    ffd2(147);
    gfx_cursor_show(1);
    SDL_ShowCursor(SDL_ENABLE);
  }

  if (argc == 0) {

    if (!cfg_host) {
      if (cfg_columns == 80) {
	print("                    ");
      }
      /* print("           \x96pRESS\x9e eSC\x96 FOR MENU\x05\x0d\x0d"); */
    }

  } else if (argc == 1 || argc == 2) {

    /* Let the resolver decide what is valid — the old strchr('.') check
     * rejected legitimate single-label names (localhost, /etc/hosts aliases,
     * SSH/stunnel tunnels) and was inconsistent with the connect dialog. */
    cfg_host = argv[0];
    if (argc == 2) {
      int p = cfg_parse_port(argv[1]);
      if (p <= 0 || p > 65535) {
        printf("Invalid port: %s\n", argv[1]);
        return(1);
      }
      cfg_port = (int)p;
    }

  } else {

    usage();
    return(1);

  }

  if (cfg_host && *cfg_host) {
    if (modem_connect(cfg_host, cfg_port, &print_net_status)) {
      term_msg(0, "Connect failed.");
      gfx_vbl();
    }
    cfg_nextreconnect = timer_get_ticks() + cfg_reconnect * 1000;
  }


  if (cfg_logfile) {
    if (!session_capture_open(cfg_logfile)) {
      /* not fatal: an unmounted volume in "logfile =" must not keep the
       * program from starting, with the reason only on an invisible stdout */
      cfg_logfile = NULL;
      menu_draw_message_timed("Could not open the capture file (logfile). Not capturing.", 4000);
    }
  }
  atexit(session_capture_close);
  net_session_reset_hook = session_reset;

  /* Bad config lines are skipped, not fatal; say so on screen, since stdout
   * is invisible when started from Finder or Explorer. */
  if (cfg_warnings > 0) {
    char msg[64];
    snprintf(msg, sizeof(msg), "Config: %d bad line%s ignored, check the config file",
             cfg_warnings, cfg_warnings == 1 ? "" : "s");
    menu_draw_message_timed(msg, 4000);
  }


  if (cfg_signal_profile && !cfg_migrate_logins())
    menu_draw_message_timed("Legacy login disabled. Check plaintext notes (Auto-login).", 5000);
  if (orbit_enabled) releases_startup();
  if (orbit_enabled && !cfg_host) {
    signal_boot_art();
    orbit_show();
  }

  for (;;) {
    int private_input = 0;
    if (orbit_enabled) orbit_back_tick();

    if (timer_get_ticks() - lastvbl > 20) {
      if (timer_get_ticks() - lastvbl > 40) {
	lastvbl = timer_get_ticks();
      } else {
	lastvbl += 20;
      }
      if (orbit_enabled) {
        releases_tick();
        tabs_poll();
        orbit_radio_tick();
        orbit_first_screen(-1, timer_get_ticks());
      }
      session_status_tick();
      gfx_vbl();
    }
    if (kbd_focus == FOCUS_TERM) {
      if (login_active() && session_capture_active()) session_capture_close();
      login_tick(-1);   /* advance a running auto-login script (timeouts, sends) */
    }

    if (!net_connected() && cfg_host && cfg_reconnect && cfg_nextreconnect) {
      if ((Sint32)(timer_get_ticks() - cfg_nextreconnect) >= 0) {
	if (net_connect(cfg_host, cfg_port, &print_net_status)) {
	  term_msg(0, "Reconnect failed.");
	  gfx_vbl();
	}
	cfg_nextreconnect = timer_get_ticks() + cfg_reconnect * 1000;
      }
    }

    if (cfg_senddelay) {
      if (timer_get_ticks() - lastsend > (unsigned)cfg_senddelay) {
          k = main_getkey();
      } else {
	k = 0;
      }
    } else {
        k = main_getkey();
    }

    /* Drain queued clipboard paste, paced at >= 8ms/byte even when senddelay
     * is 0, so a paste doesn't overrun the BBS. Only while connected and the
     * terminal has focus; bytes flow through the same send path as typing. */
    if (!k && net_connected() && kbd_focus == FOCUS_TERM && clipboard_paste_pending()) {
      unsigned int pace = cfg_senddelay > 8 ? (unsigned int)cfg_senddelay : 8;
      if (timer_get_ticks() - lastsend > pace) {
        int pb = clipboard_paste_byte();
        if (pb > 0) {
          k = cfg_display == ATARI_800 && pb == 13 ? 0x9b : (unsigned char)pb;
          /* Snapshot this before net_send can abort a script on disconnect.
           * Never put scripted credentials on screen or in a capture. */
          private_input = login_active();
        }
      }
    }

    c = -1;
    if (net_connected() && kbd_focus == FOCUS_TERM) {
      /* Only consume network bytes in terminal mode.
       * When any menu/dialog is active, let bytes accumulate in the TCP buffer.
       * Transfer protocols (Punter, etc.) need to read these bytes directly.
       * If we consume them here via ffd2(), protocol handshake data is lost. */
      c = paced_receive();
    }

    /* a failed send (net_write) disconnects without a -2 from net_receive():
     * notice the transition so redial and the login script see the drop */
    if (c != -2 && was_connected && !net_connected()) {
      c = -2;
    }
    was_connected = net_connected();

    if (c == -2) {
      /* no on-screen message: it scrolled full-screen art (the window
       * title already shows the disconnect) */
      login_abort();
      /* -r N / reconnect = N: redial N seconds after ANY drop, not only when
       * the drop happened within N seconds of the last attempt. Hanging up
       * yourself is not a drop: stay offline. */
      if (cfg_reconnect > 0 && !net_user_hangup) {
	cfg_nextreconnect = timer_get_ticks() + cfg_reconnect * 1000;
	term_msg(1, "Redialing...");
      } else {
	cfg_nextreconnect = 0;
      }
      net_user_hangup = 0;
    }

    if (k || c >= 0) {

      if (k) {
	/* typing returns the view to the live screen */
	if (gfx_offset != gfx_maxoffset) gfx_set_offset(gfx_maxoffset);
	net_send(k);
	lastsend = timer_get_ticks();
	if (k == 13 && sendcrlf) {
	  net_send(10);
	}
	if (cfg_localecho && !private_input) {
	  if (cfg_termmode == 1) {
	    ansi_out(k);
	    if (k == 13) ansi_out(10);
	  } else {
	    ffd2(k);
	  }
	  session_capture_byte(k);
	}
      }

      if (c >= 0) {
	if (cfg_autozmodem && session_zmodem_sentinel(c)) {
	  /* the board started a ZMODEM send: answer it without a menu trip */
	  ui_autostart_zmodem();
	  continue;
	}
	if (cfg_termmode == 1) {
	  ansi_out(c);
	} else {
	  ffd2(c);
	}
        if (orbit_enabled) orbit_first_screen(c, timer_get_ticks());
	if (!login_active()) session_capture_byte(c);
	login_tick(c);
      }

    } else {

      timer_delay(4);   /* idle: 250 wakeups/s is plenty, 1000 kept laptops awake */

    }


  }

}
