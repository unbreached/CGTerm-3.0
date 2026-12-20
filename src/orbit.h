/* Shared entry points for the Signal UI and its compatibility launchers. */
extern int orbit_enabled;
void orbit_show(void);
void orbit_escape(void);
void orbit_back_tick(void);
void orbit_disconnect(void);
void orbit_init(void);
void orbit_radio_tick(void);
void orbit_connection_reset(void);
void orbit_first_screen(int byte, unsigned int now);
