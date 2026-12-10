# WebGPU renderer build contract.
#
# Owned by the Renderer lane and gated on the WebGPU spike go/no-go. Defaults
# are off so native builds are completely unaffected.

set(WITH_RENDERER "none" CACHE STRING "Renderer backend (none or webgpu)")
# Browser builds must use the SDL3 WebGPU backend: it is the only
# Emscripten GPU backend and the Plan A client renders through it. Non-browser
# builds keep it off so the stable SDL3 pin and native renderer are unaffected.
if(EMSCRIPTEN)
  set(_WITH_WEBGPU_DEFAULT ON)
else()
  set(_WITH_WEBGPU_DEFAULT OFF)
endif()
option(WITH_WEBGPU "Enable the experimental SDL3 WebGPU backend (web builds)" ${_WITH_WEBGPU_DEFAULT})
option(WITH_3D "Enable 3D views and 3D-dependent features" ON)

if(WITH_RENDERER STREQUAL "webgpu")
  message(STATUS "WebGPU renderer requested (experimental)")
endif()
