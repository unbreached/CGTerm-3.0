#ifndef ANSI_H
#define ANSI_H

void ansi_select_tab(int slot, int fresh);
void ansi_init(void);
void ansi_reset(void);
void ansi_out(unsigned char byte);

#endif
