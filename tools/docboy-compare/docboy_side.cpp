/*
 * docboy_side.cpp - docboy as one side of tools/docboy-compare. See
 * docboy_side.h.
 *
 * C++17, like docboy (AGENTS.md, rule 9: tools only). Nothing of docboy is
 * copied here: its core is built from the pinned commit and driven one
 * M-cycle at a time with Core::cycle(), the call docboy's own frontends
 * make. The CPU's registers and the MMU's debug read are private; docboy
 * opens them to a class template named Runner when ENABLE_TESTS is defined
 * (docboy/common/macros.h, TESTABLE_CLASS), which is how this file reads
 * them. If a new pinned commit renames a member, the build fails, never a
 * silent wrong value.
 *
 * When an entry is taken. docboy's CPU runs one micro-operation at T0 of
 * every M-cycle (Cpu::tick_microop, docboy/cpu/cpu.cpp). A fetch
 * micro-operation sets Cpu::fetching and reads the opcode; at T0 of the
 * next M-cycle tick_microop takes the opcode it read and runs its first
 * micro-operation, unless the CPU is halted (nothing runs) or an interrupt
 * is served instead (the opcode is dropped for the dispatch, Cpu::
 * serve_interrupt). So the opcode fetch M-cycle has ended, the point of an
 * entry, right before the M-cycle whose T0 starts that opcode. The state is
 * therefore snapshotted before every M-cycle that begins with a fetch
 * pending, and kept as an entry if that M-cycle started the opcode: its
 * micro-operation selector then points past the opcode's first one. Only
 * T0 moves the selector, HALT state and fetch flag, so looking after the
 * whole M-cycle sees the same as looking right after T0.
 *
 * The opcode's address. A fetch increments PC at once (Idu::increment),
 * except HALT's when HALT is not entered (the HALT bug, Cpu::halt_m0), so
 * the address is PC - 1, or PC after such a HALT. It is taken when the
 * fetch is issued, before the instruction it starts can move PC.
 */
/* script.h is C with no linkage guard of its own; included first, so
 * docboy_side.h's own include of it is skipped. */
extern "C" {
#include "script.h"
}
#include "docboy_side.h"

#include "docboy/core/core.h"
#include "docboy/gameboy/gameboy.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>

extern "C" const char gbdc_docboy_commit[] = GBDC_DOCBOY_COMMIT;

namespace
{

constexpr uint64_t CLOCK_HZ = 4194304u; /* Pan Docs, "Timing" */
/* One frame: 154 lines of 456 dots (Pan Docs, "Rendering overview"). */
constexpr uint64_t CLOCKS_PER_FRAME = 154u * 456u;
constexpr uint64_t LCD_ON_BOUNDARY = 10u * 456u;
/* As sameboy-compare: the first entry waits for the whole boot ROM. */
constexpr uint64_t DEFAULT_BUDGET = CLOCK_HZ * 10u;
constexpr uint8_t OPCODE_HALT = 0x76;
constexpr uint16_t CARTRIDGE_ENTRY = 0x0100;

struct Tag {
};

} // namespace

/* The class docboy befriends under ENABLE_TESTS (TESTABLE_CLASS). */
template <typename T> class Runner;

template <> class Runner<Tag>
{
  public:
    static bool fetching(const Cpu &cpu)
    {
        return cpu.fetching;
    }

    /* The opcode a fetch read, once its M-cycle has ended. */
    static uint8_t fetched_opcode(const Cpu &cpu)
    {
        return cpu.io.data;
    }

    /* The selector points past the first micro-operation of `opcode`:
     * tick_microop has just started that opcode. */
    static bool started(const Cpu &cpu, uint8_t opcode)
    {
        return cpu.instruction.microop.selector == &cpu.instructions[opcode][1];
    }

    static void registers(const Cpu &cpu, gbsc_entry *e)
    {
        e->a = static_cast<uint8_t>(cpu.af >> 8);
        e->f = static_cast<uint8_t>(cpu.af & 0xFFu);
        e->b = static_cast<uint8_t>(cpu.bc >> 8);
        e->c = static_cast<uint8_t>(cpu.bc & 0xFFu);
        e->d = static_cast<uint8_t>(cpu.de >> 8);
        e->e = static_cast<uint8_t>(cpu.de & 0xFFu);
        e->h = static_cast<uint8_t>(cpu.hl >> 8);
        e->l = static_cast<uint8_t>(cpu.hl & 0xFFu);
        e->sp = cpu.sp;
    }

    /* What the CPU would read at `address`, without side effects: the debug
     * read of the bus the CPU's accesses are routed to (boot ROM included
     * until it is unmapped). */
    static uint8_t peek(const Mmu &mmu, uint16_t address)
    {
        return mmu.bus_accessors[Device::Cpu][address].read_bus(address);
    }
};

