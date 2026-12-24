/*
 * model.h - the model names the test benches take (docs/research/
 * phase-12.md, D7, D15; phase-13.md, D4, D12; phase-15.md, D3, D11;
 * phase-16.md, D2).
 *
 * gb-romtest, tools/sameboy-compare and the SDL3 frontend's headless mode
 * take --model with one name: dmg-0, dmg-a, dmg-b, dmg-c, mgb, mgl, sgb,
 * sgb-ntsc, sgb-pal, sgb2, cgb-0, cgb-a, cgb-b, cgb-c, cgb-d, cgb-e or
 * agb-a. The
 * DMG-A is the DMG-B, the Game Boy Light is the MGB and the SGB is the one
 * on an NTSC Super NES, so the three aliases parse to the model they
 * name. There is no plain "cgb": a Game Boy Color is
 * always one of its revisions.
 *
 * Like script.h it does not include gb/gb.h, whose names clash with
 * SameBoy's in tools/sameboy-compare (both have a GB_MODEL_DMG_B):
 * rt_model is the benches' own, and each side maps it to its core's.
 */
#ifndef GB_BENCH_MODEL_H
#define GB_BENCH_MODEL_H

typedef enum rt_model {
    RT_MODEL_NONE = 0, /* not a model: an unknown name */
    RT_MODEL_DMG_0,
    RT_MODEL_DMG_B,
    RT_MODEL_DMG_C,
    RT_MODEL_MGB,
    RT_MODEL_SGB, /* on an NTSC Super NES */
    RT_MODEL_SGB_PAL,
    RT_MODEL_SGB2,
    RT_MODEL_CGB_0,
    RT_MODEL_CGB_A,
    RT_MODEL_CGB_B,
    RT_MODEL_CGB_C,
    RT_MODEL_CGB_D,
    RT_MODEL_CGB_E,
    RT_MODEL_AGB_A /* a Game Boy Advance running a GB or CGB cartridge */
} rt_model;

/* The names --model takes, for a usage line. */
#define RT_MODEL_NAMES                                                         \
    "dmg-0|dmg-a|dmg-b|dmg-c|mgb|mgl|sgb|sgb-ntsc|sgb-pal|sgb2|cgb-0|cgb-a"    \
    "|cgb-b|cgb-c|cgb-d|cgb-e|agb-a"

/* The model a name stands for, or RT_MODEL_NONE. Names are lower case. */
rt_model rt_model_parse(const char *name);

/* The model's own name (never an alias), or NULL for RT_MODEL_NONE. */
const char *rt_model_name(rt_model model);

/* Whether the model is a Game Boy Color, or an AGB, which is one: its pictures
 * are 15-bit colours, not shades (phase-15.md, D10). */
int rt_model_is_cgb(rt_model model);

/* The gb-c core's gb_model for the model, as an int so that this header
 * needs no gb/gb.h; 0, which is never a gb_model, for RT_MODEL_NONE. */
int rt_model_core(rt_model model);

#endif /* GB_BENCH_MODEL_H */
