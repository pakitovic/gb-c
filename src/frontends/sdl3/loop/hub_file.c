/*
 * hub_file.c - a session on the Four Player Adapter as a file (hub_file.h;
 * docs/research/phase-17.md, B7).
 */
#include "hub_file.h"

#include "gb/gb_sgb.h"

#include <string.h>

#define PORTS  GB_DMG07_PORTS
#define HEADER GB_PERSIST_SESSION_HEADER_SIZE(PORTS)

/* The bytes of a console's state file, 0 for an empty port. */
static size_t console_size(gbf_loop *l)
{
    return l == NULL ? 0u
                     : GB_PERSIST_STATE_HEADER_SIZE + gb_state_size(l->gb)
                           + gb_sgb_state_size(gbf_loop_sgb(l));
}

static int save_console(gbf_loop *l, const uint8_t *rom_sha256, uint8_t *at)
{
    size_t core = gb_state_size(l->gb);
    const gb_sgb_t *sgb = gbf_loop_sgb(l);

    if (gb_persist_state_header(rom_sha256, core, at,
                                GB_PERSIST_STATE_HEADER_SIZE)
        != GB_PERSIST_OK)
        return 0;
    at += GB_PERSIST_STATE_HEADER_SIZE;
    return gb_save_state(l->gb, at, core) == GB_OK
           && (sgb == NULL
               || gb_sgb_save_state(sgb, at + core, gb_sgb_state_size(sgb)));
}

size_t gbf_hub_file_size(const gbf_hub *h)
{
    size_t all = HEADER + GB_DMG07_STATE_SIZE;
    unsigned port;

    for (port = 0; port < PORTS; port++)
        all += console_size(h->loop[port]);
    return all;
}

int gbf_hub_file_save(const gbf_hub *h,
                      const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                      uint8_t *file, size_t size)
{
    size_t part[PORTS];
    uint8_t *at = file + HEADER + GB_DMG07_STATE_SIZE;
    unsigned port;

    for (port = 0; port < PORTS; port++)
        part[port] = console_size(h->loop[port]);
    if (size != gbf_hub_file_size(h)
        || gb_persist_session_header(PORTS, GB_DMG07_STATE_SIZE, part, file,
                                     size)
               != GB_PERSIST_OK
        || !gb_dmg07_save_state(&h->adapter, file + HEADER,
                                GB_DMG07_STATE_SIZE))
        return -1;
    for (port = 0; port < PORTS; port++) {
        if (h->loop[port] != NULL
            && !save_console(h->loop[port], rom_sha256, at))
            return -1;
        at += part[port];
    }
    return 0;
}

/* The parts of a file, for gbf_hub_load_state(). */
typedef struct parts {
    const uint8_t *join, *core[PORTS], *host[PORTS];
    size_t join_size, core_size[PORTS], host_size[PORTS];
} parts;

static gbf_hub_file_status open_file(const gbf_hub *h,
                                     const uint8_t *rom_sha256,
                                     const uint8_t *file, size_t size, parts *p)
{
    const uint8_t *console[PORTS];
    size_t length[PORTS];
    unsigned port;

    memset(p, 0, sizeof *p);
    if (gb_persist_session_open(PORTS, file, size, &p->join, &p->join_size,
                                console, length)
        != GB_PERSIST_OK)
        return GBF_HUB_FILE_DAMAGED;
    for (port = 0; port < PORTS; port++)
        if ((h->loop[port] == NULL) != (length[port] == 0u))
            return GBF_HUB_FILE_WRONG_PORTS;
    for (port = 0; port < PORTS; port++) {
        gbf_loop *l = h->loop[port];
        int hosted = l != NULL && gbf_loop_sgb(l) != NULL;
        gb_persist_status s;

        if (l == NULL)
            continue;
        s = gb_persist_state_open(rom_sha256, console[port], length[port],
                                  &p->core[port], &p->core_size[port],
                                  hosted ? &p->host[port] : NULL,
                                  hosted ? &p->host_size[port] : NULL);
        if (s != GB_PERSIST_OK)
            return s == GB_PERSIST_WRONG_ROM ? GBF_HUB_FILE_WRONG_ROM
                                             : GBF_HUB_FILE_DAMAGED;
    }
    return GBF_HUB_FILE_OK;
}

gbf_hub_file_status
gbf_hub_file_check(const gbf_hub *h,
                   const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                   const uint8_t *file, size_t size)
{
    parts p;

    return open_file(h, rom_sha256, file, size, &p);
}

static int load_parts(gbf_hub *h, const parts *p)
{
    return gbf_hub_load_state(h, p->core, p->core_size, p->host, p->host_size,
                              p->join, p->join_size)
           == GB_OK;
}

gbf_hub_file_status
gbf_hub_file_load(gbf_hub *h, const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                  const uint8_t *file, size_t size, uint8_t *back,
                  size_t back_size)
{
    parts p;
    gbf_hub_file_status s = open_file(h, rom_sha256, file, size, &p);

    if (s != GBF_HUB_FILE_OK)
        return s;
    if (gbf_hub_file_save(h, rom_sha256, back, back_size) != 0)
        return GBF_HUB_FILE_DAMAGED;
    if (load_parts(h, &p))
        return GBF_HUB_FILE_OK;
    /* Some may have loaded: all go back to where they were. */
    if (open_file(h, rom_sha256, back, back_size, &p) == GBF_HUB_FILE_OK)
        (void)load_parts(h, &p);
    return GBF_HUB_FILE_DAMAGED;
}
