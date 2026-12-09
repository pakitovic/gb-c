/*
 * rewind.h - the rewind buffer: the states of the last frames, each frame
 * stored as a difference from its key frame, as SameBoy's Core/rewind.c
 * does (docs/research/phase-9.md, P3, D18, D31).
 *
 * A state is an opaque run of bytes of a fixed size (the loop's snapshot:
 * the core's bytes and the frontend's shadow of them, loop.h). A sequence
 * is one key frame, stored whole, followed by up to GBF_REWIND_PER_KEY
 * frames stored as differences from that key (SameBoy's
 * GB_REWIND_FRAMES_PER_KEY, Core/gb.h:49). A difference is SameBoy's
 * state_compress() written in portable C: runs of bytes equal to the key
 * alternating with runs of bytes that differ, starting with an equal run;
 * each run is a 16-bit count, low byte first, and a differing run is
 * followed by its bytes. A run longer than 65,535 bytes is split by an
 * empty run of the other kind. So any frame is rebuilt from its key in one
 * step. A frame whose difference would be no smaller than the state
 * itself starts a new sequence instead (SameBoy has no such case; it only
 * bounds the memory a frame takes).
 *
 * Memory is one block the caller allocates once (the frontend may call
 * malloc() at start-up, D15): the buffer keeps its records in it as a
 * ring, and drops the oldest whole sequence when a new frame needs the
 * room or the frame count reaches its limit. Nothing is written to disk:
 * the states are valid only in the running binary (D5).
 *
 * Portable C17, no malloc, no global state (AGENTS.md).
 */
#ifndef GBF_REWIND_H
#define GBF_REWIND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_REWIND_PER_KEY 255u

/* One stored frame. */
typedef struct gbf_rewind_record {
    size_t offset; /* into the data area */
    size_t length;
    uint32_t seq; /* 0 for a key frame, else its place after the key */
} gbf_rewind_record;

/* Private: of known size so that the caller allocates it. */
typedef struct gbf_rewind {
    gbf_rewind_record *records; /* a ring of max_frames */
    uint8_t *data;              /* the records' bytes, a ring */
    uint8_t *scratch;           /* state_size bytes: a difference built */
    size_t data_size;
    size_t state_size;
    size_t max_frames;
    size_t first; /* oldest record */
    size_t count;
} gbf_rewind;

/* Bytes of memory gbf_rewind_init() needs for max_frames records of
 * states of state_size bytes, besides the room for the frames: the index
 * and a scratch state. */
size_t gbf_rewind_overhead(size_t state_size, size_t max_frames);

/* Sets up rw in memory of memory_size bytes, aligned as malloc() aligns
 * it, for states of state_size bytes and at most max_frames frames.
 * Returns 0, or -1 when the memory cannot hold the overhead and one whole
 * state, or a size is 0. */
int gbf_rewind_init(gbf_rewind *rw, void *memory, size_t memory_size,
                    size_t state_size, size_t max_frames);

/* Drops every frame. */
void gbf_rewind_clear(gbf_rewind *rw);

/* Frames stored. */
size_t gbf_rewind_count(const gbf_rewind *rw);

/* Stores state (state_size bytes) as the newest frame, dropping the
 * oldest sequences as needed. */
void gbf_rewind_push(gbf_rewind *rw, const uint8_t *state);

/* Rebuilds the newest frame into state (state_size bytes) and drops it.
 * Returns 1, or 0 when the buffer is empty. */
int gbf_rewind_pop(gbf_rewind *rw, uint8_t *state);

#ifdef __cplusplus
}
#endif

#endif /* GBF_REWIND_H */
