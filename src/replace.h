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
static int file_replace(const char *tmpname, const char *name) {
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
static int file_replace(const char *tmpname, const char *name) {
  return rename(tmpname, name) == 0 ? 0 : -1;
}
#endif

#endif
