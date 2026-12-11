/*
 * loop.h - the frontend's loop with no SDL (docs/research/phase-9.md, P1,
 * P2, P3, D12, D18, D19, D20, D24).
 *
 * The loop owns a core, the output module (include/gb/gb_audio.h) and the
 * rewind buffer (rewind.h), and talks to its host through gbf_host: an
 * audio queue it can measure and fill, and a few hooks. The SDL3 layer is
 * one host (phase 9, sixth step); the headless executable (headless.c) is
 * another, with a queue that never fills and hooks that hash.
 *
 * Time: the core never paces itself (AGENTS.md, rule 7). gbf_loop_pace()
 * runs whole frames while the host's audio queue holds less than its
 * target, so the audio device is the only clock (D6, D19). Fast forward
 * runs the same core and thins the audio as SameBoy's SDL frontend does
 * (SDL/main.c:820-845): of each eighth of a second of samples it keeps the
 * first share, 1/speed with a cap or a half without one.
 *
 * Rewind (D18): after every frame the loop stores a snapshot, the core's
 * gb_core_size() bytes followed by the loop's shadow of what the core
 * reported (the seven mixer values, the rumble line) and the host's own
 * bytes (gbf_host.extra_size; the headless mode keeps its input script and
 * hashes there). A restore copies the core's bytes back, then lends the
 * framebuffer and the callbacks again and sets the hidden layers again,
 * which live in gb_core_t but are not emulated state (D16). The joypad is
 * the core's own state and comes back with it; the host sets the buttons
 * it holds before the next frame, as it does every frame.
 *
 * The output module only moves forward in time, and a restore moves the
 * core's clock back, so the module runs on a timeline of the loop's own:
 * the core's clock plus an offset that grows by what each restore (and
 * each reset) went back. After a restore the loop feeds the module the
 * restored mixer values that differ from what it last fed it, at the
 * current timeline clock, so the sound stays continuous and the core's
 * next changes are relative to the values it holds again.
 *
 * Pixels the core never writes in a frame keep GBF_PIXEL_UNWRITTEN, as
 * gb-romtest's buffers do (tools/gb-romtest/detect.c), so the headless
 * hashes match gb-romtest's; the picture shows them as an LCD that is off
 * (picture.h).
 *
 * C17 under the core's rules (AGENTS.md), but for the memory the host
 * allocates once at start-up and lends to gbf_loop_init() (D15).
 */
#ifndef GBF_LOOP_H
#define GBF_LOOP_H

#include "rewind.h"

#include "gb/gb.h"
#include "gb/gb_audio.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_PIXEL_UNWRITTEN ((gb_pixel)0xFFFFu)

/* D19: the output module's rate, the default queue the loop keeps filled
 * and the most it lets wait (SameBoy's eighth of a second, SDL/main.c:838), in
 * stereo sample frames. */
#define GBF_AUDIO_RATE   48000u
#define GBF_AUDIO_TARGET 2048u
#define GBF_AUDIO_CAP    6000u
#define GBF_AUDIO_BLOCK  (GBF_AUDIO_RATE / 8u)
#define GBF_AUDIO_CHUNK  2048u /* samples handed to the host at once */

/* Fast forward (D13, D19): off, capped at x2 or x4, or uncapped. */
#define GBF_FAST_OFF      0u
#define GBF_FAST_UNCAPPED 255u

/* Rumble share of a frame: 0 off to GBF_RUMBLE_FULL always on (D24). */
#define GBF_RUMBLE_FULL 65536u

/* The loop's shadow in a snapshot: the seven mixer values and the rumble
 * line. */
#define GBF_SHADOW_SIZE (GB_AUDIO_WHAT_COUNT + 1u)

