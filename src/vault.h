#ifndef CGTERM_VAULT_H
#define CGTERM_VAULT_H
#include <stddef.h>

#define LOGIN_SIZE 1024
#define VAULT_ID_LEN 32

/* The reference is public. The script is stored only by the OS. */
int vault_new_id(char id[VAULT_ID_LEN + 1]);
int vault_put(const char *account, const char *script);
int vault_get(const char *account, char script[LOGIN_SIZE]);
int vault_remove(const char *account);
static inline void secret_clear(void *ptr, size_t size) {
  volatile unsigned char *p = ptr;
  while (size--) *p++ = 0;
}
#endif
