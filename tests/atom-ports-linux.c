/* Opt-in: let Linux 6.12's own functions and ours read the same made-up video
 * BIOSes, and compare every port, signal and encoder. Linux's headers are used
 * from the folder given; its functions come from radeon_linux_extract.py. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "atom_ports.h"
#include "atom-ports-fixture.h"

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define __counted_by(n)
#undef __BIG_ENDIAN /* the C library defines it on every machine; Linux does not */
#include "atom-types.h"
#include "ObjectID.h"
#include "atombios.h"
#define GetIndexIntoMasterTable(kind, field) \
    (((char *)(&((ATOM_MASTER_LIST_OF_##kind##_TABLES *)0)->field) - (char *)0) / sizeof(uint16_t))
#define le16_to_cpu(n) (n)
#define le32_to_cpu(n) (n)
#define CU16(at) (*(uint16_t *)((uint8_t *)ctx->bios + (at)))
#define CU8(at) (*((uint8_t *)ctx->bios + (at)))
#define RADEON_IS_IGP 2
#define ASIC_IS_DCE6(r) 0
#define ASIC_IS_DCE4(r) 1
#define EVERGREEN_DC_GPIO_HPD_A 0x64b4
#define SI_DC_GPIO_HPD_A 0
#define AVIVO_DC_GPIO_HPD_A 0
enum { RADEON_HPD_1, RADEON_HPD_2, RADEON_HPD_3, RADEON_HPD_4, RADEON_HPD_5, RADEON_HPD_6,
       RADEON_HPD_NONE = 0xff };
enum { DRM_MODE_CONNECTOR_Unknown, DRM_MODE_CONNECTOR_VGA, DRM_MODE_CONNECTOR_DVII,
       DRM_MODE_CONNECTOR_DVID, DRM_MODE_CONNECTOR_DVIA, DRM_MODE_CONNECTOR_Composite,
       DRM_MODE_CONNECTOR_SVIDEO, DRM_MODE_CONNECTOR_LVDS, DRM_MODE_CONNECTOR_Component,
       DRM_MODE_CONNECTOR_9PinDIN, DRM_MODE_CONNECTOR_DisplayPort, DRM_MODE_CONNECTOR_HDMIA,
       DRM_MODE_CONNECTOR_HDMIB, DRM_MODE_CONNECTOR_TV, DRM_MODE_CONNECTOR_eDP };
struct atom_context { void *bios; uint32_t data_table; };
struct radeon_mode_info { struct atom_context *atom_context; };
struct radeon_device { struct radeon_mode_info mode_info; unsigned flags; };
struct drm_device { void *dev_private; };
struct radeon_gpio_rec { bool valid; u8 id; u32 reg, mask, shift; };
struct radeon_hpd { int hpd; u8 plugged_state; struct radeon_gpio_rec gpio; };
struct radeon_i2c_bus_rec { bool valid; u8 i2c_id; int hpd; };
struct radeon_router { u32 router_id; struct radeon_i2c_bus_rec i2c_info; u8 i2c_addr;
    bool ddc_valid; u8 ddc_mux_type, ddc_mux_control_pin, ddc_mux_state;
    bool cd_valid; u8 cd_mux_type, cd_mux_control_pin, cd_mux_state; };

static struct seen { uint16_t connector, device; int ddc, hpd; } seen[32];
static int seen_count;
static struct radeon_i2c_bus_rec radeon_lookup_i2c_gpio(struct radeon_device *r, uint8_t id)
{
    struct radeon_i2c_bus_rec bus = {1, id, 0};
    (void)r;
    return bus;
}
static bool radeon_atom_apply_quirks(struct drm_device *d, uint32_t device, int *type,
    struct radeon_i2c_bus_rec *bus, uint16_t *id, struct radeon_hpd *hpd)
{ (void)d; (void)device; (void)type; (void)bus; (void)id; (void)hpd; return 1; }
static void radeon_add_atom_encoder(struct drm_device *d, uint32_t e, uint32_t s, u16 c)
{ (void)d; (void)e; (void)s; (void)c; }
static void radeon_add_atom_connector(struct drm_device *d, uint32_t id, uint32_t device, int type,
    struct radeon_i2c_bus_rec *bus, uint32_t lanes, uint16_t object, struct radeon_hpd *hpd,
    struct radeon_router *router)
{
    struct seen *s = &seen[seen_count++];
    (void)d; (void)type; (void)lanes; (void)object; (void)router;
    s->connector = (uint16_t)id;
    s->device = (uint16_t)device;
    s->ddc = bus->valid ? bus->i2c_id : -1;
    s->hpd = hpd->hpd == RADEON_HPD_NONE ? 0 : hpd->hpd + 1;
}
static void radeon_link_encoder_connector(struct drm_device *d) { (void)d; }
#include "linux_ports.inc"

static uint8_t bios[FIXTURE_BYTES];
static uint8_t read_bios(void *context, uint32_t at) { (void)context; return bios[at]; }

/* Linux leaves out connectors it has no type for; we list them by number. */
static int linux_knows(const struct whp_atom_port *p)
{
    unsigned kind = p->connector & 0xFF;
    return kind < sizeof(object_connector_convert) / sizeof(object_connector_convert[0]) &&
           (object_connector_convert[kind] != DRM_MODE_CONNECTOR_Unknown || kind == 0x10);
}

int main(void)
{
    struct atom_context ctx = {bios, 0};
    struct radeon_device rdev = {{&ctx}, 0};  /* not "IGP": that only opens the PCIe slot case */
    struct drm_device dev = {&rdev};
    uint32_t seed;
    int bad = 0, ports = 0, i, j;
    if (GetIndexIntoMasterTable(DATA, Object_Header) != 22 ||
        GetIndexIntoMasterTable(DATA, GPIO_Pin_LUT) != 12 ||
        ATOM_MAX_OBJECT_RECORD_NUMBER != 21) { printf("FAIL table numbers\n"); return 1; }
    for (seed = 0; seed <= 50000 && bad < 9; ++seed) {
        struct whp_atom_ports ours;
        if (seed) build_random(bios, seed); else build_board(bios);
        seen_count = 0;
        ctx.data_table = DATA_LIST;
        radeon_get_atom_connector_info_from_object_table(&dev);
        if (whp_atom_read_ports(read_bios, 0, FIXTURE_BYTES, &ours) != WHP_ATOM_OK) {
            printf("FAIL seed %u: refused\n", seed);
            ++bad;
            continue;
        }
        for (i = j = 0; i < (int)ours.count; ++i) {
            const struct whp_atom_port *p = &ours.port[i];
            if (!linux_knows(p) || (p->connector & 0xFF) == 0x10) continue;
            if (j >= seen_count || seen[j].connector != p->connector ||
                seen[j].device != p->device || seen[j].hpd != p->plug ||
                seen[j].ddc != (p->has_ddc ? p->ddc : -1)) {
                printf("FAIL seed %u port %d: ours %04X plug %d ddc %02X, Linux %04X plug %d ddc %d\n",
                       seed, i, p->connector, p->plug, p->ddc, seen[j].connector, seen[j].hpd, seen[j].ddc);
                ++bad;
                break;
            }
            ++j;
            ++ports;
        }
        if (j != seen_count && bad < 9) { printf("FAIL seed %u: Linux sees %d, ours %d\n", seed, seen_count, j); ++bad; }
    }
    printf("%s: %d ports in 50001 made-up BIOSes read the same as Linux 6.12\n", bad ? "FAIL" : "PASS", ports);
    return bad != 0;
}
