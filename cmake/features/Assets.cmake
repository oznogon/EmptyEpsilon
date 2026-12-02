# Asset pipeline build contract.
#
# Owned by the Assets lane. The manifest generator and loader are built as
# host tools; the browser client consumes generated metadata.

set(EE_ASSET_MANIFEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets" CACHE PATH
    "Directory containing generated asset manifest files")
