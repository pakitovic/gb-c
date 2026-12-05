# docboy, pinned for tools/docboy-compare. MIT licence.
#
# The commit the phase 4 study measured (docs/research/dmg-revisions.md;
# docs/research/phase-5.md cites the same one). Fetched with `git fetch` of
# the full commit hash (cmake/GbSameBoy.cmake, gb_fetch_git_commit), never
# committed. Only docboy's own core and utility sources are built; its
# third_party submodules (SDL, libpng, ...) are not fetched.
set(GB_DOCBOY_URL "https://github.com/Docheinstein/docboy.git")
set(GB_DOCBOY_COMMIT 63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b)
