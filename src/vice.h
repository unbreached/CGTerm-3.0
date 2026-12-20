#ifndef SIGNAL_VICE_H
#define SIGNAL_VICE_H
int vice_format(const char *file);
int vice_valid(const char *program);
const char *vice_path(void);
int vice_start(const char *directory, const char *name);
int vice_start_sid(const char *directory, const char *name);
int vice_start_member(const char *image, const unsigned char rawname[16]);
void vice_poll(void);
#endif
