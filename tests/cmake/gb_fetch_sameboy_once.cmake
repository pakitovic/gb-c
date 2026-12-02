# Helper for test_gb_fetch_sameboy.cmake: one gb_fetch_sameboy() call in its
# own process, to observe a configure-stopping error.
include("${GB_SOURCE_DIR}/cmake/GbSameBoy.cmake")
gb_fetch_sameboy("${URL}" "${COMMIT}" "${DEST}" result)