typedef struct gbf_host {
    void *user;
    /* Stereo sample frames waiting in the host's audio queue. */
    size_t (*audio_queued)(void *user);
    /* Appends frames stereo sample frames, left then right. May be NULL:
     * the samples are dropped. */
    void (*audio_push)(void *user, const int16_t *samples, size_t frames);
    /* A frame ended: pixels holds it (GB_SCREEN_WIDTH x GB_SCREEN_HEIGHT),
     * valid until the next frame ends. May be NULL. */
    void (*frame)(void *user, const gb_pixel *pixels);
    /* Every change the core reports (gb_callbacks.audio), with the core's
     * own clock, before the loop feeds it to the output module. May be
     * NULL. */
    void (*audio_change)(void *user, uint64_t clock, gb_audio_what what,
                         uint8_t value);
    /* The core fetched opcode at pc (gb_callbacks.instruction). May be
     * NULL. */
    void (*instruction)(void *user, uint16_t pc, uint8_t opcode);
    /* When set, the loop runs a frame one instruction at a time and calls
     * this at each boundary, before the instruction, with the address the
     * CPU fetches next and the core's clock count; it returns 1 and the
     * buttons in *pressed to change the joypad there, else 0. The input
     * script of the headless mode lands this way, at the boundary
     * gb-romtest lands it (D20). */
    int (*boundary)(void *user, uint16_t pc, uint64_t clock, uint8_t *pressed);
    /* The motor's share of the frame just run, 0 to GBF_RUMBLE_FULL, after
     * every frame once the ROM has driven the motor (D24): a cartridge
     * with no motor never calls it. May be NULL. */
    void (*rumble)(void *user, uint32_t share);
    /* The host's own bytes in a snapshot: save_extra writes extra_size
     * bytes, load_extra reads them back after a restore. extra_size 0 and
     * NULL functions when there are none. */
    size_t extra_size;
    void (*save_extra)(void *user, uint8_t *bytes);
    void (*load_extra)(void *user, const uint8_t *bytes);
    /* The model the core is set up as at first. 0, which is never a
     * gb_model, stands for the DMG-B, so a host that names none keeps it
     * (docs/research/phase-12.md, D7, D23). gbf_loop_set_model() changes
     * it later. */
    gb_model model;
} gbf_host;

