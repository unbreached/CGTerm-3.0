#ifndef REPLACE_H
#define REPLACE_H

/* Put a fully written temp file in the place of the real one.
 *
 * Returns 0 on success. On failure the original is untouched and the temp
 * file is left where it is: the caller decides whether to delete it.
 *
 * POSIX rename() replaces atomically. On Windows rename() refuses to
 * overwrite, and the old "remove, then rename" lost the file altogether
 * when the rename failed (a virus scanner or indexer holding the new temp
 * file is enough), so MoveFileEx does the replace in one step, with a few
 * retries for exactly that case. */
#include <stdio.h>
#if defined(WINDOWS) || defined(__WIN32__)
#include <windows.h>
static inline int file_replace(const char *tmpname, const char *name) {
  int i;
  for (i = 0; i < 10; i++) {
    if (MoveFileExA(tmpname, name, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      return 0;
    }
    Sleep(50);
  }
  return -1;
}
#else
static inline int file_replace(const char *tmpname, const char *name) {
  return rename(tmpname, name) == 0 ? 0 : -1;
}
#endif

#include <stdlib.h>
#if defined(WINDOWS) || defined(__WIN32__)
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <io.h>
#else
#include <unistd.h>
#endif

/* Use a fresh file in the destination directory for every rewrite.
 * Never truncate a pre-existing .tmp file, including another instance's. */
static FILE *open_replacement_mode(const char *path, char *temp, size_t size, int binary) {
  FILE *out;
  int fd, n;
#if defined(WINDOWS) || defined(__WIN32__)
  unsigned int attempt;
  for (attempt = 0; attempt < 32; attempt++) {
    n = snprintf(temp, size, "%s.%lu.%u.tmp", path, (unsigned long)GetCurrentProcessId(), attempt);
    if (n < 0 || (size_t)n >= size) return NULL;
    fd = _open(temp, _O_WRONLY | _O_CREAT | _O_EXCL | (binary ? _O_BINARY : _O_TEXT) | _O_NOINHERIT, _S_IREAD | _S_IWRITE);
    if (fd >= 0) break;
    if (errno != EEXIST) return NULL;
  }
  if (fd < 0) return NULL;
  out = _fdopen(fd, binary ? "wb" : "w");
  if (!out) _close(fd);
#else
  n = snprintf(temp, size, "%s.XXXXXX", path);
  if (n < 0 || (size_t)n >= size || (fd = mkstemp(temp)) < 0) return NULL;
  out = fdopen(fd, binary ? "wb" : "w");
  if (!out) close(fd);
#endif
  if (!out) remove(temp);
  return out;
}

/* Publish a completed backup or disk without replacing a file, even
 * if another process creates the destination between the write and commit. */
static inline int write_new_file(const char *path, const void *bytes, size_t size) {
  char temp[1200];
  FILE *fp = open_replacement_mode(path, temp, sizeof temp, 1);
  if (!fp) return 0;
  int ok = fwrite(bytes, 1, size, fp) == size;
  if (fclose(fp)) ok = 0;
#if defined(WINDOWS) || defined(__WIN32__)
  if (ok && MoveFileExA(temp, path, MOVEFILE_WRITE_THROUGH)) return 1;
  ok = 0;
#else
  if (ok) ok = !link(temp, path);
#endif
  remove(temp);
  return ok;
}

static inline FILE *open_replacement(const char *path, char *temp, size_t size) {
  return open_replacement_mode(path, temp, size, 0);
}

#endif
