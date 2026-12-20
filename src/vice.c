/* VICE is launched only from the user's local file browser. No shell,
 * command templates, automatic launch on receipt or strings from the BBS. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL.h>
#include "config.h"
#include "vice.h"
#ifdef WINDOWS
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#ifdef __APPLE__
#include <crt_externs.h>
#else
extern char **environ;
#endif
static pid_t children[8];
#endif

static int file_ok(const char *path) {
  struct stat st;
  return path && path_is_absolute(path) && !strpbrk(path, "\r\n\"") && !stat(path, &st) &&
         S_ISREG(st.st_mode);
}
int vice_valid(const char *program) {
  if (!file_ok(program)) return 0;
  const char *leaf = program;
  for (const char *p = program; *p; ++p)
    if (*p == '/' || *p == '\\') leaf = p + 1;
#ifdef WINDOWS
  return !SDL_strcasecmp(leaf, "x64sc.exe") || !SDL_strcasecmp(leaf, "x64.exe");
#else
  return (!strcmp(leaf, "x64sc") || !strcmp(leaf, "x64")) && !access(program, X_OK);
#endif
}
const char *vice_path(void) {
  static const char *const paths[] = {
#ifdef WINDOWS
      "C:\\Program Files\\VICE\\bin\\x64sc.exe", "C:\\Program Files\\VICE\\x64sc.exe",
      "C:\\Program Files (x86)\\VICE\\x64sc.exe",
#else
      "/opt/homebrew/bin/x64sc", "/usr/local/bin/x64sc", "/usr/bin/x64sc", "/usr/bin/x64",
#endif
      NULL};
  if (*cfg_vice) return cfg_vice;
  for (int i = 0; paths[i]; i++)
    if (vice_valid(paths[i])) return paths[i];
  return "";
}

int vice_format(const char *file) {
  if (!file || !*file || strpbrk(file, "/\\:\r\n\"")) return 0;
  const char *ext = strrchr(file, '.');
  const char *formats[] = {".d64", ".d71", ".d81", ".g64", ".t64", ".tap", ".prg", ".p00", NULL};
  for (int i = 0; ext && formats[i]; ++i)
    if (!SDL_strcasecmp(ext, formats[i])) return 1;
  return 0;
}

void vice_poll(void) {
#ifndef WINDOWS
  for (size_t i = 0; i < sizeof children / sizeof *children; i++)
    if (children[i] > 0) {
      int status;
      pid_t rc = waitpid(children[i], &status, WNOHANG);
      if (rc > 0 || (rc < 0 && errno == ECHILD)) children[i] = 0;
    }
#endif
}

static int launch_media(const char *exe, char *media, int readonly, int sid) {
#ifdef WINDOWS
  STARTUPINFOA startup = {0};
  PROCESS_INFORMATION process = {0};
  startup.cb = sizeof startup;
  char command[2048];
  int n = snprintf(command, sizeof command, "\"%s\" %s\"%s\"", exe,
                   sid ? "" : readonly ? "-attach8ro -autostart " : "-autostart ", media);
  if (n < 0 || n >= (int)sizeof command ||
      !CreateProcessA(exe, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
    return 0;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return 1;
#else
  vice_poll();
  size_t slot = 0;
  while (slot < sizeof children / sizeof *children && children[slot])
    slot++;
  if (slot == sizeof children / sizeof *children) return 0;
  char *args[5] = {(char *)exe};
  int i = 1;
  if (readonly) args[i++] = "-attach8ro";
  if (!sid) args[i++] = "-autostart";
  args[i] = media;
  posix_spawnattr_t attr;
  if (posix_spawnattr_init(&attr)) return 0;
#ifdef __APPLE__
  posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
  char **env = *_NSGetEnviron();
#else
  char **env = environ;
#endif
  pid_t pid;
  posix_spawn_file_actions_t actions;
  int result = posix_spawn_file_actions_init(&actions);
  if (!result) {
#if defined(__GLIBC__) && defined(__linux__)
#if __GLIBC_PREREQ(2, 34)
    result = posix_spawn_file_actions_addclosefrom_np(&actions, 3);
#endif
#endif
    if (!result) result = posix_spawn(&pid, exe, &actions, &attr, args, env);
    posix_spawn_file_actions_destroy(&actions);
  }
  posix_spawnattr_destroy(&attr);
  if (result == 0) children[slot] = pid;
  return !result;
#endif
}

static int launch(char *media, int readonly) {
  const char *exe = vice_path();
  return vice_valid(exe) && launch_media(exe, media, readonly, 0);
}

/* Resolve VSID only next to the configured VICE installation. Never
 * search the current download folder for an executable. */
int vice_start_sid(const char *directory, const char *name) {
  const char *exe = vice_path();
  const char *ext = name ? strrchr(name, '.') : NULL;
  if (!directory || !ext || SDL_strcasecmp(ext, ".sid") ||
      strpbrk(name, "/\\:\r\n\"") || !vice_valid(exe)) return 0;
  char media[1024], player[1024];
  int n = snprintf(media, sizeof media, "%s/%s", directory, name);
  if (n <= 0 || n >= (int)sizeof media || !file_ok(media)) return 0;
  size_t prefix = strlen(exe);
  while (prefix && exe[prefix-1] != '/' && exe[prefix-1] != '\\') --prefix;
  if (!prefix || prefix + 9 > sizeof player) return 0;
  memcpy(player, exe, prefix);
#ifdef WINDOWS
  strcpy(player+prefix, "vsid.exe");
#else
  strcpy(player+prefix, "vsid");
  if (access(player, X_OK)) return 0;
#endif
  return file_ok(player) && launch_media(player, media, 0, 1);
}

int vice_start(const char *directory, const char *name) {
  char media[1024];
  if (!directory || !vice_format(name)) return 0;
  int n = snprintf(media, sizeof media, "%s/%s", directory, name);
  return n > 0 && n < (int)sizeof media && file_ok(media) && launch(media, 0);
}

/* VICE converts lowercase ASCII into uppercase PETSCII. Its autostart
 * syntax supports a disk:program argument. Never substitute a wildcard
 * or fall back to the first program when a name cannot be represented. */
int vice_start_member(const char *image, const unsigned char rawname[16]) {
  char media[1024], program[17];
  if (!rawname || !file_ok(image)) return 0;
  const char *ext = strrchr(image, '.');
  if (!ext ||
      (SDL_strcasecmp(ext, ".d64") && SDL_strcasecmp(ext, ".d71") && SDL_strcasecmp(ext, ".d81")))
    return 0;
  int i = 0;
  for (; i < 16 && rawname[i] != 0xa0; i++) {
    unsigned char c = rawname[i];
    if (c < 32 || c > 95 || strchr("*?\":,\\/$", c)) return 0;
    program[i] = (c >= 'A' && c <= 'Z') ? c + 32 : c;
  }
  if (!i) return 0;
  program[i] = 0;
  while (i < 16)
    if (rawname[i++] != 0xa0) return 0;
  int n = snprintf(media, sizeof media, "%s:%s", image, program);
  return n > 0 && n < (int)sizeof media && launch(media, 1);
}
