#ifndef SIGNAL_LIBRARY_H
#define SIGNAL_LIBRARY_H
typedef struct Library Library;
int library_save(const char *path);
Library *library_load(const char *path);
int library_count(const Library *lib);
int library_missing(const Library *lib);
int library_pictures(const Library *lib);
int library_merge(Library *lib, int preferences);
void library_free(Library *lib);
#endif
