#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "diskimage.h"
#include "dir.h"
#include <string.h>
#include <curl/curl.h>
#include <SDL.h>
#include "ultimate.h"
#include "net.h"

int net_curl_init(void) {
  static int init;
  if (!init) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) return 0;
    init = 1;
  }
  return 1;
}
static const char *host, *folder;
static void check(const char *file, int alternate, UltimateResult want) {
  Ultimate *u = ultimate_start(host, "test", folder, file, alternate);
  assert(u);
  UltimateResult result;
  while ((result = ultimate_poll(u)) == U_BUSY)
    SDL_Delay(2);
  if (result != want) fprintf(stderr, "Unexpected device status %d, wanted %d\n", result, want);
  assert(result == want);
  if (!file && result == U_OK) assert(!strcmp(ultimate_version(u), "1.0"));
  ultimate_free(u);
}
static void discovery(void) {
  UltimateList list = {0};
  UltimateSearch *search = ultimate_find();
  assert(search);
  while (ultimate_collect(search, &list) > 0 && !list.count)
    SDL_Delay(2);
  assert(list.count == 1 && !strcmp(list.devices[0].hostname, "Desk") &&
         !strcmp(list.devices[0].address, "127.0.0.1"));
  ultimate_close_search(search);
  const char *json = "{\"product\":\"Ultimate "
                     "II+\",\"hostname\":\"Desk\",\"your_string\":\"go\",\"unique_id\":\"42\","
                     "\"password_protected\":true}";
  assert(!ultimate_ident_reply(&list, "stale", "10.0.0.1", json));
  assert(!ultimate_ident_reply(&list, "go", "10.0.0.1", "{\"product\":\"bad"));
  assert(!ultimate_ident_reply(&list, "go", "8.8.8.8", json));
  assert(ultimate_ident_reply(&list, "go", "10.0.0.1", json));
  assert(!ultimate_ident_reply(&list, "go", "10.0.0.1", json));
  assert(!ultimate_ident_reply(&list, "go", "10.0.0.2", json));
  assert(list.count == 2 && !strcmp(list.devices[1].address, "10.0.0.1"));
}

