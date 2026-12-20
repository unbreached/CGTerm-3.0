/* Explicit integration test using a new, ephemeral OS credential. */
#include <stdio.h>
#include <string.h>
#include "vault.h"
int main(void) {
  char id[VAULT_ID_LEN+1], account[384], data[LOGIN_SIZE] = {0};
  if (!vault_new_id(id)) return 1;
  snprintf(account,sizeof account,"CGTerm/test/[example.invalid]:23/%s",id);
  if (!vault_put(account,"w:handle;s:sample;cr")) {
    fprintf(stderr,"Test keyring unavailable\n");
    return 1;
  }
  int ok = vault_get(account,data) && !strcmp(data,"w:handle;s:sample;cr");
  secret_clear(data, sizeof data);
  if (!vault_remove(account) || vault_get(account,data) || !ok || !vault_remove(account)) return 1;
  puts("OS vault stored, retrieved and removed a temporary test login");
  return 0;
}
