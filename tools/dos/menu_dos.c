/* DOS console and BIOS text presentation. Never change mode or page. */
#include <i86.h>
#include <string.h>
#include "menu_dos.h"

int whp_menu_console(void)
{
    union REGS inregs, outregs;
    unsigned int handle;
    /* DOS IOCTL device info. Character devices also include NUL, printers
     * and serial ports. Require the appropriate console bit on each handle. */
    for (handle = 0; handle < 2u; ++handle) {
        memset(&inregs, 0, sizeof(inregs));
        inregs.w.ax = 0x4400u;
        inregs.w.bx = handle;
        int86(0x21, &inregs, &outregs);
        if (outregs.w.cflag || (outregs.h.dl & 0x84u) != 0x80u ||
            !(outregs.h.dl & (1u << handle)))
            return 0;
    }
    return 1;
}

int whp_menu_clear_text(struct whp_menu_screen *screen)
{
    union REGS inregs, outregs;
    const volatile uint8_t __far *bda =
        (const volatile uint8_t __far *)MK_FP(0x0040u, 0u);
    unsigned int mode, columns, page, rows, page_bytes;

    memset(screen, 0, sizeof(*screen));
    memset(&inregs, 0, sizeof(inregs));
    inregs.h.ah = 0x0fu;
    int86(0x10, &inregs, &outregs);
    mode = outregs.h.al & 0x7fu;
    columns = outregs.h.ah;
    page = outregs.h.bh;
    if ((mode > 3u && mode != 7u) || page > 7u ||
        (columns != 40u && columns != 80u && columns != 132u))
        return 0;

    /* EGA+ stores rows minus one at 40:84. Old adapters may leave
     * unrelated data there. Require enough page storage for tall modes. */
    rows = (unsigned int)bda[0x84] + 1u;
    page_bytes = (unsigned int)bda[0x4c] | ((unsigned int)bda[0x4d] << 8);
    if (rows < 25u || rows > 60u || rows * columns * 2u > page_bytes)
        rows = 25u;
    screen->columns = (uint8_t)columns;
    screen->rows = (uint8_t)rows;
    screen->page = (uint8_t)page;

    memset(&inregs, 0, sizeof(inregs));
    inregs.w.ax = 0x0600u;
    inregs.h.bh = 7u; /* Clear the active window with the normal attribute. */
    inregs.h.dh = (uint8_t)(rows - 1u);
    inregs.h.dl = (uint8_t)(columns - 1u);
    int86(0x10, &inregs, &outregs);
    memset(&inregs, 0, sizeof(inregs));
    inregs.h.ah = 2u;
    inregs.h.bh = screen->page;
    int86(0x10, &inregs, &outregs);
    return 1;
}

int whp_menu_fits(const struct whp_menu_screen *screen, unsigned int lines)
{
    union REGS inregs, outregs;
    unsigned int row;

    if (!screen->rows)
        return 1;
    memset(&inregs, 0, sizeof(inregs));
    inregs.h.ah = 3u;
    inregs.h.bh = screen->page;
    int86(0x10, &inregs, &outregs);
    row = outregs.h.dh;
    /* Reserve the last two rows for the prompt and its newline. */
    return row < screen->rows && lines + 2u <= screen->rows - row;
}