using Access = Runner<Tag>;

struct gbdc_docboy {
    std::unique_ptr<GameBoy> gb;
    std::unique_ptr<Core> core;
    uint64_t clocks{}; /* T-cycles since power-on */
    uint64_t origin{}; /* T-cycles at the start of the $0100 fetch */
    uint64_t budget{DEFAULT_BUDGET};
    uint64_t since_boundary{}; /* T-cycles since the last frame boundary */
    uint16_t fetch_address{};
    bool from_power_on{};
    bool handed_off{};
    bool has_script{};
    rt_script script{};
};

namespace
{

/* GB_BUTTON_* bit (gb/gb.h, script.h) to docboy's key. */
constexpr Joypad::Key KEYS[8] = {
    Joypad::Key::Right,  Joypad::Key::Left,  Joypad::Key::Up,
    Joypad::Key::Down,   Joypad::Key::A,     Joypad::Key::B,
    Joypad::Key::Select, Joypad::Key::Start,
};

/* A fetch was issued at `pc` in the M-cycle that started at `clock`: lands
 * the inputs due by then. */
void land_inputs(gbdc_docboy *d, uint16_t pc, uint64_t clock)
{
    if (!d->has_script || !rt_script_boundary(&d->script, pc, clock)) {
        return;
    }
    for (unsigned i = 0; i < 8u; i++) {
        d->core->set_key(KEYS[i], ((d->script.pressed >> i) & 1u) != 0u
                                      ? Joypad::KeyState::Pressed
                                      : Joypad::KeyState::Released);
    }
}

/* One M-cycle, keeping track of the address of the latest fetch. */
void cycle(gbdc_docboy *d)
{
    Cpu &cpu = d->gb->cpu;
    const bool halted_before = cpu.halted;

    d->core->cycle();
    d->clocks += 4u;

    /* A fetch was issued in this M-cycle unless the CPU stayed halted
     * through it (it then keeps the fetch HALT issued). */
    if (Access::fetching(cpu) && !(halted_before && cpu.halted)) {
        const bool halt_bug = Access::started(cpu, OPCODE_HALT) && !cpu.halted;
        d->fetch_address =
            halt_bug ? cpu.pc : static_cast<uint16_t>(cpu.pc - 1u);
        land_inputs(d, d->fetch_address, d->clocks - 4u);
    } else if (cpu.halted || d->gb->stop_controller.stopped) {
        /* No fetch is issued while halted or stopped, but gb-c's side
         * takes inputs at every step then, and a button is what ends
         * STOP: land them at every M-cycle, at the PC the next fetch
         * will read. */
        land_inputs(d, cpu.pc, d->clocks - 4u);
    }
}

void capture(gbdc_docboy *d, gbsc_entry *e)
{
    const uint16_t pc = d->fetch_address;

    Access::registers(d->gb->cpu, e);
    e->pc = pc;
    for (unsigned i = 0; i < 4u; i++) {
        e->pcmem[i] = Access::peek(d->gb->mmu, static_cast<uint16_t>(pc + i));
    }
    e->cy = d->clocks;
}

} // namespace

extern "C" gbdc_docboy *gbdc_docboy_new(const char *boot_rom_path,
                                        const char *rom_path)
{
    try {
        auto d = std::make_unique<gbdc_docboy>();
        d->gb = std::make_unique<GameBoy>();
        d->core = std::make_unique<Core>(*d->gb);

        /* The LCD's colours are the shades themselves, so the picture is
         * read back as 0 (white) to 3 (black); the blank LCD is white. */
        Appearance appearance{};
        appearance.default_color = 0;
        for (uint16_t i = 0; i < Appearance::NUM_COLORS; i++) {
            appearance.palette[i] = i;
        }
        d->gb->lcd.set_appearance(appearance);

        d->core->load_boot_rom(boot_rom_path);
        d->core->load_rom(rom_path); /* resets: power-on with the boot ROM */
        return d.release();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "docboy-compare: docboy refused the ROMs: %s\n",
                     e.what());
        return nullptr;
    }
}

