/*
 * dma.c - OAM DMA on DMG (docs/research/phase-4.md, M10; rung 6).
 *
 * The transfer is SameBoy's (Core/memory.c, GB_dma_run, :1879-1917): a
 * write to DMA ($FF46) lands as its M-cycle starts and sets the source to
 * value << 8 and the destination to $FF; each M-cycle from that one on,
 * the write's own included, is one step, 2 clocks into it
 * (dma_cycles_modulo = 2, :1643). The write's M-cycle W holds the first
 * step, a warm-up that copies nothing ($FF -> $00), so W+1 starts with
 * nothing copied; each of the next 160 steps, W+1 to W+160, copies one
 * byte to OAM ($00-$9F); one more ends the transfer ($A0 -> $A1, idle).
 * GBCTR ("OAM DMA transfer timing") counts the same M-cycles: the write,
 * a setup M-cycle, 160 copies.
 *
 * Sources $E0-$FF read WRAM, bit 13 of the address cleared (SameBoy :1906;
 * Mooneye oam_dma/sources-GS, verified on DMG; GBCTR, "OAM DMA address
 * decoding"). The DMA reads without the PPU's VRAM lock (in_dma_read,
 * memory.c:307).
 *
 * The 2-clock phase cannot be seen by the CPU, whose accesses all start
 * M-cycles; it places the copies against the PPU's dots, which read OAM
 * during a transfer (rung 7).
 *
 * What the bus does with the CPU's accesses during a transfer is in bus.c;
 * this file answers whether an address is in the DMA's use. The DMA keeps
 * no time of its own: the bus hands it the clocks of the M-cycles the CPU
 * was not halted in (bus.c).
 */
#include "core.h"

#define DEST_WARM_UP 0xFFu /* written; the next step copies nothing */
#define DEST_LAST    0xA0u /* 160 bytes copied; the next step ends it */
#define DEST_IDLE    0xA1u /* SameBoy's inactive value (gb.c:1745) */

void gb_dma_reset(gb_core_t *gb)
{
    /* SameBoy GB_reset, gb.c:1780-1783: $FF on a DMG, $00 on a CGB, which
     * the CGB's boot ROM leaves (docs/research/phase-15.md, D9) */
    gb->dma.reg = gb_is_cgb(gb) ? 0x00u : 0xFFu;
    gb->dma.dest = DEST_IDLE;
    gb->dma.src = 0x0000u;
    gb->dma.phase = 0u;
    gb->dma.restarting = 0u;
    gb->dma.ppu_clash = 0u;
    gb->dma.ppu_clash_addr = 0x0000u;
    gb->dma.hdma.src = 0x0000u;
    gb->dma.hdma.dest = 0x0000u;
    gb->dma.hdma.steps_left = 0u;
    gb->dma.hdma.on = 0u;
    gb->dma.hdma.on_hblank = 0u;
    gb->dma.hdma.stall = 0u;
}

int gb_dma_active(const gb_core_t *gb)
{
    return gb->dma.dest != DEST_IDLE;
}

/* A write to DMA starts a new transfer at once. The one running, unless it
 * is on its last step, keeps the CPU out of OAM until the new one's
 * first copy (SameBoy dma_restarting, memory.c:1641 and 555; Mooneye
 * oam_dma_restart). */
void gb_dma_write(gb_core_t *gb, uint8_t value)
{
    gb->dma.restarting =
        (uint8_t)(gb->dma.dest != DEST_IDLE && gb->dma.dest != DEST_LAST);
    gb->dma.phase = 2u;
    gb->dma.dest = DEST_WARM_UP;
    gb->dma.src = (uint16_t)(value << 8);
    gb->dma.reg = value;
}

/* DMA reads back the last value written (GBCTR; SameBoy memory.c:667). */
uint8_t gb_dma_read(const gb_core_t *gb)
{
    return gb->dma.reg;
}

/* The byte the DMA reads at addr, with the external bus as it is at
 * clock. $E000-$FFFF read WRAM: the
 * external bus does not decode address bit 13 there (GBCTR, "OAM DMA
 * address decoding"), so the read is SameBoy's at addr & ~$2000. Like the
 * CPU's, the read goes through the external bus: it drives the bus with
 * what it reads, and where nothing answers (cartridge RAM off or absent)
 * it reads the bus (GB_dma_run calls GB_read_memory, memory.c:1899-1906,
 * which sets data_bus, :805-818; phase-8.md, D30). */
