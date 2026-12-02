# Client-core build contract.
#
# Owned by the Platform lane. Included from EmptyEpsilon/CMakeLists.txt so
# lanes never need to edit the shared top-level file directly.

option(EE_CLIENT_ONLY "Build client-only targets (no server, no GUI, no renderer)" OFF)
option(EE_WASM_HEADLESS "Exit the Emscripten runtime when the client stops (test builds)" OFF)
set(EE_PLATFORM "native" CACHE STRING "Host platform family (native or web)")

if(EE_CLIENT_ONLY)
  set(WITH_SERVER OFF CACHE BOOL "Build server functionality" FORCE)
  set(WITH_GUI OFF CACHE BOOL "Build GUI" FORCE)
endif()