extern "C" void gbdc_docboy_free(gbdc_docboy *d)
{
    delete d;
}

extern "C" void gbdc_docboy_set_from_power_on(gbdc_docboy *d)
{
    d->from_power_on = true;
}

extern "C" void gbdc_docboy_set_script(gbdc_docboy *d, const rt_script *script)
{
    d->script = *script;
    d->has_script = true;
}

extern "C" void gbdc_docboy_set_budget(gbdc_docboy *d, uint64_t budget)
{
    d->budget = budget;
}

extern "C" int gbdc_docboy_next(void *ctx, gbsc_entry *out)
{
    auto *d = static_cast<gbdc_docboy *>(ctx);
    Cpu &cpu = d->gb->cpu;
    const uint64_t start = d->clocks;

    try {
        for (;;) {
            if (d->clocks - start > d->budget) {
                return GBSC_NEXT_END;
            }

            /* The state at the end of the M-cycle that may have been an
             * opcode fetch; kept if the next M-cycle starts the opcode. */
            const bool pending = Access::fetching(cpu);
            const uint8_t opcode = Access::fetched_opcode(cpu);
            const bool halted_before = cpu.halted;
            gbsc_entry e{};
            if (pending) {
                capture(d, &e);
            }

            cycle(d);

            /* A CPU halted through the whole M-cycle started nothing, even
             * if its selector still points into HALT and the pending
             * opcode is another HALT. */
            if (!pending || (halted_before && cpu.halted)
                || !Access::started(cpu, opcode)) {
                continue;
            }
            /* The boot ROM is 256 bytes, so the first fetch at $0100 is the
             * handoff to the cartridge. */
            if (!d->handed_off && e.pc == CARTRIDGE_ENTRY) {
                d->handed_off = true;
                if (!d->from_power_on) {
                    d->origin = e.cy - 4u;
                }
            }
            if (!d->handed_off && !d->from_power_on) {
                continue;
            }
            e.cy -= d->origin;
            *out = e;
            return GBSC_NEXT_ENTRY;
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "docboy-compare: docboy stopped: %s\n", e.what());
        return GBSC_NEXT_ERROR;
    }
}

extern "C" int gbdc_docboy_frame(gbdc_docboy *d, uint8_t *shades)
{
    Ppu &ppu = d->gb->ppu;
    const uint64_t start = d->clocks;

    /* Frame boundaries follow gb.h's vblank callback, itself SameBoy's
     * (src/core/ppu.c, end_frame and its callers), so frame N is the same
     * frame on both sides: the PPU entering VBlank; with the LCD off, one
     * frame's clocks after the last boundary; and when the LCD is turned
     * on more than 10 lines' clocks after the last boundary. This is how
     * frames are handed to a frontend, not emulation. */
    try {
        for (;;) {
            const bool on_before = ppu.lcdc.enable;
            const bool vblank_before =
                on_before && ppu.stat.mode == Specs::Ppu::Modes::VBLANK;

            if (d->clocks - start > d->budget) {
                return -1;
            }
            cycle(d);
            d->since_boundary += 4u;
            if (!ppu.lcdc.enable) {
                if (d->since_boundary >= CLOCKS_PER_FRAME) {
                    d->since_boundary -= CLOCKS_PER_FRAME;
                    break;
                }
            } else if (!on_before) {
                if (d->since_boundary > LCD_ON_BOUNDARY) {
                    d->since_boundary = 0;
                    break;
                }
            } else if (!vblank_before
                       && ppu.stat.mode == Specs::Ppu::Modes::VBLANK) {
                d->since_boundary = 0;
                break;
            }
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "docboy-compare: docboy stopped: %s\n", e.what());
        return -1;
    }

    const PixelRgb565 *pixels = d->gb->lcd.get_pixels();
    for (unsigned i = 0; i < Lcd::PIXEL_COUNT; i++) {
        shades[i] = static_cast<uint8_t>(pixels[i] & 3u);
    }
    return 0;
}