static uint8_t source_read(gb_core_t *gb, uint16_t addr, uint64_t tick)
{
    uint8_t value;

    if (addr >= 0xE000u)
        addr = (uint16_t)(addr & ~0x2000u);
    if (!gb_bus_answers(gb, addr))
        return gb_ext_bus_at(gb, tick);
    if (gb_boot_rom_at(gb, addr))
        /* gb_boot_rom_at() keeps addr below GB_CGB_BOOT_ROM_SIZE, in bus.c,
         * which the analyser does not read from here. */
        /* NOLINTNEXTLINE(clang-analyzer-security.ArrayBound) */
        value = gb->boot_rom[addr];
    else if (addr < 0x8000u || (addr >= 0xA000u && addr < 0xC000u))
        value = gb_cart_read(&gb->cart, addr);
    else if (addr < 0xA000u)
        value = gb->vram[gb_vram_index(gb, addr)];
    else
        value = gb->wram[gb_wram_index(gb, addr)];
    gb_ext_bus_drive(gb, addr, value, tick);
    return value;
}

static void step(gb_core_t *gb)
{
    gb_dma *d = &gb->dma;

    if (d->dest >= DEST_LAST) { /* the warm-up, or the end */
        d->dest = (uint8_t)(d->dest + 1u);
        return;
    }
    /* A CGB's DMA from $E000 and up copies $FF, where a DMG's reads WRAM
     * (SameBoy GB_dma_run, memory.c:1901-1907). */
    gb->oam[d->dest] = d->src >= 0xE000u && gb_is_cgb(gb)
                           ? 0xFFu
                           : source_read(gb, d->src, gb->dma_bus_tick);
    d->dest = (uint8_t)(d->dest + 1u);
    d->src = (uint16_t)(d->src + 1u);
    d->ppu_clash = 0u; /* memory.c:1912 */
}

/* SameBoy's GB_dma_run leaves its loop after the warm-up and the end
 * step and keeps the clocks left for its next call; this loop goes on.
 * The two differ only if one call crosses the warm-up with 8 clocks or
 * more, that is if the write to DMA were followed by an M-cycle with no
 * access before the next sync. No SM83 write is (PUSH, CALL, RST,
 * LD (nn),SP and the dispatch end on their write), and a wake adds its
 * M-cycle where SameBoy runs it, so both give the same steps. */
void gb_dma_advance(gb_core_t *gb, unsigned cycles)
{
    gb_dma *d = &gb->dma;

    if (d->dest == DEST_IDLE)
        return;
    cycles += d->phase;
    while (cycles >= 4u && d->dest != DEST_IDLE) {
        cycles -= 4u;
        step(gb);
    }
    d->phase = (uint8_t)(cycles & 3u);
}

/* The bus an address is on (SameBoy bus_for_addr, memory.c:15-27): VRAM
 * has its own; ROM and cartridge RAM share the external one, and so does
 * WRAM on a DMG, where on a CGB WRAM, $C000 and up, has a bus of its own
 * (docs/research/phase-15.md, M10, step 9). */
enum { BUS_EXT, BUS_WRAM, BUS_VRAM };

static int bus_of(const gb_core_t *gb, uint16_t addr)
{
    if (addr >= 0x8000u && addr < 0xA000u)
        return BUS_VRAM;
    if (addr >= 0xC000u && gb_is_cgb(gb))
        return BUS_WRAM;
    return BUS_EXT;
}

/* SameBoy is_addr_in_dma_use (memory.c:253-269): while a byte is being
 * copied (from the first copy on, not once idle), a CPU access below
 * $FE00 on the bus the DMA reads from is the DMA's; an access to the very
 * address the DMA reads next is not. A CGB's WRAM bus is crossed both
 * ways: an access to $C000 and up meets any transfer not from VRAM, and a
 * transfer from $E000 and up meets any access not to VRAM. */
static int in_dma_use(const gb_core_t *gb, uint16_t addr)
{
    const gb_dma *d = &gb->dma;

    if (d->dest == DEST_IDLE || d->dest == DEST_WARM_UP || d->dest == 0u
        || addr >= 0xFE00u)
        return 0;
    if (addr == d->src
        || (d->src >= 0xE000u && (uint16_t)(d->src & ~0x2000u) == addr))
        return 0;
    if (gb_is_cgb(gb) && addr >= 0xC000u)
        return bus_of(gb, d->src) != BUS_VRAM;
    if (gb_is_cgb(gb) && d->src >= 0xE000u)
        return bus_of(gb, addr) != BUS_VRAM;
    return bus_of(gb, addr) == bus_of(gb, d->src);
}