static void entries(void) {
  const char *names[] = {"FIRST", "SECOND PRG", "TUNE", "WEIRD*?.MOD", "NOTES", "USER FILE"};
  const char *types[] = {"entry.prg", "entry.prg", "entry.sid", "entry.mod", "entry.d64", "entry.d64"};
  FileType kind[] = {T_PRG, T_PRG, T_PRG, T_USR, T_SEQ, T_USR};
  int sizes[] = {174848, 349696, 819200};
  char path[512];
  snprintf(path, sizeof path, "%s/image.d64", folder);
  for (int k = 0; k < 3; k++) {
    unsigned char raw[16], payload[600];
    DiskImage *di = di_create_image(path, sizes[k]);
    di_rawname_from_name(raw, "TEST");
    assert(di && !di_format(di, raw, (unsigned char *)"01"));
    for (int i = 0; i < 6; i++) {
      memset(payload, i, sizeof payload);
      if (i == 2) memcpy(payload, "PSID", 4);
      di_rawname_from_name(raw, (char *)names[i]);
      ImageFile *out = di_open(di, raw, kind[i], "wb");
      assert(out && di_write(out, payload, sizeof payload) == sizeof payload && !di_close(out));
    }
    assert(!di_free_image(di));
    Dir *dir = dir_read(path);
    di = di_load_image(path);
    assert(dir && di);
    for (int i = 0; i < 6; i++) {
      DirEntry *e = dir_find(dir, i + 2);
      assert(e && !strcmp(e->name, names[i]));
      unsigned char *data = NULL;
      TrackSector ts = {e->track, e->sector};
      assert(di_read_entry(di, e->rawname, e->type, ts, e->size + 1, &data) == -1 && !data);
      assert(di_read_entry(di, e->rawname, e->type, (TrackSector){0, 0}, e->size, &data) == -1 &&
             !data);
      int bytes = di_read_entry(di, e->rawname, e->type, ts, e->size, &data);
      assert(bytes == 600 && data[599] == i);
      const char *name = ultimate_entry(e->rawname, e->type, &data, &bytes);
      assert(name && !strcmp(name, types[i]));
      if (i >= 4) {
        assert(bytes == 174848);
        DiskImage *copy = di_create_image(NULL, bytes);
        assert(copy);
        memcpy(copy->image, data, bytes);
        ImageFile *in = di_open_exact(copy, e->rawname);
        assert(in && (in->rawdirentry->type & 7) == kind[i]);
        assert(di_read(in, payload, 600) == 600 && payload[0] == i && payload[599] == i);
        di_close(in);
        copy->modified = 0;
        di_free_image(copy);
      } else if (k == 0 && i) {
        Ultimate *job = ultimate_upload(host, "test", name, data, bytes, 0);
        assert(job);
        memset(data, 0, bytes);
        UltimateResult r;
        while ((r = ultimate_poll(job)) == U_BUSY)
          SDL_Delay(1);
        assert(r == U_OK);
        ultimate_free(job);
      }
      free(data);
    }
    DirEntry *entry = dir_find(dir, 3);
    ImageFile *broken = di_open_exact(di, entry->rawname);
    assert(broken);
    unsigned char *link = broken->buffer - 2;
    link[0] = entry->track;
    link[1] = entry->sector;
    unsigned char *data = NULL;
    assert(di_read_entry(di, entry->rawname, T_PRG, broken->ts, entry->size, &data) < 0 && !data);
    link[0] = 250;
    assert(di_read_entry(di, entry->rawname, T_PRG, broken->ts, entry->size, &data) < 0 && !data);
    di_close(broken);
    dir_free(dir);
    di_free_image(di);
  }
  puts("Disk entries: exact selection, cyclic chains, SID, MOD, PRG, one-file SEQ/USR disk passed");
}

int main(int argc, char **argv) {
  assert(argc == 3);
  host = argv[1];
  folder = argv[2];
  assert(ultimate_address("192.168.1.64") && ultimate_address("172.31.0.4:80") &&
         ultimate_address("10.0.0.1"));
  const char *invalid[] = {"",          "192.168.1.1:0",   "172.32.0.1",   "8.8.8.8",   "10.0.1",
                           "010.0.0.1", "127.0.0.1:65536", "10.0.0.1@foo", "10.1.2.3/", "10.0.0.256",
                           NULL};
  for (int i = 0; invalid[i]; i++)
    assert(!ultimate_address(invalid[i]));
  assert(!ultimate_start(host, "bad\r\nvalue", NULL, NULL, 0));
  assert(!ultimate_media("../a.d64") && !ultimate_media("a.sid.exe") && !ultimate_media("a.d64\n"));
  assert(ultimate_media("demo.G71") == U_DISK && ultimate_media("a.D81") == U_DISK);
  check("absent.prg", 0, U_FILE);
  check("too-large.prg", 0, U_FILE);
  check(NULL, 0, U_OK);
  check("my disk.D64", 0, U_OK);
  check("my disk.D64", 1, U_OK);
  check("demo.prg", 0, U_OK);
  check("demo.prg", 1, U_OK);
  check("song.sid", 0, U_OK);
  check("song.mod", 0, U_OK);
  entries();
  discovery();
  check(NULL, 0, U_AUTH);
  check(NULL, 0, U_DEVICE);
  check(NULL, 0, U_DEVICE);
  check(NULL, 0, U_INVALID);
  check(NULL, 0, U_INVALID);
  check(NULL, 0, U_FAILED);
  curl_global_cleanup();
  puts("Ultimate: version, read-only drives A/B, PRG, SID, MOD, rejected files and API errors passed");
  return 0;
}
