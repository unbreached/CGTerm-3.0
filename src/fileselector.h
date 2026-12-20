typedef enum selmode { SEL_DIR, SEL_FILE, SEL_MULTIFILE } SelectMode;
extern SelectMode select_mode;

typedef struct fileselector {
  char *title;
  int images_first;
  int numentries;
  int current;
  int offset;
  int filesperpage;
  Dir *dir;
  DirEntry *selectedfile;
  int numtagged;
  char path[256];
} FileSelector;
extern FileSelector *fsel;


/* Initialize an empty file selector */
FileSelector *fs_new(const char *title, const char *path, int images_first);

/* Deallocate FileSelector object */
void fs_free(FileSelector *fs);

/* Draw file selector */
void fs_draw_name(FileSelector *fs, int entry, int line, int selected);
void fs_draw(FileSelector *fs);

int fs_subfolder(char next[256], const char *entry);
Dir *fs_listing(FileSelector *fs, const char *path);
signed int fs_read_dir(FileSelector *fs, const char *path);

/* Let user select a file */
signed char fs_select(FileSelector *fs);

/* Toggle tag on entry, returns new tagged count */
int fs_toggle_tag(FileSelector *fs, int entry);

/* Render a raw-PETSCII (disk image) name as printable ASCII for the UI;
 * bytes outside 0x20-0x5F become '.' */
void fs_petscii_name_to_display(const char *src, char *dst, size_t dstsz);