/* Where an access the DMA takes goes (SameBoy GB_read_memory,
 * memory.c:785-801, and GB_write_memory, :1838-1856):
 *   - on a DMG, and on a CGB below $C000, to the address the DMA has just
 *     read, src - 1;
 *   - on a CGB, to WRAM at $C000 and up unless the DMA reads WRAM itself
 *     ($C000-$DFFF): the access keeps its offset in a 4 KiB bank, and the
 *     bank, $C000 or $D000, is bit 12 of src - 1 (SameBoy: "this should
 *     probably affect the DMA dest as well");
 *   - on a CGB, nowhere for an access to the external bus while the DMA
 *     reads $E000 and up: a read is $FF and a write is lost (SameBoy:
 *     "This is cart specific! Everdrive 7X on a CGB-A or 0 behaves
 *     differently"). */
gb_dma_clash gb_dma_conflict(const gb_core_t *gb, uint16_t addr, uint16_t *to)
{
    uint16_t last = (uint16_t)(gb->dma.src - 1u);

    *to = addr;
    if (!in_dma_use(gb, addr))
        return GB_DMA_FREE;
    if (gb_is_cgb(gb) && bus_of(gb, addr) == BUS_EXT && gb->dma.src >= 0xE000u)
        return GB_DMA_OPEN;
    if (gb_is_cgb(gb) && addr >= 0xC000u
        && (gb->dma.src < 0xC000u || gb->dma.src >= 0xE000u)) {
        *to = (uint16_t)(0xC000u | (last & 0x1000u) | (addr & 0x0FFFu));
        return GB_DMA_WRAM;
    }
    *to = last;
    return GB_DMA_TAKEN;
}

/* A CPU write the DMA may take (SameBoy GB_write_memory, memory.c:
 * 1838-1870): 1 if it then lands at *addr, 0 if it reaches no memory.
 * One the DMA takes at $A000 or above does not land: on a DMG the byte
 * the DMA has just copied to OAM is ANDed with the value, on a CGB it is
 * lost. Below $A000 a CGB-E first clears that byte, then the write lands
 * at src - 1 (the CGB-E's branch, :1857-1867; the CGB-0 to D's are steps
 * 16 to 18's; docs/research/phase-15.md, M10, step 9). */
int gb_dma_cpu_write(gb_core_t *gb, uint16_t *addr, uint8_t value)
{
    gb_dma_clash clash = gb_dma_conflict(gb, *addr, addr);
    uint8_t *copied;

    if (clash == GB_DMA_OPEN)
        return 0;
    if (clash != GB_DMA_TAKEN)
        return 1;
    copied = &gb->oam[gb->dma.dest - 1u]; /* dest is 1-$A0 here */
    if (*addr >= 0xA000u) {
        if (!gb_is_cgb(gb))
            *copied = (uint8_t)(*copied & value);
        return 0;
    }
    if (gb_is_cgb(gb))
        *copied = 0x00u;
    return 1;
}

/* The CPU reads OAM as $FF while a transfer runs, but before the first
 * copy of one that did not restart another (SameBoy memory.c:555-558);
 * it cannot write OAM at all while one is active (:1380-1383). */
int gb_dma_blocks_oam_read(const gb_core_t *gb)
{
    return gb_dma_active(gb) && (gb->dma.dest != 0u || gb->dma.restarting);
}

/*
 * The CGB's VRAM DMA (docs/research/phase-15.md, M10, D8; Pan Docs, "LCD
 * VRAM DMA Transfers"). Every read and write is SameBoy's
 * (read_high_memory, Core/memory.c:676-678; write_high_memory,
 * :1703-1743, at commit ea667ad7). HDMA1-HDMA4 are write-only and set the
 * source's and the destination's current address, bits 3-0 always 0,
 * in CGB mode only; a source at $E000 or above reads as $F000 or above
 * (memory.c:1708-1711). HDMA5 sets the length in blocks of 16 bytes and
 * starts a general transfer (bit 7 clear) or arms an HBlank one (bit 7
 * set); bit 7 clear while one is armed cancels it. It reads bit 7 clear
 * while a transfer is on, and the blocks left minus one.
 *
 * Step 5 builds the general transfer, which the boot ROM starts. An
 * armed HBlank transfer keeps its register's state, but its blocks run
 * from step 10, with the transfers' conflicts with the CPU, the PPU and
 * the OAM DMA (D17).
 */
