#ifndef WHP_MENU_DOS_H
#define WHP_MENU_DOS_H
#include <stdint.h>

struct whp_menu_screen {
    uint8_t columns, rows, page;
};

int whp_menu_console(void);
int whp_menu_clear_text(struct whp_menu_screen *screen);
int whp_menu_fits(const struct whp_menu_screen *screen, unsigned int lines);

#endif
