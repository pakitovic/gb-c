# The active phase: the one source the build, the CI and the agents read it
# from (maintainer's decision, 2026-12-16). docs/ROADMAP.md links here and
# no Markdown file feeds the build, so a change of documentation alone
# needs only the format job (.github/scripts/ci-tier.sh), which checks
# that the roadmap marks this phase [~] (check-active-phase.sh).
#
# ROM tests of later phases are registered disabled, and the held-out tests
# of this one stay disabled until its closing (cmake/GbRomTest.cmake;
# docs/research/phase-1.md, "D3 refined for gate criterion 2"). The
# maintainer changes it when a gate is passed, in the same pull request
# that marks the phase closed in docs/ROADMAP.md.
set(GB_ACTIVE_PHASE 16)