uint8_t gb_hdma_read(const gb_core_t *gb)
{
    const gb_hdma *h = &gb->dma.hdma;

    if (!gb_cgb_mode(gb))
        return 0xFFu;
    return (uint8_t)((h->on || h->on_hblank ? 0x00u : 0x80u)
                     | ((h->steps_left - 1u) & 0x7Fu));
}

void gb_hdma_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_hdma *h = &gb->dma.hdma;
    int cgb = gb_cgb_mode(gb);

    switch (reg) {
    case 0x51u:
        if (cgb)
            h->src = (uint16_t)((h->src & 0x00F0u) | (value << 8));
        if (h->src >= 0xE000u)
            h->src |= 0xF000u;
        break;
    case 0x52u:
        if (cgb)
            h->src = (uint16_t)((h->src & 0xFF00u) | (value & 0xF0u));
        break;
    case 0x53u:
        if (cgb)
            h->dest = (uint16_t)((h->dest & 0x00F0u) | (value << 8));
        break;
    case 0x54u:
        if (cgb)
            h->dest = (uint16_t)((h->dest & 0xFF00u) | (value & 0xF0u));
        break;
    default: /* HDMA5 */
        if (!cgb)
            break;
        h->steps_left = (uint8_t)((value & 0x7Fu) + 1u);
        if ((value & 0x80u) == 0u && h->on_hblank) {
            h->on_hblank = 0u;
            break;
        }
        h->on = (uint8_t)((value & 0x80u) == 0u);
        h->on_hblank = (uint8_t)((value & 0x80u) != 0u);
        break;
    }
}

/* The byte the transfer reads at addr: ROM, cartridge RAM and WRAM
 * answer, through the external bus as the OAM DMA's reads do; any other
 * source, VRAM and $F000 and above, reads the data bus as it stands
 * (GB_hdma_run, memory.c:1934-1941). Both are read at ppu_tick, the time
 * the bus has run to, not at ticks: the fetch's 4 T-cycles are still
 * owed (gb_bus_stall), as SameBoy reads with its own still pending
 * (sm83_cpu.c:1704-1706), so the data bus has not yet reached ticks. */
static uint8_t hdma_source(gb_core_t *gb, uint16_t addr)
{
    if (addr < 0x8000u || (addr & 0xE000u) == 0xA000u
        || (addr & 0xE000u) == 0xC000u)
        return source_read(gb, addr, gb->ppu_tick);
    return gb_ext_bus_at(gb, gb->ppu_tick);
}

/* SameBoy's GB_hdma_run (memory.c:1919-1983), which GB_cpu_run calls
 * right after an opcode's fetch while a transfer is on (sm83_cpu.c:
 * 1704-1706): the CPU waits 2 T-cycles, then each byte is read, 2 more
 * pass and it is written to the CPU's VRAM bank, bits 12-0 of the
 * destination; after each block of 16 the transfer ends if no block is
 * left, or if the destination wrapped to $0000. In single speed 2 more
 * T-cycles end it, so n blocks hold the CPU 8n + 1 M-cycles (Pan Docs,
 * "LCD VRAM DMA Transfers": 8 M-cycles a block). The bus runs that time
 * with the fetch's own 4 T-cycles still owed, as SameBoy leaves them
 * pending (gb_bus_stall). Double speed's 4 T-cycles a byte, with no
 * last wait, are step 12's. */
void gb_hdma_run(gb_core_t *gb)
{
    gb_hdma *h = &gb->dma.hdma;
    uint16_t bank = (uint16_t)(gb->cgb.vram_bank * 0x2000u);

    gb_bus_stall(gb, 2u);
    while (h->on) {
        uint8_t byte = hdma_source(gb, h->src);

        h->src = (uint16_t)(h->src + 1u);
        gb_bus_stall(gb, 2u);
        gb->vram[bank + (h->dest & 0x1FFFu)] = byte;
        h->dest = (uint16_t)(h->dest + 1u);
        if ((h->dest & 0xFu) == 0u
            && (--h->steps_left == 0u || h->dest == 0u)) {
            h->on = 0u;
            h->on_hblank = 0u;
        }
    }
    gb_bus_stall(gb, 2u);
}
