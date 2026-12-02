# WebGPU renderer build contract.
#
# Owned by the Renderer lane and gated on the WebGPU spike go/no-go. Defaults
# are off so native builds are completely unaffected.

set(WITH_RENDERER "none" CACHE STRING "Renderer backend (none or webgpu)")
option(WITH_WEBGPU "Enable the experimental SDL3 WebGPU backend (web builds)" OFF)
option(WITH_3D "Enable 3D views and 3D-dependent features" ON)

if(WITH_RENDERER STREQUAL "webgpu")
  message(STATUS "WebGPU renderer requested (experimental)")
endif()
