/* POSIX integration check. Keep the desktop keyring environment intact and
 * point only CGTerm's profile at a fresh directory. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "config.h"

void gfx_setfont(int f) { (void)f; }

int main(void) {
  char dir[] = "/tmp/cgt-vault-XXXXXX";
  char path[640], data[LOGIN_SIZE];
  char endpoint[] = "tls://native-check.invalid";
  cfg_signal_profile = 1;
  cfg_userdir = mkdtemp(dir);
  assert(cfg_userdir && !cfg_numbookmarks);
  cfg_user_file(path, sizeof path, "cgterm-notes");
  cfg_bookmark_host[0] = endpoint;
  cfg_bookmark_port[0] = 992;
  cfg_numbookmarks = 1;
  FILE *fp = fopen(path, "wx");
  assert(fp);
  fputs("[tls://native-check.invalid:992]\n Sample note\n login=w:Name;s:fixture;cr\n", fp);
  assert(!fclose(fp));
  assert(cfg_migrate_logins());
  assert(cfg_load_login(endpoint, 992, data) && !strcmp(data, "w:Name;s:fixture;cr"));
  assert(!cfg_load_login(endpoint + 6, 992, data) && !data[0]);
  fp = fopen(path, "r");
  assert(fp);
  data[fread(data, 1, sizeof data - 1, fp)] = 0;
  fclose(fp);
  assert(strstr(data, "login-ref=") && !strstr(data, "fixture"));
  assert(cfg_store_login(endpoint, 992, "s:replacement;cr"));
  assert(cfg_load_login(endpoint, 992, data) && !strcmp(data, "s:replacement;cr"));
  assert(cfg_forget_login(endpoint, 992));
  assert(!strcmp(cfg_get_bookmark_note(endpoint, 992), "Sample note"));
  assert(!cfg_load_login(endpoint, 992, data));
  assert(!remove(path) && !rmdir(dir));
  puts("OS vault migration, redaction, endpoint match, replacement, deletion and notes passed");
  return 0;
}
