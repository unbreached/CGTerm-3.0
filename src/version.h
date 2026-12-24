/* The one place the program version lives. cgterm, the modem screen, the
 * macOS packaging script and the Windows installer script all read it from
 * here (the scripts grep this line), so they can no longer drift apart. */
#ifndef CGTERM_VERSION
#define CGTERM_VERSION "3.1.0"
/* Pre-release number. Empty for a final release; for a beta set it to the
 * beta number and the label to CGTERM_VERSION "-beta." CGTERM_BETA. */
#define CGTERM_BETA ""
#define CGTERM_VERSION_LABEL CGTERM_VERSION
#endif
