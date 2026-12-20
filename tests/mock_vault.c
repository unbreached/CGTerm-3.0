/* The normal test suite must never touch a developer's real credentials. */
#include <stdio.h>
#include <string.h>
#include "vault.h"

int mock_vault_fail, mock_vault_count;
static struct { char key[384], script[LOGIN_SIZE]; } entries[8];

int vault_new_id(char id[VAULT_ID_LEN + 1]) {
  static int next;
  snprintf(id, VAULT_ID_LEN + 1, "%032x", ++next);
  return 1;
}

int vault_put(const char *account, const char *script) {
  if (mock_vault_fail == 1) return 0;
  for (int i = 0; i < 8; i++) {
    if (*entries[i].key) continue;
    strcpy(entries[i].key, account);
    strcpy(entries[i].script, script);
    mock_vault_count++;
    return 1;
  }
  return 0;
}

int vault_get(const char *account, char out[LOGIN_SIZE]) {
  if (mock_vault_fail) return 0;
  for (int i = 0; i < 8; i++) {
    if (strcmp(entries[i].key, account)) continue;
    strcpy(out, entries[i].script);
    return 1;
  }
  return 0;
}

int vault_remove(const char *account) {
  if (mock_vault_fail == 1) return 0;
  for (int i = 0; i < 8; i++) {
    if (strcmp(entries[i].key, account)) continue;
    secret_clear(&entries[i], sizeof entries[i]);
    mock_vault_count--;
    break;
  }
  return 1;
}