/* Private: of known size so that the host allocates it. */
typedef struct gbf_loop {
    gb_core_t *gb;
    gb_model model;      /* the model the core is set up as */
    gb_model next_model; /* the model of the next load */
    gbf_host host;
    gb_callbacks callbacks;
    gb_audio_t audio;
    gbf_rewind rewind;
    uint8_t *snapshot; /* gbf_loop_snapshot_size() bytes */
    size_t core_size;
    gb_pixel frames[3][GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    unsigned drawing, complete; /* indices into frames */
    unsigned frames_seen;       /* complete frames so far, up to 2 */
    int frame_ended;            /* a frame ended in the current step */
    uint64_t offset;            /* timeline = core clock + offset */
    uint8_t reported[GB_AUDIO_WHAT_COUNT]; /* as the core last reported */
    uint8_t fed[GB_AUDIO_WHAT_COUNT];      /* as last fed to the module */
    int16_t samples[GBF_AUDIO_CHUNK * 2u];
    size_t sample_count; /* stereo frames in samples */
    uint32_t block_pos;  /* sample frames into the eighth-second block */
    size_t audio_target; /* GBF_AUDIO_TARGET unless set */
    size_t audio_cap;    /* GBF_AUDIO_CAP unless set */
    uint8_t fast;        /* GBF_FAST_* or the speed cap */
    int rewinding;
    uint8_t paused; /* GBF_PAUSE_* reasons holding the loop */
    uint8_t layers; /* gb_set_hidden_layers() */
    int rumble_on;
    int rumble_seen;        /* the motor has run since the ROM was loaded */
    uint64_t rumble_last;   /* clock the share was counted to */
    uint64_t rumble_clocks; /* clocks on in the frame */
    int rewind_enabled;
} gbf_loop;

/* Bytes of a snapshot for a host with extra_size bytes of its own. */
size_t gbf_loop_snapshot_size(size_t extra_size);

/* Sets up l with core_memory (gb_core_size() bytes, aligned as malloc()
 * aligns it) and, when rewind_memory is not NULL, a rewind buffer of
 * rewind_size bytes for at most rewind_frames frames, followed by a
 * snapshot buffer (so rewind_size must also hold
 * gbf_loop_snapshot_size()). host is copied. Returns 0, or -1 when the
 * host has no audio_queued, the core does not run host->model, the core
 * or the output module refuses to start, or the rewind memory is too
 * small. */
int gbf_loop_init(gbf_loop *l, void *core_memory, const gbf_host *host,
                  void *rewind_memory, size_t rewind_size,
                  size_t rewind_frames);

/* Loads a ROM (lent: it must outlive the loop's use of it) and an
 * optional boot ROM (copied), then resets: the core starts at clock 0 and
 * the rewind buffer is empty, and the player's pause is lifted, as by
 * gbf_loop_reset(). The core is first set up as the model of
 * gbf_loop_set_model(), when that is not the one it runs. Returns the
 * core's status; on any error the loop is left as it was, the previous
 * ROM still running as the model it ran. */
gb_status gbf_loop_load(gbf_loop *l, const uint8_t *rom, size_t rom_size,
                        const uint8_t *boot_rom, size_t boot_size);

/* The model of the next gbf_loop_load() (docs/research/phase-12.md, D23).
 * The model is state the core holds from gb_init() on, so another model
 * is another core: it starts with the load, never under a running game,
 * and gbf_loop_reset() alone keeps the model. A host that wants a reset
 * to take the model loads the same ROM again, with that model's boot ROM
 * and the cartridge's .sav, which only it holds. The rewind buffer is
 * emptied by the load, so no frame of the other model is gone back to;
 * a save state of another model is refused by the core
 * (gbf_loop_load_state()). Returns 0, or -1 for a model the player does
 * not offer (model.h), which changes nothing. */
int gbf_loop_set_model(gbf_loop *l, gb_model model);

/* The model the core is set up as. */
gb_model gbf_loop_model(const gbf_loop *l);

/* Loads a save state (gb_load_state(), the core's own bytes, without the
 * envelope) taken with the ROM that is loaded, and restores it as a rewind
 * does: lends the framebuffer, the callbacks and the hidden layers again,
 * keeps the audio timeline moving forward and feeds the output module the
 * mixer values that differ, read from the core with gb_mixer_value(), as
 * the motor line with gb_motor_line() (docs/research/phase-11.md, D6,
 * D19). The rewind buffer is kept, as SameBoy keeps its own
 * (Core/save_state.c, GB_rewind_invalidate_for_backstepping()). Returns
 * the core's status; on any error the loop is left as it was. A state is
 * taken between frames (gb_save_state() on gbf_loop_core(), D11). */
gb_status gbf_loop_load_state(gbf_loop *l, const uint8_t *state, size_t size);

/* The core, for the host's own calls (the joypad, the .sav). */
gb_core_t *gbf_loop_core(gbf_loop *l);

/* gb_reset(), keeping the audio timeline moving forward; lifts the
 * player's pause (GBF_PAUSE_USER), not the menu's or the dialog's. */
void gbf_loop_reset(gbf_loop *l);

/* gbf_loop_reset() with the boot ROM given (copied), or none for NULL: a
 * host calls it for the user's reset, so the reset takes the boot ROM
 * the settings name then, as SameBoy's reset reads its boot ROM anew
 * (GB_reset() calls the boot ROM load callback, Core/gb.c, request_boot_
 * rom()). Returns GB_OK, or GB_ERR_BAD_ROM for a boot ROM of another
 * size, which resets nothing. */
gb_status gbf_loop_reset_boot(gbf_loop *l, const uint8_t *boot_rom,
                              size_t boot_size);

/* Runs one frame, hands its samples to the host and stores a snapshot.
 * Returns the clocks run. */
uint32_t gbf_loop_frame(gbf_loop *l);

/* Paced: when rewinding, goes back one frame (two with fast forward)
 * and runs one, as SameBoy's loop: the first call shows the present
 * again, each later one the frame before the last shown (two before); otherwise
 * runs frames while the host's queue holds less than its target, or any
 * frame with uncapped fast forward, at most max_frames. Returns the frames run:
 * 0 when paused or when the rewind buffer is empty. */
unsigned gbf_loop_pace(gbf_loop *l, unsigned max_frames);

/* Goes back frames frames: restores the state stored that many frames
 * before the last one and drops the newer ones. Returns the frames gone
 * back, fewer when the buffer holds fewer. */
unsigned gbf_loop_rewind(gbf_loop *l, unsigned frames);

/* The last complete frame and the one before it (NULL until there is
 * one), for the picture (picture.h). */
const gb_pixel *gbf_loop_picture(const gbf_loop *l);
const gb_pixel *gbf_loop_previous_picture(const gbf_loop *l);

void gbf_loop_set_joypad(gbf_loop *l, uint8_t pressed);
/* The queue the loop keeps filled and the most it lets wait, in stereo
 * sample frames; settings of the file (D19). A cap less than
 * GBF_AUDIO_CHUNK above the target is raised to that, or the queue could
 * never reach the target. */
void gbf_loop_set_audio_queue(gbf_loop *l, size_t target, size_t cap);
void gbf_loop_set_fast_forward(gbf_loop *l, uint8_t speed);
void gbf_loop_set_rewinding(gbf_loop *l, int on);
/* The reasons the loop can be paused for, each set and cleared on its
 * own; the loop runs no frame while any is set. The open dialog pauses as
 * SameBoy's modal dialog stops its loop. */
#define GBF_PAUSE_USER   0x01u /* the pause hotkey */
#define GBF_PAUSE_MENU   0x02u
#define GBF_PAUSE_DIALOG 0x04u /* the dialog that opens a ROM */
void gbf_loop_set_paused(gbf_loop *l, uint8_t reason, int on);
/* Whether reason holds the loop: the host's only copy of the player's
 * pause, so a reset or a load that lifts it shows at once. */
int gbf_loop_paused(const gbf_loop *l, uint8_t reason);
void gbf_loop_set_hidden_layers(gbf_loop *l, uint8_t layers);
/* Mutes channels in the output module from the current clock (D17). */
void gbf_loop_set_muted(gbf_loop *l, uint8_t channels);

/* The audio timeline's clock: the core's clock plus the offset. */
uint64_t gbf_loop_timeline(const gbf_loop *l);

#ifdef __cplusplus
}
#endif

#endif /* GBF_LOOP_H */
