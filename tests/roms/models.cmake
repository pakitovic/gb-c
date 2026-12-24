# Models in the ROM test lists (docs/research/phase-12.md, M6, D21, D24;
# docs/research/phase-13.md, D3, D12; docs/research/phase-15.md, D3, D11;
# cmake/GbRomTest.cmake, "Models").
#
# A test whose reference was verified on other models than the DMG-B names
# them with MODELS and is registered once more for each, as <name>@<model>,
# a gate test of the phase that brought the model (12, 13 for the SGBs,
# 15 for the CGBs). Which suites name which models:
#
#   - Mooneye: the suffix says where a test passes. No suffix or -GS runs
#     on the DMG-0, the DMG-C, the MGB and the SGB too; -dmgABC on the
#     DMG-C; -dmgABCmgb on the DMG-C and the MGB (mooneye.cmake,
#     gb_mooneye_test()). The -dmg0, -mgb, -sgb and -sgb2 tests run on
#     that model only, and the -S tests on the SGB and the SGB2.
#   - The SGB's tests run on the SGB on an NTSC Super NES, never on the
#     SGB2 or the PAL one, but where the gate or the held-out list names
#     them (phase-13.md, D3, D24).
#   - References taken on a DMG-C (AGE, Mealybug's *_dmg_blob.png, c-sp's
#     Blargg pictures): on the DMG-C too, and on the DMG-B as before.
#   - dmg-acid2: every model, the SGB among them.
#   - Suites of an unknown revision (gbmicrotest, Gambatte, docboy): the
#     DMG-B only, with MODELS. Gambatte's 16 pictures that gb-c's DMG-C
#     passes are registered apart on it too, outside any gate
#     (gambatte.cmake).
#   - The CGB's six models, cgb-0, cgb-a, cgb-b, cgb-c, cgb-d and cgb-e
#     (phase-15.md, D11): Mooneye's -C, -cgb and -cgbABCDE tests and its
#     tests with no suffix on all six, boot_div-cgb0 on the CGB-0 alone;
#     AGE by its suffix, cgbE, cgbBC or cgbBCE, and on the CGB-D where
#     SameBoy's D passes; Mealybug's _cgb_c pictures on the CGB-C and its
#     _cgb_d ones on the CGB-D, and on the CGB-E where SameBoy's E gives
#     the D's picture; SameSuite by its suffix, and with none on the
#     CGB-D and E; Blargg, the acid tests and daid's on the CGB-E
#     (cgb.cmake); MagenTests' wait for the steps of their mechanisms
#     (phase-15.md, "Step 1 as built, second part"). A picture of a CGB
#     is compared in colours (COLOURS), so a test with a DMG picture is
#     registered apart for a CGB model, never through MODELS.
#
#   - The AGB-A, agb-a (docs/research/phase-16.md, D6): Mooneye's tests
#     with no suffix, -C and -A; AGE's of the CGB-E and SameSuite's with no
#     suffix where SameBoy's AGB passes them, three of AGE's where it does
#     not (cgb.cmake), and SameSuite's -A one; Gambatte's 17
#     _gba.png pictures (agb.cmake says where each is); and AntonioND's
#     ROMs by their dumps of a GBA or a GBA SP (gbc-hw-tests.cmake), three
#     of them on the CGB-D too, by their dumps of a GBC.
#
# GB_ROM_PENDING_MODELS: the models the core does not run yet. gb_init()
# refuses them, so every gate test of theirs is pending: it passes only
# on the tool's report of that refusal (GB_MODEL_REFUSED,
# cmake/GbRomTest.cmake), so a usage error, a crash or a hang stays red.
# The change that lands a model in the core removes it from this list in
# the same commit and names in GB_ROM_PENDING the tests of it whose
# mechanism is still to come. A test the dossier keeps failing on a model
# (D18's three on the DMG-C) is never left pending, since GB_ROM_PENDING
# is empty when the phase closes: its list registers it apart for that
# model with its own EXPECT (GB_ROM_MODEL_OWN, below).
#
# Phase 12 started with its three models pending (phase-12.md, D17, first
# step): the tools took --model and the lists named the models, but the
# core held a DMG-B only. The third step landed the DMG-0, whose gate
# tests all pass with it, so none of them moved to GB_ROM_PENDING. The
# fifth landed the DMG-C (D13): its two tests of the first pixel of a
# line waited in GB_ROM_PENDING for that mechanism, which the sixth step
# landed (D19), and D18's three are registered EXPECT fail by their lists.
# The fourth landed the MGB, whose gate tests all pass with it: no model
# is pending.
#
# Phase 13 started the same way with its three models (phase-13.md, D17,
# first step): sgb, sgb-pal and sgb2 were names the tools and the lists
# took and gb_init() refused, until the second step landed them. No model
# is pending.
#
# Phase 15 starts the same way with its CGBs (phase-15.md, D3, D17, first
# step): each is a name the tools and the lists take and gb_init()
# refuses, until the step that implements it lands it: the third for the
# CGB-E, the sixteenth to the eighteenth for the others. The third step
# landed the CGB-E, whose tests that wait for a later step are named in
# pending.cmake. The sixteenth landed the CGB-D, none of whose tests waits:
# the four it fails as SameBoy's D does are EXPECT fail in cgb.cmake. The
# seventeenth landed the CGB-C and the eighteenth the CGB-B, A and 0: no
# model is pending.
set(GB_ROM_PENDING_MODELS "")

# GB_ROM_MODEL_HELD_OUT: the <name>@<model> registrations that are
# held-out instead of gate (phase-12.md, D24), disabled until the phase
# closed and never debugged before; they run as gate tests since
# (phase-12.md, "Held-out run"). A held-out test
# registered on its own, not through MODELS, says so in its LABELS
# instead.
#   - AGE m3-bg-scx on the DMG-C, which the DMG-B passes and the DMG-C's
#     landing (D13) must not move;
#   - Blargg's oam_bug aggregate on the DMG-C, against c-sp's
#     oam_bug-dmg.png.
#
# Phase 13's (phase-13.md, D24), not run before that phase closes:
# SameSuite's two sgb/ ROMs on the SGB2 and on the PAL SGB.
set(GB_ROM_MODEL_HELD_OUT
  age-m3-bg-scx@dmg-c
  blargg-oam-bug@dmg-c
  same-suite-sgb-command-mlt-req@sgb2
  same-suite-sgb-command-mlt-req@sgb-pal
  same-suite-sgb-command-mlt-req-1-incrementing@sgb2
  same-suite-sgb-command-mlt-req-1-incrementing@sgb-pal)

# GB_ROM_MODEL_OWN: the <name>@<model> registrations MODELS does not
# make, because the test's list registers that name itself with other
# arguments. D24's two held-out tests of the DMG-0 run from its boot ROM,
# which their DMG-B registrations do not run: dmg-acid2 (acid.cmake) and
# Mooneye's intr_2_mode0_timing_sprites (mooneye.cmake). AGE's two OAM
# tests fail on the DMG-C and keep an EXPECT fail there (D18; age.cmake),
# and its stat-mode-dmgC-cgbBC on the CGB-C and B, as SameBoy's do
# (phase-15.md, "Step 17 as built", "Step 18 as built").
set(GB_ROM_MODEL_OWN
  dmg-acid2@dmg-0
  mooneye-acceptance-ppu-intr-2-mode0-timing-sprites@dmg-0
  age-oam-read-dmgc-cgbbc@dmg-c
  age-oam-write-dmgc@dmg-c
  age-stat-mode-dmgc-cgbbc@cgb-c
  age-stat-mode-dmgc-cgbbc@cgb-b)
