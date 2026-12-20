#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "login.h"
#include "config.h"
#include "clipboard.h"
#include "timer.h"

#define LOGIN_WAIT_TIMEOUT 30000

static char script[LOGIN_SIZE];
static const char *step;       /* next unparsed step, NULL when idle */
static char wait_text[256];    /* w: target, "" when not waiting */
static int wait_len;
static char ring[256];         /* last received bytes, ASCII-normalised */
static int ring_len;
static unsigned int deadline;  /* w: / p: expiry */
static int pausing;

/* PETSCII -> ASCII letters so "w:Password" matches whatever case the board
 * uses: 0x41-0x5A is lower case on a C64, 0xC1-0xDA upper case. Everything
 * is folded to lower case for the comparison. */
static char normalise(int c) {
  c &= 0xFF;
  if (c >= 0xC1 && c <= 0xDA) c -= 0x80;
  if (c >= 'A' && c <= 'Z') c += 32;
  return (char)c;
}

static void run_next_step(void);

/* Find wait_text anywhere in the ring (the prompt may have arrived during an
 * earlier step, followed by a space or a cursor code). On a hit the ring is
 * cut after the match so the same prompt cannot satisfy a later step. */
static int ring_has_wait_text(void) {
  int i;
  if (wait_len == 0 || ring_len < wait_len) return 0;
  for (i = 0; i + wait_len <= ring_len; i++) {
    if (memcmp(ring + i, wait_text, wait_len) == 0) {
      int keep = ring_len - (i + wait_len);
      memmove(ring, ring + i + wait_len, keep);
      ring_len = keep;
      return 1;
    }
  }
  return 0;
}

void login_abort(void) {
  if (step) clipboard_paste_clear();
  step = NULL;
  secret_clear(script, sizeof script);
  secret_clear(wait_text, sizeof wait_text);
  secret_clear(ring, sizeof ring);
  ring_len = 0;
  wait_len = 0;
  pausing = 0;
}

int login_active(void) {
  return step != NULL;
}

void login_start(const char *host, int port) {
  login_abort();
  /* History survives bookmark deletion. A remaining note alone must never
   * authorize the transmission of saved credentials. */
  if (cfg_find_bookmark(host, port) < 0) return;
  if (cfg_login_state(host, port) != LOGIN_SAVED || !ui_allow_login()) return;
  if (!cfg_load_login(host, port, script)) {
    login_abort();
    ui_login_warning();
    return;
  }
  step = script;
  ring_len = 0;
  printf("Login script started for %s:%d\n", host, port);
  run_next_step();
}

/* Parse and start the next step. Send steps are queued and the script
 * waits for the paste queue to drain before continuing. */
static void parse_step(char *tok) {
  const char *end;
  size_t len;

  while (step) {
    while (*step == ';' || *step == ' ') step++;
    if (!*step) {
      login_abort();
      printf("Login script finished\n");
      return;
    }
    /* Steps are separated by ';'. "\;" is a literal semicolon, so a
     * password containing one is no longer cut in two. */
    len = 0;
    end = step;
    while (*end && *end != ';') {
      if (end[0] == '\\' && end[1] == ';') end++;
      if (len < LOGIN_SIZE - 1) tok[len++] = *end;
      end++;
    }
    tok[len] = 0;
    step = *end ? end + 1 : end;

    if (strncmp(tok, "w:", 2) == 0) {
      const char *t = tok + 2;
      size_t i;
      wait_len = 0;
      for (i = 0; t[i] && wait_len < (int)sizeof(wait_text) - 1; i++) {
        char n = normalise((unsigned char)t[i]);
        if (n >= 0x20 && n <= 0x7e) wait_text[wait_len++] = n;   /* match the filtered stream */
      }
      wait_text[wait_len] = 0;
      if (wait_len == 0) continue;
      deadline = timer_get_ticks() + LOGIN_WAIT_TIMEOUT;
      /* the text may already be on screen from before this step started */
      if (ring_has_wait_text()) {
        wait_text[0] = 0;
        wait_len = 0;
        continue;
      }
      return;
    } else if (strncmp(tok, "s:", 2) == 0) {
      clipboard_queue_text(tok + 2);
      return;                     /* resume when the queue has drained */
    } else if (strcmp(tok, "cr") == 0) {
      clipboard_queue_text("\r");
      return;
    } else if (strncmp(tok, "p:", 2) == 0) {
      long ms = strtol(tok + 2, NULL, 10);
      if (ms < 0) ms = 0;
      if (ms > 60000) ms = 60000;   /* clamp a bad/hostile pause value to 60s */
      deadline = timer_get_ticks() + (unsigned int)ms;
      pausing = 1;
      return;
    } else {
      /* Do not log any part of a malformed credential. */
      printf("Login script: unknown step - aborted\n");
      login_abort();
      return;
    }
  }
}

static void run_next_step(void) {
  char tok[LOGIN_SIZE];
  parse_step(tok);
  secret_clear(tok, sizeof tok);
}

int login_tick(int c) {
  if (!step && !wait_len && !pausing) {
    return 0;
  }
  if (c >= 0) {
    char n = normalise(c);
    /* Keep only visible text in the match buffer. Boards (C*Base especially)
     * sprinkle colour, reverse, cursor and case codes through their prompts;
     * if those bytes stayed in the ring they would split a word and a plain
     * "w:password" could never match. Dropping them lets the expect string be
     * just the letters you see on screen (GitHub issue #2). */
    if (n >= 0x20 && n <= 0x7e) {
      if (ring_len < (int)sizeof(ring)) {
        ring[ring_len++] = n;
      } else {
        memmove(ring, ring + 1, sizeof(ring) - 1);
        ring[sizeof(ring) - 1] = n;
      }
    }
  }

  if (wait_len) {
    if (ring_has_wait_text()) {
      wait_text[0] = 0;
      wait_len = 0;
      run_next_step();
    } else if ((int)(timer_get_ticks() - deadline) >= 0) {
      printf("Login script: timed out waiting for prompt\n");
      login_abort();
    }
    return 1;
  }
  if (pausing) {
    if ((int)(timer_get_ticks() - deadline) >= 0) {
      pausing = 0;
      run_next_step();
    }
    return 1;
  }
  if (!clipboard_paste_pending()) {
    run_next_step();           /* previous send step has drained */
  }
  return step != NULL || wait_len || pausing;
}
