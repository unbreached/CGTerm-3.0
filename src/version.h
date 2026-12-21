/* The one place the program version lives. cgterm, the modem screen, the
 * macOS packaging script and the Windows installer script all read it from
 * here (the scripts grep this line), so they can no longer drift apart. */
#ifndef CGTERM_VERSION
#define CGTERM_VERSION "3.1.0"
#define CGTERM_BETA "3"
#define CGTERM_VERSION_LABEL CGTERM_VERSION "-beta." CGTERM_BETA
#endif
