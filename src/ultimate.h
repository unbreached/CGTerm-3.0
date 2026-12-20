#ifndef SIGNAL_ULTIMATE_H
#define SIGNAL_ULTIMATE_H
#include <stddef.h>
typedef struct Ultimate Ultimate;
typedef enum { U_NONE, U_DISK, U_PROGRAM, U_SID, U_MOD } UltimateMedia;
typedef enum { U_BUSY, U_OK, U_AUTH, U_FILE, U_FAILED, U_DEVICE, U_INVALID } UltimateResult;

/* Maps a PETSCII entry to an upload type. Data files are replaced by
 * a single-file read-only disk in memory. */
const char *ultimate_entry(const unsigned char rawname[16], int type, unsigned char **data, int *bytes);
UltimateMedia ultimate_media(const char *name);
int ultimate_address(const char *address);
/* No file means GET /version. Alternate selects drive B or PRG autorun. */
Ultimate *ultimate_start(const char *address, const char *password, const char *directory,
                         const char *name, int alternate);
/* Copies data into the request. name supplies only the upload type. */
Ultimate *ultimate_upload(const char *address, const char *password, const char *name,
                          const unsigned char *data, size_t size, int alternate);
UltimateResult ultimate_poll(Ultimate *job);
const char *ultimate_version(Ultimate *job);
void ultimate_free(Ultimate *job);

/* One short request to the local Ultimate Ident service, never a subnet scan. */
typedef struct UltimateSearch UltimateSearch;
typedef struct {
  char address[16], hostname[65], product[100], id[33];
} UltimateDevice;
enum { ULTIMATE_MAX_DEVICES = 32 };
typedef struct {
  UltimateDevice devices[ULTIMATE_MAX_DEVICES];
  int count;
} UltimateList;
int ultimate_ident_reply(UltimateList *list, const char *token, const char *ip, const char *reply);
UltimateSearch *ultimate_find(void);
int ultimate_collect(UltimateSearch *search, UltimateList *list);
void ultimate_close_search(UltimateSearch *search);
#endif
