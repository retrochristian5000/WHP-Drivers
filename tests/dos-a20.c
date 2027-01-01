/* Exercise the same BIOS calls and report text as WHPPROBE without
 * issuing hardware interrupts. Each case must use exactly two queries. */
#include "a20.h"
#include <i86.h>
#include <assert.h>
#include <string.h>

struct reply {
    uint16_t carry, ax, bx, cx;
};

static const struct {
    struct reply state, methods;
    const char *state_text, *methods_text;
} cases[] = {
    /* The pinned SeaBIOS returns BX=3 for either gate state. */
    { {0, 1, 0, 0}, {0, 3, 3, 0}, "enabled", "BX=0003h 8042 + port 92h" },
    { {0, 0, 0, 0}, {0, 0, 3, 0}, "disabled", "BX=0003h 8042 + port 92h" },
    { {1, 0x8600, 0, 0}, {0, 0, 1, 0},
      "unknown (unsupported)", "BX=0001h 8042" },
    { {0, 1, 0, 0}, {1, 0x8600, 3, 0},
      "enabled", "unknown (unsupported)" },
    { {1, 0x0100, 0, 0}, {0, 0, 2, 0},
      "unknown (keyboard controller secure)", "BX=0002h port 92h" },
    { {0, 2, 0, 0}, {0, 0, 0, 0},
      "unknown (AL=02h)", "BX=0000h none listed" },
    { {0, 1, 0, 0xffff}, {0, 0, 0x8003, 0},
      "unknown (CX=FFFFh, possible timeout)", "BX=8003h 8042 + port 92h (extra data flagged)" },
    { {1, 1, 0, 0}, {0, 0, 0x0005, 0},
      "unknown (CF=1 AH=00h)", "unknown (BX=0005h, reserved bits)" },
    { {0, 0x8601, 0, 0}, {1, 0, 3, 0},
      "unknown (CF=0 AH=86h)", "unknown (CF=1 AH=00h)" },
    { {0, 0, 0, 0}, {0, 0x0100, 3, 0},
      "disabled", "unknown (CF=0 AH=01h)" },
    { {1, 0x2402, 0, 0}, {1, 0x2403, 0xffff, 0},
      "unknown (CF=1 AH=24h)", "unknown (CF=1 AH=24h)" },
    { {0, 0, 0, 0}, {0, 0, 0xffff, 0},
      "disabled", "unknown (BX=FFFFh, reserved bits)" }
};

static size_t sample;
static int calls;

void segread(struct SREGS *segments)
{
    segments->ds = 0x1234;
    segments->es = 0x5678;
}

void intrf(int vector, union REGPACK *regs)
{
    const struct reply *r = calls ? &cases[sample].methods : &cases[sample].state;
    assert(vector == 0x15 && calls < 2);
    assert(regs->w.ax == (calls ? 0x2403 : 0x2402));
    assert(regs->w.ds == 0x1234 && regs->w.es == 0x5678);
    assert(regs->w.flags == INTR_CF && regs->w.bx == 0xffff);
    assert(!regs->w.cx && !regs->w.dx);
    ++calls;
    regs->w.ax = r->ax;
    regs->w.bx = r->bx;
    regs->w.cx = r->cx;
    regs->w.flags = r->carry;
}

int main(void)
{
    for (sample = 0; sample < sizeof(cases) / sizeof(cases[0]); ++sample) {
        FILE *stream = tmpfile();
        char actual[256], expected[256];
        size_t n;
        assert(stream);
        calls = 0;
        whp_a20_report(stream);
        assert(calls == 2);
        rewind(stream);
        n = fread(actual, 1, sizeof(actual) - 1, stream);
        assert(feof(stream) && !ferror(stream));
        actual[n] = 0;
        fclose(stream);
        snprintf(expected, sizeof(expected),
                 "  BIOS A20 state (2402h): %s\n  BIOS A20 methods (2403h): %s\n",
                 cases[sample].state_text, cases[sample].methods_text);
        if (strcmp(actual, expected)) {
            fprintf(stderr, "A20 sample %zu failed:\n%s", sample, actual);
            return 1;
        }
    }
    printf("DOS A20: %zu simulated BIOS cases passed\n", sample);
    return 0;
}
