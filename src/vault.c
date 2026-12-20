/* Each write gets a new random account. A canceled or failed operation must
 * never replace a previously working credential or fall back to a file. */
#include <stdio.h>
#include <string.h>
#include "vault.h"

#ifdef __APPLE__
#include <Security/Security.h>
#elif defined(WINDOWS)
#include <windows.h>
#include <wincred.h>
#include <bcrypt.h>
#else
#include <unistd.h>
#include <libsecret/secret.h>
#endif

int vault_new_id(char id[VAULT_ID_LEN + 1]) {
  unsigned char bytes[VAULT_ID_LEN/2];
#ifdef WINDOWS
  if (BCryptGenRandom(NULL, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return 0;
#elif defined(__APPLE__)
  if (SecRandomCopyBytes(kSecRandomDefault, sizeof bytes, bytes) != errSecSuccess) return 0;
#else
  if (getentropy(bytes, sizeof bytes) != 0) return 0;
#endif
  for (size_t i=0; i<sizeof bytes; i++) snprintf(id + i*2, 3, "%02x", bytes[i]);
  return 1;
}

static int copy_script(char *dest, const void *bytes, size_t size) {
  if (!bytes || !size || size >= LOGIN_SIZE || memchr(bytes, 0, size)) return 0;
  memcpy(dest, bytes, size);
  dest[size] = 0;
  return 1;
}

#ifdef __APPLE__
static CFMutableDictionaryRef item(const char *account) {
  CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                       &kCFTypeDictionaryValueCallBacks);
  if (!q) return NULL;
  CFStringRef name = CFStringCreateWithCString(NULL, account, kCFStringEncodingUTF8);
  if (!name) { CFRelease(q); return NULL; }
  CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
  CFDictionarySetValue(q, kSecAttrService, CFSTR("CGTerm BBS login"));
  CFDictionarySetValue(q, kSecAttrAccount, name);
  CFRelease(name);
  return q;
}

int vault_put(const char *account, const char *script) {
  CFMutableDictionaryRef q = item(account);
  if (!q) return 0;
  CFDataRef data = CFDataCreate(NULL, (const UInt8 *)script, strlen(script));
  if (!data) { CFRelease(q); return 0; }
  CFDictionarySetValue(q, kSecValueData, data);
  OSStatus status = SecItemAdd(q, NULL);
  CFRelease(data);
  CFRelease(q);
  return status == errSecSuccess;
}

int vault_get(const char *account, char script[LOGIN_SIZE]) {
  CFMutableDictionaryRef q = item(account);
  CFTypeRef data = NULL;
  if (!q) return 0;
  CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
  CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
  OSStatus status = SecItemCopyMatching(q, &data);
  CFRelease(q);
  if (status != errSecSuccess || !data) return 0;
  int ok = CFGetTypeID(data) == CFDataGetTypeID() &&
           copy_script(script, CFDataGetBytePtr(data), CFDataGetLength(data));
  CFRelease(data);
  return ok;
}

int vault_remove(const char *account) {
  CFMutableDictionaryRef q = item(account);
  if (!q) return 0;
  OSStatus status = SecItemDelete(q);
  CFRelease(q);
  return status == errSecSuccess || status == errSecItemNotFound;
}

#elif defined(WINDOWS)
static int target(const char *account, WCHAR *out) {
  return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, account, -1, out, 400) > 0;
}

int vault_put(const char *account, const char *script) {
  WCHAR name[400];
  CREDENTIALW cred = {0};
  if (!target(account, name)) return 0;
  cred.Type = CRED_TYPE_GENERIC;
  cred.TargetName = name;
  cred.UserName = L"CGTerm BBS login";
  cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
  cred.CredentialBlob = (LPBYTE)script;
  cred.CredentialBlobSize = (DWORD)strlen(script);
  return CredWriteW(&cred, 0) != FALSE;
}

int vault_get(const char *account, char script[LOGIN_SIZE]) {
  WCHAR name[400];
  PCREDENTIALW cred = NULL;
  if (!target(account, name) || !CredReadW(name, CRED_TYPE_GENERIC, 0, &cred)) return 0;
  int ok = copy_script(script, cred->CredentialBlob, cred->CredentialBlobSize);
  if (cred->CredentialBlobSize) SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
  CredFree(cred);
  return ok;
}

int vault_remove(const char *account) {
  WCHAR name[400];
  if (!target(account, name)) return 0;
  return CredDeleteW(name, CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
}

#else
static const SecretSchema schema = {
  .name = "com.cgterm.BBSLogin", .flags = SECRET_SCHEMA_NONE,
  .attributes = {{"account", SECRET_SCHEMA_ATTRIBUTE_STRING}, {NULL, 0}}
};

int vault_put(const char *account, const char *script) {
  return secret_password_store_sync(&schema, SECRET_COLLECTION_DEFAULT, "CGTerm BBS login",
                                    script, NULL, NULL, "account", account, NULL);
}

int vault_get(const char *account, char script[LOGIN_SIZE]) {
  char *data = secret_password_lookup_nonpageable_sync(&schema, NULL, NULL, "account", account, NULL);
  if (!data) return 0;
  int ok = copy_script(script, data, strlen(data));
  secret_password_free(data);
  return ok;
}

int vault_remove(const char *account) {
  GError *error = NULL;
  gboolean removed = secret_password_clear_sync(&schema, NULL, &error, "account", account, NULL);
  if (error) { g_error_free(error); return 0; }
  if (removed) return 1;
  /* A vault entry may have been removed from the desktop keyring. Distinguish
   * an absent entry from a locked one before discarding its local reference. */
  GList *items = secret_password_search_sync(&schema, SECRET_SEARCH_ALL, NULL, &error,
                                              "account", account, NULL);
  int absent = !error && !items;
  if (items) g_list_free_full(items, g_object_unref);
  if (error) g_error_free(error);
  return absent;
}
#endif
