# Set minimum target macOS version: https://cmake.org/cmake/help/v3.8/variable/CMAKE_OSX_DEPLOYMENT_TARGET.html#variable:CMAKE_OSX_DEPLOYMENT_TARGET
# SDL2 targets 10.5, however EE targets C++17 features only available in 10.15+ (Catalina, June 2019).
# Must be first!
if(APPLE)
  if(NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(ENV{MACOSX_DEPLOYMENT_TARGET} "10.15")
  endif()

  message(STATUS "Mac deployment target is: $ENV{MACOSX_DEPLOYMENT_TARGET}")
endif()

cmake_minimum_required(VERSION 3.22 FATAL_ERROR)

# Force C++17 across all compilers
set(CMAKE_CXX_STANDARD 17)

set(CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake" ${CMAKE_MODULE_PATH})

# Set a default version.
# For historical reason, we first honor CPack variables if they are set.
if(DEFINED CPACK_PACKAGE_VERSION_MAJOR)
    message(DEPRECATION "Prefer setting the version through CMAKE_PROJECT_EmptyEpsilon_INCLUDE file override")
    set(MAJOR "${CPACK_PACKAGE_VERSION_MAJOR}")
    set(MINOR "${CPACK_PACKAGE_VERSION_MINOR}")
    set(PATCH "${CPACK_PACKAGE_VERSION_PATCH}")
else()
    # Following [CMake docs](https://cmake.org/cmake/help/v3.7/command/project.html)
    # You can override these by setting CMAKE_PROJECT_EmptyEpsilon_INCLUDE=<a_file>
    # In which you'd define the following variables:
    # - PROJECT_VERSION
    # - PROJECT_VERSION_MAJOR
    # - PROJECT_VERSION_MINOR
    # - PROJECT_VERSION_PATCH
    string(TIMESTAMP MAJOR "%Y")
    string(TIMESTAMP MINOR "%m")
    string(TIMESTAMP PATCH "%d")
endif()

# Banish leading zeros: TIMESTAMP date parts are zero-padded, and a leading 0
# would make the C++ compiler read the component as octal in config.h
# (hard error on 08/09).
foreach(_v MAJOR MINOR PATCH)
    string(REGEX REPLACE "^0+" "" ${_v} "${${_v}}")
    if("${${_v}}" STREQUAL "")
        set(${_v} 0)
    endif()
endforeach()

project(EmptyEpsilon LANGUAGES CXX C  VERSION ${MAJOR}.${MINOR}.${PATCH})

# An empty CMAKE_BUILD_TYPE means CMake adds no optimization flags at all,
# which makes the CPU-side 3D render path several times slower. Default to an
# optimized build with symbols unless the caller explicitly chose a type.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
    message(STATUS "No build type specified; defaulting to ${CMAKE_BUILD_TYPE}")
endif()

# Normalize again post-project(): PROJECT_VERSION_* may come from -D defines
# or a CMAKE_PROJECT_EmptyEpsilon_INCLUDE override with zero-padded values.
foreach(_v PROJECT_VERSION_MAJOR PROJECT_VERSION_MINOR PROJECT_VERSION_PATCH)
    string(REGEX REPLACE "^0+" "" ${_v} "${${_v}}")
    if("${${_v}}" STREQUAL "")
        set(${_v} 0)
    endif()
endforeach()

include(GNUInstallDirs)

# Test harness. BUILD_TESTING is provided by CTest; default ON so the native
# Lua suite is discoverable with `ctest` without extra configuration.
include(CTest)

# Lane-owned build hooks. Each file is owned by one workstream so parallel
# changes never need to touch this shared list.
include(cmake/features/ClientCore.cmake)
include(cmake/features/Transport.cmake)
include(cmake/features/Assets.cmake)
include(cmake/features/PlanA.cmake)
include(cmake/features/WebGPU.cmake)

# Defaults
set(WITH_DISCORD_DEFAULT OFF)
if(WIN32)
  set(WITH_DISCORD_DEFAULT ON)
endif()

# User-settings
set(SERIOUS_PROTON_DIR "../SeriousProton" CACHE PATH "Path to SeriousProton")
# SDL3 GPU is the sole rendering backend. Headless/client-only and pre-renderer
# web builds disable it.
option(WITH_SDL_GPU "Enable SDL3 GPU rendering" ON)
option(WITH_SSL "Enable SSL/TLS support via OpenSSL (required for Hue V2 hardware)" OFF)
option(WITH_GPU_TESTS "Build headless GPU test executables (gpu_shader_smoke, gpu_asteroid_sweep)" OFF)
if(NOT ANDROID)
    option(WITH_DISCORD "Build with Discord support" ${WITH_DISCORD_DEFAULT})
else()
    set(WITH_DISCORD OFF)
    option(APK_WITH_PACKS "Build APK with pack files (3D assets)" ON)
endif()

message(STATUS "EmptyEpsilon Version = ${PROJECT_VERSION}")

# UBSan (Undefined Behavior Sanitizer)
option(WITH_UBSAN "Enable Undefined Behavior Sanitizer (UBSan)" OFF)
if(WITH_UBSAN)
    message(STATUS "UBSan is enabled")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=undefined -fno-sanitize-recover=undefined")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fsanitize=undefined -fno-sanitize-recover=undefined")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fsanitize=undefined")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -fsanitize=undefined")
endif()

# Enable colored output with Ninja
if((CMAKE_GENERATOR MATCHES "Ninja") AND (CMAKE_CXX_COMPILER_ID MATCHES "GNU"))
    add_compile_options (-fdiagnostics-color)
endif()

# Dependencies

# SeriousProton
add_subdirectory("${SERIOUS_PROTON_DIR}" "${PROJECT_BINARY_DIR}/SeriousProton" EXCLUDE_FROM_ALL)

# GPU shader variants. sp_gpu_shaders() is defined by SeriousProton's
# cmake/GpuShaders.cmake.
if(WITH_SDL_GPU)
    set(EE_GPU_SHADER_PERMS
        "objectShader:SPECULAR"
        "objectShader:ILLUMINATION"
        "objectShader:ILLUMINATION+SPECULAR"
        "objectShader:NORMAL"
        "objectShader:ILLUMINATION+NORMAL"
        "objectShader:SPECULAR+NORMAL"
        "objectShader:ILLUMINATION+SPECULAR+NORMAL"
    )
    sp_gpu_shaders(ee_gpu_headers
        SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/gpu"
        OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/ee_gpu_spv"
        SHADERS basic basicColor billboard billboardBatch objectShader planet shield explosion
                starbox particles spacedust warp glitch decal skyboxLayer engineThruster
        PERMS ${EE_GPU_SHADER_PERMS}
    )
    list(APPEND MAIN_SOURCES ${ee_gpu_headers})
    # Generated headers must exist before any source that includes them is
    # compiled; a target-level dependency makes Ninja order parallel builds.
    add_custom_target(ee_gpu_headers_target DEPENDS ${ee_gpu_headers})

    # Generate gpu_wgsl_all.h from the split GLSL stages above
    # (EE + SeriousProton) and the cosmetic shaders, via
    # tools/shader/{build_wgsl,gen_wgsl_headers}.py in the workspace root.
    # Without this the wasm/WebGPU build fails with
    # "'gpu_wgsl_all.h' file not found".
    if(WITH_WEBGPU)
        set(EE_WGSL_TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../tools/shader" CACHE PATH
            "Directory containing build_wgsl.py and gen_wgsl_headers.py")
        if(NOT EXISTS "${EE_WGSL_TOOLS_DIR}/gen_wgsl_headers.py")
            message(FATAL_ERROR
                "WITH_WEBGPU requires the shader tools at ${EE_WGSL_TOOLS_DIR} "
                "(set EE_WGSL_TOOLS_DIR to the tools/shader directory)")
        endif()
        find_program(NAGA_EXECUTABLE NAMES naga
            HINTS "$ENV{HOME}/.cargo/bin")
        if(NOT NAGA_EXECUTABLE)
            message(FATAL_ERROR
                "WITH_WEBGPU requires naga (SPIR-V -> WGSL). Install with "
                "'cargo install naga-cli' or set NAGA_EXECUTABLE")
        endif()
        if(GLSLANG_HOST_EXECUTABLE)
            set(_ee_wgsl_glslang "${GLSLANG_HOST_EXECUTABLE}")
        else()
            find_program(_ee_wgsl_glslang NAMES glslangValidator glslang)
            if(NOT _ee_wgsl_glslang AND TARGET glslang-standalone)
                set(_ee_wgsl_glslang "$<TARGET_FILE:glslang-standalone>")
            endif()
        endif()
        if(NOT _ee_wgsl_glslang)
            message(FATAL_ERROR
                "WITH_WEBGPU requires a host glslangValidator (set "
                "GLSLANG_HOST_EXECUTABLE); the glslang-standalone target "
                "cannot run on the host when cross-compiling")
        endif()
        find_program(_ee_wgsl_python NAMES python3 python)
        if(NOT _ee_wgsl_python)
            message(FATAL_ERROR "WITH_WEBGPU requires python3 for tools/shader/*.py")
        endif()
        set(_ee_wgsl_raw_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/wgsl/raw")
        set(_ee_wgsl_header "${PROJECT_BINARY_DIR}/SeriousProton/include/gpu_wgsl_all.h")
        file(MAKE_DIRECTORY "${_ee_wgsl_raw_dir}" "${PROJECT_BINARY_DIR}/SeriousProton/include")
        file(GLOB _ee_wgsl_cosmetic_sources CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic/*.shader")
        file(GLOB _ee_wgsl_sp_headers CONFIGURE_DEPENDS
            "${PROJECT_BINARY_DIR}/SeriousProton/generated/gpu_spv/gpu_spv_*.h")
        add_custom_command(
            OUTPUT "${_ee_wgsl_header}"
            COMMAND "${_ee_wgsl_python}" "${EE_WGSL_TOOLS_DIR}/build_wgsl.py"
                --from-build "${PROJECT_BINARY_DIR}"
                --shader-dir "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic"
                --out-dir "${_ee_wgsl_raw_dir}"
                --glslang "${_ee_wgsl_glslang}"
                --naga "${NAGA_EXECUTABLE}"
            COMMAND "${_ee_wgsl_python}" "${EE_WGSL_TOOLS_DIR}/gen_wgsl_headers.py"
                --wgsl-dir "${_ee_wgsl_raw_dir}"
                --out "${_ee_wgsl_header}"
            DEPENDS "${EE_WGSL_TOOLS_DIR}/build_wgsl.py"
                "${EE_WGSL_TOOLS_DIR}/gen_wgsl_headers.py"
                ${_ee_wgsl_cosmetic_sources}
                ${_ee_wgsl_sp_headers}
                ${ee_gpu_headers}
            COMMENT "Generating WGSL headers (gpu_wgsl_all.h) for WebGPU"
            VERBATIM
        )
        add_custom_target(ee_wgsl_headers_target DEPENDS "${_ee_wgsl_header}")
        add_dependencies(ee_wgsl_headers_target ee_gpu_headers_target)
        if(TARGET sp_gpu_headers_target)
            add_dependencies(ee_wgsl_headers_target sp_gpu_headers_target)
        endif()
        # SeriousProton sources include the generated header; build it first.
        if(TARGET seriousproton_objects)
            add_dependencies(seriousproton_objects ee_wgsl_headers_target)
        endif()
    endif()

    # Cosmetic post-processing shaders are discovered at runtime in
    # <name>.vert/frag.spv SPIR-V pairs in the resource provider, typically
    # resources/shaders/cosmetic.
    # This cosmetic-shaders target regenerates those SPIR-V files from GLSL
    # sources in the same directory. Run it manually after editing a cosmetic
    # shader:
    #   cmake --build <build-dir> --target cosmetic-shaders
    if(TARGET glslang-standalone)
        get_filename_component(_sp_cmake_dir "${SERIOUS_PROTON_DIR}/cmake" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        file(GLOB _ee_cosmetic_shader_sources CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic/*.shader")
        set(_ee_cosmetic_shader_outputs "")
        # Cross-compiling builds glslang for the target; run it through the
        # configured emulator (node for Emscripten) at build time.
        set(_ee_glslang_cmd $<TARGET_FILE:glslang-standalone>)
        set(_ee_glslang_dep glslang-standalone)
        if(CMAKE_CROSSCOMPILING AND GLSLANG_HOST_EXECUTABLE)
            set(_ee_glslang_cmd "${GLSLANG_HOST_EXECUTABLE}")
            set(_ee_glslang_dep "")
        elseif(CMAKE_CROSSCOMPILING AND CMAKE_CROSSCOMPILING_EMULATOR)
            set(_ee_glslang_cmd ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:glslang-standalone>)
        endif()
        foreach(_src IN LISTS _ee_cosmetic_shader_sources)
            get_filename_component(_name "${_src}" NAME_WE)
            set(_vert_glsl "${CMAKE_CURRENT_BINARY_DIR}/cosmetic_shaders/${_name}.vert")
            set(_frag_glsl "${CMAKE_CURRENT_BINARY_DIR}/cosmetic_shaders/${_name}.frag")
            set(_vert_spv "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic/${_name}.vert.spv")
            set(_frag_spv "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic/${_name}.frag.spv")
            add_custom_command(
                OUTPUT "${_vert_spv}" "${_frag_spv}"
                COMMAND ${CMAKE_COMMAND}
                    -DSHADER=${_src}
                    -DVERT_OUT=${_vert_glsl}
                    -DFRAG_OUT=${_frag_glsl}
                    -P "${_sp_cmake_dir}/SplitShader.cmake"
                COMMAND ${_ee_glslang_cmd}
                    -V -S vert --target-env vulkan1.0
                    -o "${_vert_spv}" "${_vert_glsl}"
                COMMAND ${_ee_glslang_cmd}
                    -V -S frag --target-env vulkan1.0
                    -o "${_frag_spv}" "${_frag_glsl}"
                MAIN_DEPENDENCY "${_src}"
                DEPENDS "${_sp_cmake_dir}/SplitShader.cmake" ${_ee_glslang_dep}
                COMMENT "Compiling cosmetic shader ${_name} to SPIR-V"
                VERBATIM
            )
            list(APPEND _ee_cosmetic_shader_outputs "${_vert_spv}" "${_frag_spv}")
        endforeach()
        add_custom_target(cosmetic-shaders DEPENDS ${_ee_cosmetic_shader_outputs})
    endif()
endif()

# Build-time WGSL for the experimental SDL3 WebGPU backend. This uses the same
# shader sources but rewrites combined samplers into SDL's texture@2i /
# sampler@2i+1 layout before glslang + naga. The generated header is embedded
# into GpuShaderRegistry for web builds.
if(EMSCRIPTEN AND WITH_WEBGPU)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    find_program(NAGA_EXECUTABLE naga HINTS "$ENV{HOME}/.cargo/bin")
    if(NOT NAGA_EXECUTABLE)
        message(FATAL_ERROR "WITH_WEBGPU requires naga: cargo install naga-cli")
    endif()
    if(NOT GLSLANG_HOST_EXECUTABLE)
        message(FATAL_ERROR "WITH_WEBGPU requires -DGLSLANG_HOST_EXECUTABLE=<native glslangValidator>")
    endif()

    set(EE_WGSL_TOOLS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/shader")
    set(EE_WGSL_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/wgsl")
    set(EE_WGSL_RAW "${EE_WGSL_DIR}/raw")
    file(MAKE_DIRECTORY "${EE_WGSL_RAW}")

    get_filename_component(EE_SP_SOURCE_DIR "${SERIOUS_PROTON_DIR}" ABSOLUTE
        BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set(EE_WGSL_PERM_ARGS)
    foreach(_perm IN LISTS EE_GPU_SHADER_PERMS)
        list(APPEND EE_WGSL_PERM_ARGS --perm "${_perm}")
    endforeach()
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${EE_WGSL_TOOLS}/build_wgsl.py"
            --shader-dir "${EE_SP_SOURCE_DIR}/src/graphics/shaders"
            --shader-dir "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/gpu"
            --shader-dir "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders/cosmetic"
            --out-dir "${EE_WGSL_RAW}"
            --glslang "${GLSLANG_HOST_EXECUTABLE}"
            --naga "${NAGA_EXECUTABLE}"
            ${EE_WGSL_PERM_ARGS}
        RESULT_VARIABLE EE_WGSL_RESULT
        OUTPUT_VARIABLE EE_WGSL_OUTPUT
        ERROR_VARIABLE EE_WGSL_ERROR)
    if(NOT EE_WGSL_RESULT EQUAL 0)
        message(FATAL_ERROR "WGSL generation failed:\n${EE_WGSL_OUTPUT}\n${EE_WGSL_ERROR}")
    endif()

    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${EE_WGSL_TOOLS}/gen_wgsl_headers.py"
            --wgsl-dir "${EE_WGSL_RAW}"
            --out "${EE_WGSL_DIR}/gpu_wgsl_all.h"
        RESULT_VARIABLE EE_WGSL_HEADER_RESULT
        OUTPUT_VARIABLE EE_WGSL_HEADER_OUTPUT
        ERROR_VARIABLE EE_WGSL_HEADER_ERROR)
    if(NOT EE_WGSL_HEADER_RESULT EQUAL 0)
        message(FATAL_ERROR "WGSL header generation failed:\n${EE_WGSL_HEADER_OUTPUT}\n${EE_WGSL_HEADER_ERROR}")
    endif()
    # Let SeriousProton sources include the generated WGSL header directly.
    if(TARGET seriousproton_objects)
        target_include_directories(seriousproton_objects PRIVATE "${EE_WGSL_DIR}")
    endif()
    message(STATUS "${EE_WGSL_OUTPUT}")
endif()

set(EXTERNALS_DIR "${PROJECT_BINARY_DIR}/externals")
set(DOWNLOADS_DIR "${PROJECT_BINARY_DIR}/downloads")

file(MAKE_DIRECTORY "${EXTERNAL_DIR}" "${DOWNLOADS_DIR}")

# Discord
if(WITH_DISCORD)
  set(DISCORD_ARCH "x86_64")
  if(${CMAKE_SIZEOF_VOID_P} EQUAL 4)
    set(DISCORD_ARCH "x86")
  endif()
  set(DISCORD_INCLUDE_PATH "${EXTERNALS_DIR}/discord/c")
  set(DISCORD_LIB_PATH "${EXTERNALS_DIR}/discord/lib/${DISCORD_ARCH}")
  file(MAKE_DIRECTORY "${DISCORD_INCLUDE_PATH}")
  if(NOT EXISTS "${DISCORD_INCLUDE_PATH}/discord_game_sdk.h")
    set(DISCORD_GAME_SDK "${DOWNLOADS_DIR}/discord_game_sdk.zip")
    file(DOWNLOAD "https://dl-game-sdk.discordapp.net/latest/discord_game_sdk.zip" "${DISCORD_GAME_SDK}" TIMEOUT 60 TLS_VERIFY ON)
    execute_process(COMMAND ${CMAKE_COMMAND} -E tar -xf "${DISCORD_GAME_SDK}" WORKING_DIRECTORY "${EXTERNALS_DIR}/discord")
    if(WIN32 AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
      # Discord uses Windows.h (capital W) and that does not play nice when cross-compiling.
      # we want to patch with a lowercase windows.h
      message(STATUS "Patching discord_game_sdk.h, using a lowercase Windows.h (cross-compilation compatibility)")
      execute_process(COMMAND sed -i "s/<Windows.h>/<windows.h>/g" c/discord_game_sdk.h WORKING_DIRECTORY "${EXTERNALS_DIR}/discord")
    endif()
  endif()
  add_library(discord_h INTERFACE IMPORTED)
  set_target_properties(discord_h PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${DISCORD_INCLUDE_PATH}"
  )
  add_library(discord SHARED IMPORTED)
  set_target_properties(discord PROPERTIES
    IMPORTED_LOCATION "${DISCORD_LIB_PATH}/discord_game_sdk${CMAKE_SHARED_LIBRARY_SUFFIX}"
  )

  if (WIN32)
    set_target_properties(discord PROPERTIES
      IMPORTED_IMPLIB "${DISCORD_LIB_PATH}/discord_game_sdk.dll.lib"
    )
  endif()

  target_link_libraries(discord INTERFACE discord_h)
endif()

# Meshoptimizer
set(MESHOPTIMIZER_VERSION 0.23)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.11)
  include(FetchContent)
  FetchContent_Declare(
    meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer/
    GIT_TAG "v${MESHOPTIMIZER_VERSION}"
  )
  FetchContent_GetProperties(meshoptimizer)
else()
  # Poor man's FetchContent.
  set(MESHOPTIMIZER_BASE_PATH "${EXTERNALS_DIR}")
  set(meshoptimizer_POPULATED FALSE)
  if(NOT EXISTS "${MESHOPTIMIZER_BASE_PATH}/meshoptimizer/CMakeLists.txt")
    set(MESHOPTIMIZER_ZIP "${DOWNLOADS_DIR}/meshoptimizer.zip")
    file(DOWNLOAD "https://github.com/zeux/meshoptimizer/archive/refs/tags/v${MESHOPTIMIZER_VERSION}.zip" "${MESHOPTIMIZER_ZIP}" TIMEOUT 60 TLS_VERIFY ON)

    execute_process(COMMAND ${CMAKE_COMMAND} -E tar -xf "${MESHOPTIMIZER_ZIP}" WORKING_DIRECTORY "${MESHOPTIMIZER_BASE_PATH}")
    execute_process(COMMAND ${CMAKE_COMMAND} -E rename "meshoptimizer-${MESHOPTIMIZER_VERSION}" meshoptimizer WORKING_DIRECTORY "${MESHOPTIMIZER_BASE_PATH}")
  endif()

  set(meshoptimizer_SOURCE_DIR "${MESHOPTIMIZER_BASE_PATH}/meshoptimizer")
  set(meshoptimizer_BINARY_DIR "${PROJECT_BINARY_DIR}/externals/meshoptimizer")
endif()

if(NOT meshoptimizer_POPULATED)
  FetchContent_MakeAvailable(meshoptimizer)
endif()

# oscpp (header-only OSC packet construction)
set(OSCPP_GIT_SHA a62fe7690ce3563c997d7c9915d8cb54ff8f79b0)
include(FetchContent)
FetchContent_Declare(
  oscpp
  GIT_REPOSITORY https://github.com/kaoskorobase/oscpp/
  GIT_TAG "${OSCPP_GIT_SHA}"
  SOURCE_SUBDIR "cmake-disabled" # Header-only; skip oscpp's test project.
)
FetchContent_MakeAvailable(oscpp)

set(GUI_LIB_SOURCES
    src/gui/hotkeyBinder.cpp
    src/gui/hotkeyConfig.cpp
    src/gui/joystickConfig.cpp
    src/gui/mouseRenderer.cpp
    src/gui/gui2_slider.cpp
    src/gui/gui2_togglebutton.cpp
    src/gui/gui2_arrow.cpp
    src/gui/gui2_selector.cpp
    src/gui/gui2_canvas.cpp
    src/gui/gui2_rotationdial.cpp
    src/gui/gui2_textentry.cpp
    src/gui/gui2_label.cpp
    src/gui/gui2_image.cpp
    src/gui/gui2_arrowbutton.cpp
    src/gui/gui2_briefingmap.cpp
    src/gui/gui2_entrylist.cpp
    src/gui/gui2_progressbar.cpp
    src/gui/gui2_progressslider.cpp
    src/gui/gui2_scrollcontainer.cpp
    src/gui/gui2_advancedscrolltext.cpp
    src/gui/gui2_scrolltextcontainer.cpp
    src/gui/gui2_button.cpp
    src/gui/gui2_resizabledialog.cpp
    src/gui/debugRenderer.cpp
    src/gui/gui2_element.cpp
    src/gui/gui2_blinkenlight.cpp
    src/gui/gui2_keyvaluedisplay.cpp
    src/gui/gui2_listbox.cpp
    src/gui/gui2_scrollbar.cpp
    src/gui/gui2_container.cpp
    src/gui/gui2_panel.cpp
    src/gui/gui2_overlay.cpp
    src/gui/gui2_tooltip.cpp
    src/gui/theme.cpp
    src/gui/layout/layout.cpp
    src/gui/layout/horizontal.cpp
    src/gui/layout/vertical.cpp

    src/gui/debugRenderer.h
    src/gui/gui2_advancedscrolltext.h
    src/gui/gui2_arrowbutton.h
    src/gui/gui2_arrow.h
    src/gui/gui2_briefingmap.h
    src/gui/gui2_blinkenlight.h
    src/gui/gui2_button.h
    src/gui/gui2_canvas.h
    src/gui/gui2_container.h
    src/gui/gui2_element.h
    src/gui/gui2_entrylist.h
    src/gui/gui2_image.h
    src/gui/gui2_keyvaluedisplay.h
    src/gui/gui2_label.h
    src/gui/gui2_listbox.h
    src/gui/gui2_overlay.h
    src/gui/gui2_panel.h
    src/gui/gui2_progressbar.h
    src/gui/gui2_progressslider.h
    src/gui/gui2_resizabledialog.h
    src/gui/gui2_rotationdial.h
    src/gui/gui2_scrollbar.h
    src/gui/gui2_scrollcontainer.h
    src/gui/gui2_scrolltextcontainer.h
    src/gui/gui2_selector.h
    src/gui/gui2_slider.h
    src/gui/gui2_textentry.h
    src/gui/gui2_togglebutton.h
    src/gui/gui2_tooltip.h
    src/gui/theme.h
    src/gui/layout/layout.h
    src/gui/layout/horizontal.h
    src/gui/layout/vertical.h
    src/gui/hotkeyBinder.h
    src/gui/hotkeyConfig.h
    src/gui/joystickConfig.h
    src/gui/mouseRenderer.h
)

set(MAIN_SOURCES
    src/init/config.h
    src/init/config.cpp
    src/init/resources.h
    src/init/resources.cpp
    src/init/displaywindows.h
    src/init/displaywindows.cpp
    src/init/ecs.h
    src/init/ecs.cpp
    src/init/textureFiltering.h
    src/init/textureFiltering.cpp

    src/main.cpp
    src/client/webClientSession.cpp
    src/client/webClientSession.h
    src/client/clientStatusScreen.cpp
    src/client/clientStatusScreen.h
    src/client/webBridge.cpp
    src/client/webBridge.h
    src/threatLevelEstimate.cpp
    src/preferenceManager.cpp
    src/epsilonServer.cpp
    src/particleEffect.cpp
    src/engineThrusterEffect.cpp
    src/dynamicLight.cpp
    src/httpScriptAccess.cpp
    src/prometheusMetrics.cpp
    src/packResourceProvider.cpp
    src/gameGlobalInfo.cpp
    src/GMActions.cpp
    src/script.cpp
    src/crewPosition.cpp
    src/crewPositionRequirements.cpp
    src/playerInfo.cpp
    src/components/missileWeaponData.cpp
    src/mesh.cpp
    src/decalRenderer.cpp
    src/debugTextures.cpp
    src/scenarioInfo.cpp
    src/tutorialGame.cpp
    src/shaderRegistry.cpp
    src/gpuShaderRegistry.cpp
    src/gpuShaderRegistry.h
    src/cosmeticShaders.cpp
    src/cosmeticShaders.h
    src/gpuRender3D.cpp
    src/gpuRender3D.h
    src/nebulaVolumeRenderer.cpp
    src/nebulaVolumeRenderer.h
    src/stdinLuaConsole.h
    src/stdinLuaConsole.cpp
    src/menus/joinServerMenu.cpp
    src/menus/serverBrowseMenu.cpp
    src/menus/mainMenus.cpp
    src/menus/serverCreationScreen.cpp
    src/menus/tutorialMenu.cpp
    src/menus/optionsMenu.cpp
    src/menus/shipSelectionScreen.cpp
    src/menus/autoConnectScreen.cpp
    src/menus/hotkeyMenu.cpp
    src/menus/luaConsole.cpp
    src/screens/cinematicViewScreen.cpp
    src/screens/crewScreen.cpp
    src/screens/windowScreen.cpp
    src/screens/mainScreen.cpp
    src/screens/spectatorScreen.cpp
    src/screens/crew4/operationsScreen.cpp
    src/screens/crew4/tacticalScreen.cpp
    src/screens/crew6/engineeringScreen.cpp
    src/screens/crew6/scienceScreen.cpp
    src/screens/crew6/relayScreen.cpp
    src/screens/crew6/weaponsScreen.cpp
    src/screens/crew6/helmsScreen.cpp
    src/screens/crew1/singlePilotScreen.cpp
    src/screens/extra/droneOperationsScreen.cpp
    src/screens/extra/damcon.cpp
    src/screens/extra/powerManagement.cpp
    src/screens/extra/databaseScreen.cpp
    src/screens/extra/dockingBayScreen.cpp
    src/screens/extra/beamWeaponsScreen.cpp
    src/screens/extra/missileWeaponsScreen.cpp
    src/screens/extra/commsScreen.cpp
    src/screens/extra/shipLogScreen.cpp
    src/screens/extra/radarScreen.cpp
    src/screens/extra/probeScreen.cpp
    src/screens/extra/targetAnalysisScreen.cpp
    src/screens/extra/briefingScreen.cpp
    src/screens/extra/blinkenlightsScreen.cpp
    src/screens/gm/gameMasterScreen.cpp
    src/screens/gm/limitedGameMasterScreen.cpp
    src/screens/gm/objectCreationView.cpp
    src/screens/gm/globalMessageEntryView.cpp
    src/screens/gm/chatDialog.cpp
    src/screens/gm/tweak.cpp
    src/screenComponents/aimLock.cpp
    src/screenComponents/alertLevelButton.cpp
    src/screenComponents/alertOverlay.cpp
    src/screenComponents/helpOverlay.cpp
    src/screenComponents/missileTubeControls.cpp
    src/screenComponents/selfDestructIndicator.cpp
    src/screenComponents/viewport3d.cpp
    src/screenComponents/viewportMainScreen.cpp
    src/screenComponents/selfDestructEntry.cpp
    src/screenComponents/dockingButton.cpp
    src/screenComponents/droneDockingButton.cpp
    src/screenComponents/shieldsEnableButton.cpp
    src/screenComponents/selfDestructButton.cpp
    src/screenComponents/shieldFreqencySelect.cpp
    src/screenComponents/jumpControls.cpp
    src/screenComponents/impulseControls.cpp
    src/screenComponents/infoDisplay.cpp
    src/screenComponents/frequencyCurve.cpp
    src/screenComponents/noiseOverlay.cpp
    src/screenComponents/powerDamageIndicator.cpp
    src/screenComponents/beamTargetSelector.cpp
    src/screenComponents/shipInternalView.cpp
    src/screenComponents/beamFrequencySelector.cpp
    src/screenComponents/radarView.cpp
    src/screenComponents/gestureTracker.cpp
    src/screenComponents/radarZoomSlider.cpp
    src/screenComponents/rawScannerDataRadarOverlay.cpp
    src/screenComponents/scanTargetButton.cpp
    src/screenComponents/snapSlider.cpp
    src/screenComponents/indicatorOverlays.cpp
    src/screenComponents/openCommsButton.cpp
    src/screenComponents/combatManeuver.cpp
    src/screenComponents/entityInfoPanel.cpp
    src/screenComponents/rotatingModelView.cpp
    src/screenComponents/renderedModelSprite.cpp
    src/screenComponents/shipDestroyedPopup.cpp
    src/screenComponents/warpControls.cpp
    src/screenComponents/targetsContainer.cpp
    src/screenComponents/globalMessage.cpp
    src/screenComponents/commsOverlay.cpp
    src/screenComponents/jumpIndicator.cpp
    src/screenComponents/scanningDialog.cpp
    src/screenComponents/signalQualityIndicator.cpp
    src/screenComponents/mainScreenControls.cpp
    src/screenComponents/databaseView.cpp
    src/screenComponents/shipsLogControl.cpp
    src/screenComponents/onScreenKeyboard.cpp
    src/screenComponents/hackingDialog.cpp
    src/screenComponents/customShipFunctions.cpp
    src/screenComponents/scrollingBanner.cpp
    src/screenComponents/lightsOut.cpp
    src/screenComponents/miniGame.cpp
    src/screenComponents/mineSweeper.cpp
    src/screenComponents/impulseSound.cpp
    src/screenComponents/utilityBeamSound.cpp
    src/screenComponents/utilityBeamControls.cpp
    src/screenComponents/utilityBeamRotationDial.cpp
    src/components/faction.h
    src/components/faction.cpp
    src/components/radar.h
    src/components/drone.h
    src/components/hull.h
    src/components/rendering.h
    src/components/rendering.cpp
    src/components/decals.h
    src/components/docking.h
    src/components/coolant.h
    src/components/shipsystem.h
    src/components/shipsystem.cpp
    src/components/dockingbaysystem.h
    src/components/impulse.h
    src/components/maneuveringthrusters.h
    src/components/warpdrive.h
    src/components/jumpdrive.h
    src/components/reactor.h
    src/components/shields.h
    src/components/shields.cpp
    src/components/beamweapon.h
    src/components/beamweapon.cpp
    src/components/mounts.h
    src/components/utilityBeam.h
    src/components/utilityBeam.cpp
    src/components/target.h
    src/components/missiletubes.h
    src/components/selfdestruct.h
    src/components/player.h
    src/components/player.cpp
    src/components/pickup.h
    src/components/spin.h
    src/components/rendering.h
    src/components/name.h
    src/components/prefab.h
    src/components/customshipfunction.h
    src/components/shiplog.h
    src/components/shiplog.cpp
    src/components/briefing.h
    src/components/comms.h
    src/components/scanning.h
    src/components/scanning.cpp
    src/components/internalrooms.h
    src/components/internalrooms.cpp
    src/components/probe.h
    src/components/hacking.h
    src/components/ai.h
    src/components/radarblock.h
    src/components/gravity.h
    src/components/teleporter.h
    src/components/avoidobject.h
    src/components/sfx.h
    src/components/constantParticleEmitter.h
    src/components/missile.h
    src/components/database.h
    src/components/zone.h
    src/components/zone.cpp
    src/components/moveto.h
    src/components/lifetime.h
    src/components/destroy.h
    src/systems/ai.h
    src/systems/ai.cpp
    src/systems/docking.h
    src/systems/docking.cpp
    src/systems/shipsystemssystem.h
    src/systems/shipsystemssystem.cpp
    src/systems/coolantsystem.h
    src/systems/coolantsystem.cpp
    src/systems/energysystem.h
    src/systems/energysystem.cpp
    src/systems/impulse.h
    src/systems/impulse.cpp
    src/systems/maneuvering.h
    src/systems/maneuvering.cpp
    src/systems/beamweapon.h
    src/systems/beamweapon.cpp
    src/systems/utilityBeam.h
    src/systems/utilityBeam.cpp
    src/systems/lifetimesystem.h
    src/systems/lifetimesystem.cpp
    src/systems/constantParticleEmitter.h
    src/systems/constantParticleEmitter.cpp
    src/systems/missilesystem.h
    src/systems/missilesystem.cpp
    src/systems/warpsystem.h
    src/systems/warpsystem.cpp
    src/systems/jumpsystem.h
    src/systems/jumpsystem.cpp
    src/systems/sfx.h
    src/systems/sfx.cpp
    src/systems/shieldsystem.h
    src/systems/shieldsystem.cpp
    src/systems/damage.h
    src/systems/damage.cpp
    src/systems/selfdestruct.h
    src/systems/selfdestruct.cpp
    src/systems/probe.h
    src/systems/probe.cpp
    src/systems/pickup.h
    src/systems/pickup.cpp
    src/systems/collisionDamage.h
    src/systems/collisionDamage.cpp
    src/systems/basicmovement.h
    src/systems/basicmovement.cpp
    src/systems/interpolation.h
    src/systems/interpolation.cpp
    src/systems/gravity.h
    src/systems/gravity.cpp
    src/systems/teleporter.h
    src/systems/teleporter.cpp
    src/systems/comms.h
    src/systems/comms.cpp
    src/systems/radarblock.h
    src/systems/radarblock.cpp
    src/systems/internalcrew.h
    src/systems/internalcrew.cpp
    src/systems/pathfinding.h
    src/systems/pathfinding.cpp
    src/systems/pathworker.h
    src/systems/pathworker.cpp
    src/systems/rendering.h
    src/systems/rendering.cpp
    src/systems/engineThruster.h
    src/systems/engineThruster.cpp
    src/systems/scanning.h
    src/systems/scanning.cpp
    src/systems/planet.h
    src/systems/planet.cpp
    src/systems/gm.h
    src/systems/gm.cpp
    src/systems/radar.h
    src/systems/radar.cpp
    src/systems/zone.h
    src/systems/zone.cpp
    src/systems/cinematicCamera.h
    src/systems/cinematicCamera.cpp
    src/systems/debugrender.h
    src/systems/debugrender.cpp
    src/systems/destroy.h
    src/systems/destroy.cpp
    src/systems/dynamicradarsystem.h
    src/systems/dynamicradarsystem.cpp
    src/systems/dronecontrolsystem.h
    src/systems/dronecontrolsystem.cpp
    src/multiplayer/beamweapon.h
    src/multiplayer/beamweapon.cpp
    src/multiplayer/utilityBeam.h
    src/multiplayer/utilityBeam.cpp
    src/multiplayer/shields.h
    src/multiplayer/shields.cpp
    src/multiplayer/faction.h
    src/multiplayer/faction.cpp
    src/multiplayer/radar.h
    src/multiplayer/radar.cpp
    src/multiplayer/comms.h
    src/multiplayer/comms.cpp
    src/multiplayer/probe.h
    src/multiplayer/probe.cpp
    src/multiplayer/orbit.h
    src/multiplayer/orbit.cpp
    src/multiplayer/radarblock.h
    src/multiplayer/radarblock.cpp
    src/multiplayer/player.h
    src/multiplayer/player.cpp
    src/multiplayer/name.h
    src/multiplayer/name.cpp
    src/multiplayer/impulse.h
    src/multiplayer/impulse.cpp
    src/multiplayer/warp.h
    src/multiplayer/warp.cpp
    src/multiplayer/jumpdrive.h
    src/multiplayer/jumpdrive.cpp
    src/multiplayer/docking.h
    src/multiplayer/docking.cpp
    src/multiplayer/dockingbaysystem.h
    src/multiplayer/dockingbaysystem.cpp
    src/multiplayer/coolant.h
    src/multiplayer/coolant.cpp
    src/multiplayer/reactor.h
    src/multiplayer/reactor.cpp
    src/multiplayer/rendering.h
    src/multiplayer/rendering.cpp
    src/multiplayer/selfdestruct.h
    src/multiplayer/selfdestruct.cpp
    src/multiplayer/hull.h
    src/multiplayer/hull.cpp
    src/multiplayer/target.h
    src/multiplayer/target.cpp
    src/multiplayer/beamWeaponTarget.h
    src/multiplayer/beamWeaponTarget.cpp
    src/multiplayer/missileWeaponTarget.h
    src/multiplayer/missileWeaponTarget.cpp
    src/multiplayer/hackTarget.h
    src/multiplayer/hackTarget.cpp
    src/multiplayer/analysisTarget.h
    src/multiplayer/analysisTarget.cpp
    src/multiplayer/database.h
    src/multiplayer/database.cpp
    src/multiplayer/maneuveringthrusters.h
    src/multiplayer/maneuveringthrusters.cpp
    src/multiplayer/hacking.h
    src/multiplayer/hacking.cpp
    src/multiplayer/customshipfunction.h
    src/multiplayer/customshipfunction.cpp
    src/multiplayer/gravity.h
    src/multiplayer/gravity.cpp
    src/multiplayer/teleporter.h
    src/multiplayer/teleporter.cpp
    src/multiplayer/scanning.h
    src/multiplayer/scanning.cpp
    src/multiplayer/missile.h
    src/multiplayer/missile.cpp
    src/multiplayer/constantParticleEmitter.h
    src/multiplayer/constantParticleEmitter.cpp
    src/multiplayer/missiletubes.h
    src/multiplayer/missiletubes.cpp
    src/multiplayer/mounts.h
    src/multiplayer/mounts.cpp
    src/multiplayer/missileWeaponDataRep.h
    src/multiplayer/missileWeaponDataRep.cpp
    src/multiplayer/sfx.h
    src/multiplayer/sfx.cpp
    src/multiplayer/spin.h
    src/multiplayer/spin.cpp
    src/multiplayer/moveto.h
    src/multiplayer/moveto.cpp
    src/multiplayer/internalrooms.h
    src/multiplayer/internalrooms.cpp
    src/multiplayer/shiplog.h
    src/multiplayer/shiplog.cpp
    src/multiplayer/briefing.h
    src/multiplayer/briefing.cpp
    src/multiplayer/zone.h
    src/multiplayer/zone.cpp
    src/multiplayer/drone.h
    src/multiplayer/drone.cpp
    src/multiplayer/sensors.h
    src/multiplayer/sensors.cpp
    src/multiplayer/cinematicCamera.h
    src/multiplayer/cinematicCamera.cpp
    src/ai/fighterAI.cpp
    src/ai/ai.cpp
    src/ai/aiFactory.cpp
    src/ai/evasionAI.cpp
    src/ai/missileVolleyAI.cpp
    src/hardware/hardwareController.cpp
    src/hardware/hardwareMappingEffects.cpp
    src/hardware/serialDriver.cpp
    src/hardware/devices/dmx512SerialDevice.cpp
    src/hardware/devices/enttecDMXProDevice.cpp
    src/hardware/devices/OSCDevice.cpp
    src/hardware/devices/sACNDMXDevice.cpp
    src/hardware/devices/uDMXDevice.cpp
    src/hardware/devices/virtualOutputDevice.cpp
    src/hardware/devices/philipsHueV1Device.cpp
    src/script/components.cpp
    src/script/dataStorage.h
    src/script/dataStorage.cpp
    src/script/gm.h
    src/script/gm.cpp
    src/script/scriptRandom.h
    src/script/scriptRandom.cpp

    src/ai/aiFactory.h
    src/ai/ai.h
    src/ai/evasionAI.h
    src/ai/fighterAI.h
    src/ai/missileVolleyAI.h
    src/epsilonServer.h
    src/featureDefs.h
    src/format.h
    src/gameGlobalInfo.h
    src/GMActions.h
    src/hardware/devices/dmx512SerialDevice.h
    src/hardware/devices/enttecDMXProDevice.h
    src/hardware/devices/OSCDevice.h
    src/hardware/devices/philipsHueV1Device.h
    src/hardware/devices/sACNDMXDevice.h
    src/hardware/devices/uDMXDevice.h
    src/hardware/devices/virtualOutputDevice.h
    src/hardware/hardwareController.h
    src/hardware/hardwareMappingEffects.h
    src/hardware/hardwareOutputDevice.h
    src/hardware/serialDriver.h
    src/httpScriptAccess.h
    src/prometheusMetrics.h
    src/main.h
    src/math/centerOfMass.h
    src/math/damp.h
    src/math/triangulate.h
    src/menus/autoConnectScreen.h
    src/menus/hotkeyMenu.h
    src/menus/joinServerMenu.h
    src/menus/mainMenus.h
    src/menus/optionsMenu.h
    src/menus/serverBrowseMenu.h
    src/menus/serverCreationScreen.h
    src/menus/shipSelectionScreen.h
    src/menus/tutorialMenu.h
    src/menus/luaConsole.h
    src/mesh.h
    src/decalRenderer.h
    src/components/missileWeaponData.h
    src/packResourceProvider.h
    src/particleEffect.h
    src/engineThrusterEffect.h
    src/crewPosition.h
    src/playerInfo.h
    src/preferenceManager.h
    src/scenarioInfo.h
    src/screenComponents/aimLock.h
    src/screenComponents/alertLevelButton.h
    src/screenComponents/alertOverlay.h
    src/screenComponents/beamFrequencySelector.h
    src/screenComponents/beamTargetSelector.h
    src/screenComponents/combatManeuver.h
    src/screenComponents/commsOverlay.h
    src/screenComponents/customShipFunctions.h
    src/screenComponents/databaseView.h
    src/screenComponents/dockingButton.h
    src/screenComponents/droneDockingButton.h
    src/screenComponents/frequencyCurve.h
    src/screenComponents/globalMessage.h
    src/screenComponents/hackingDialog.h
    src/screenComponents/helpOverlay.h
    src/screenComponents/impulseControls.h
    src/screenComponents/infoDisplay.h
    src/screenComponents/impulseSound.h
    src/screenComponents/utilityBeamSound.h
    src/screenComponents/indicatorOverlays.h
    src/screenComponents/jumpControls.h
    src/screenComponents/jumpIndicator.h
    src/screenComponents/lightsOut.h
    src/screenComponents/mainScreenControls.h
    src/screenComponents/mineSweeper.h
    src/screenComponents/miniGame.h
    src/screenComponents/missileTubeControls.h
    src/screenComponents/noiseOverlay.h
    src/screenComponents/onScreenKeyboard.h
    src/screenComponents/openCommsButton.h
    src/screenComponents/powerDamageIndicator.h
    src/screenComponents/radarView.h
    src/screenComponents/gestureTracker.h
    src/screenComponents/radarZoomSlider.h
    src/screenComponents/rawScannerDataRadarOverlay.h
    src/screenComponents/entityInfoPanel.h
    src/screenComponents/rotatingModelView.h
    src/screenComponents/renderedModelSprite.h
    src/screenComponents/scanningDialog.h
    src/screenComponents/scanTargetButton.h
    src/screenComponents/scrollingBanner.h
    src/screenComponents/selfDestructButton.h
    src/screenComponents/selfDestructEntry.h
    src/screenComponents/selfDestructIndicator.h
    src/screenComponents/shieldFreqencySelect.h
    src/screenComponents/shieldsEnableButton.h
    src/screenComponents/shipDestroyedPopup.h
    src/screenComponents/shipInternalView.h
    src/screenComponents/shipsLogControl.h
    src/screenComponents/signalQualityIndicator.h
    src/screenComponents/snapSlider.h
    src/screenComponents/targetsContainer.h
    src/screenComponents/viewport3d.h
    src/screenComponents/viewportMainScreen.h
    src/screenComponents/warpControls.h
    src/screenComponents/utilityBeamControls.h
    src/screenComponents/utilityBeamRotationDial.h
    src/screens/cinematicViewScreen.h
    src/screens/crew1/singlePilotScreen.h
    src/screens/crew4/operationsScreen.h
    src/screens/crew4/tacticalScreen.h
    src/screens/crew6/engineeringScreen.h
    src/screens/crew6/helmsScreen.h
    src/screens/crew6/relayScreen.h
    src/screens/crew6/scienceScreen.h
    src/screens/crew6/weaponsScreen.h
    src/screens/crewScreen.h
    src/screens/extra/commsScreen.h
    src/screens/extra/damcon.h
    src/screens/extra/databaseScreen.h
    src/screens/extra/dockingBayScreen.h
    src/screens/extra/beamWeaponsScreen.h
    src/screens/extra/missileWeaponsScreen.h
    src/screens/extra/powerManagement.h
    src/screens/extra/shipLogScreen.h
    src/screens/extra/radarScreen.h
    src/screens/extra/probeScreen.h
    src/screens/extra/targetAnalysisScreen.h
    src/screens/extra/briefingScreen.h
    src/screens/extra/blinkenlightsScreen.h
    src/screens/gm/chatDialog.h
    src/screens/gm/gameMasterScreen.h
    src/screens/gm/limitedGameMasterScreen.h
    src/screens/gm/globalMessageEntryView.h
    src/screens/gm/objectCreationView.h
    src/screens/gm/tweak.h
    src/screens/mainScreen.h
    src/screens/spectatorScreen.h
    src/screens/windowScreen.h
    src/script.h
    src/shaderRegistry.h
    src/threatLevelEstimate.h
    src/tutorialGame.h
    src/script/components.h
    src/script/vector.h
    src/script/enum.h
)

if (WITH_DISCORD)
  list(APPEND MAIN_SOURCES src/discord.cpp src/discord.h)
endif()
if (STEAMSDK)
  list(APPEND MAIN_SOURCES src/steamrichpresence.cpp src/steamrichpresence.h)
endif()

if(WITH_SSL)
  list(APPEND MAIN_SOURCES src/hardware/devices/philipsHueV2Device.cpp src/hardware/devices/philipsHueV2Device.h)
endif()

if (WIN32)
  list(APPEND MAIN_SOURCES EmptyEpsilon.rc)
endif()

# Config header.
configure_file(cmake/config.h.in include/config.h)

if (SHARED_SP)
    set(EE_LIB_TYPE SHARED)
else()
    set(EE_LIB_TYPE STATIC)
endif()

add_library(EE_GuiLIB ${EE_LIB_TYPE} ${GUI_LIB_SOURCES})
target_link_libraries(EE_GuiLIB PUBLIC seriousproton meshoptimizer)
target_include_directories(EE_GuiLIB PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src;${CMAKE_CURRENT_BINARY_DIR}/include>")

if(ANDROID)
    add_library(${PROJECT_NAME} SHARED ${MAIN_SOURCES})
else()
    add_executable(${PROJECT_NAME} MACOSX_BUNDLE ${MAIN_SOURCES})
endif()
if(WITH_SDL_GPU)
    add_dependencies(${PROJECT_NAME} ee_gpu_headers_target)
endif()

if(WIN32 AND WITH_SSL)
    # Add OpenSSL, required for Hue V2 control
    if(TARGET OpenSSL::SSL)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenSSL::SSL>" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenSSL::Crypto>" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        )
    elseif(OPENSSL_SSL_LIBRARY AND OPENSSL_CRYPTO_LIBRARY)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPENSSL_SSL_LIBRARY}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPENSSL_CRYPTO_LIBRARY}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        )
    endif()
endif()

# Copy the Steam API dylib next to the built binary so Steam builds run
# from the build tree without a Steam SDK install.
if(STEAMSDK AND APPLE)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${STEAMSDK}/redistributable_bin/osx/libsteam_api.dylib" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/"
    )
endif()

target_compile_definitions(${PROJECT_NAME}
    PUBLIC
        # Set RESOURCE_BASE_DIR on Unix so the built binary is able to find resources
        $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${STEAMSDK}>>>:RESOURCE_BASE_DIR="${CMAKE_INSTALL_FULL_DATADIR}/emptyepsilon/">
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src;${CMAKE_CURRENT_BINARY_DIR}/include>"
        "$<$<BOOL:${WITH_SDL_GPU}>:$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated/ee_gpu_spv>>"
        "$<$<BOOL:${WITH_WEBGPU}>:$<BUILD_INTERFACE:${EE_WGSL_DIR}>>"
    PRIVATE
        "${oscpp_SOURCE_DIR}/include"
)

# Headless GPU test executables (WITH_GPU_TESTS): device + compile-all + fence
# smoke test (no window), plus the asteroid angle-sweep repro.
if(WITH_SDL_GPU AND NOT ANDROID AND WITH_GPU_TESTS)
    add_executable(gpu_shader_smoke src/gpuShaderSmoke.cpp src/gpuShaderRegistry.cpp
        src/gpuRender3D.cpp src/shaderRegistry.cpp ${ee_gpu_headers})
    target_include_directories(gpu_shader_smoke PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/ee_gpu_spv"
    )
    target_link_libraries(gpu_shader_smoke PRIVATE seriousproton
        "$<$<PLATFORM_ID:Darwin>:-framework Foundation>"
    )
    target_compile_features(gpu_shader_smoke PRIVATE cxx_std_17)
    add_dependencies(gpu_shader_smoke ee_gpu_headers_target)

    # Headless asteroid angle-sweep repro: renders a real asteroid mesh through
    # the objectShader:SPECULAR:NORMAL pipeline at fine camera steps.
    add_executable(gpu_asteroid_sweep src/gpuAsteroidSweep.cpp src/gpuShaderRegistry.cpp
        src/gpuRender3D.cpp src/shaderRegistry.cpp ${ee_gpu_headers})
    target_include_directories(gpu_asteroid_sweep PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/ee_gpu_spv"
    )
    target_link_libraries(gpu_asteroid_sweep PRIVATE seriousproton
        "$<$<PLATFORM_ID:Darwin>:-framework Foundation>"
    )
    target_compile_features(gpu_asteroid_sweep PRIVATE cxx_std_17)
    add_dependencies(gpu_asteroid_sweep ee_gpu_headers_target)
endif()

target_link_libraries(${PROJECT_NAME}
    PUBLIC
        seriousproton meshoptimizer EE_GuiLIB
        "$<$<BOOL:${ANDROID}>:log;android>"
        "$<$<BOOL:${WITH_DISCORD}>:discord_h>"
        "$<$<PLATFORM_ID:Darwin>:-framework Foundation>"
)
if(WIN32)
    if (CMAKE_BUILD_TYPE STREQUAL "Debug")
        target_link_libraries(${PROJECT_NAME} PUBLIC "-mconsole")
    endif()
endif()

if(EMSCRIPTEN)
    # Browser/Node Emscripten build. Export the Plan A bridge so the DOM HUD
    # and the Node test runner can call it directly. Headless test builds stop
    # the runtime when main() returns; interactive browser builds can opt out.
    target_link_options(${PROJECT_NAME} PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sFORCE_FILESYSTEM=1"
        "-sEXPORTED_FUNCTIONS=['_main','_ee_bridge_get_state','_ee_bridge_get_database','_ee_bridge_send_command','_ee_get_state_json','_ee_send_command']"
        "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','callMain','FS','HEAP8']"
        # emscripten_websocket_* lives in the optional websocket JS library.
        "-lwebsocket.js"
    )
    if(WITH_WEBGPU)
        # The experimental SDL3 WebGPU backend uses the Emdawnwebgpu port for
        # the browser WebGPU API and requires Asyncify for device creation.
        target_compile_options(${PROJECT_NAME} PRIVATE "--use-port=emdawnwebgpu")
        target_link_options(${PROJECT_NAME} PRIVATE
            "--use-port=emdawnwebgpu"
            "-sASYNCIFY"
            "-sSTACK_SIZE=1048576")
    endif()
    if(EE_WASM_HEADLESS)
        target_link_options(${PROJECT_NAME} PRIVATE
            "-sEXIT_RUNTIME=1"
            # Keep assertions in headless test builds so aborts report a reason.
            "-sASSERTIONS=1")
    endif()
endif()

if(MSVC)
    # tweak.cpp exceeds the default COFF section limit
    set_source_files_properties(src/screens/gm/tweak.cpp PROPERTIES COMPILE_FLAGS "/bigobj")
endif()

target_compile_options(EE_GuiLIB PUBLIC
    "$<$<CXX_COMPILER_ID:GNU>:-std=gnu++17>"
)
target_compile_features(EE_GuiLIB PUBLIC cxx_std_17)

target_compile_options(${PROJECT_NAME} PUBLIC
    "$<$<CXX_COMPILER_ID:GNU>:-std=gnu++17>"
)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_17)

set_target_properties(${PROJECT_NAME}
    PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/osx/MacOSXBundleInfo.plist.in
        MACOSX_BUNDLE_ICON_FILE "${PROJECT_NAME}.icns")

# Native Lua API suite. The tests live in a sibling checkout so they can also
# be used against released binaries; point EE_TESTS_DIR elsewhere if needed.
# The runner sets up the scripts/tests resource link and understands both
# source-tree and .app bundle layouts.
if(BUILD_TESTING AND NOT ANDROID AND NOT CMAKE_CROSSCOMPILING)
    set(EE_TESTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../EmptyEpsilon-tests/tests"
        CACHE PATH "Directory containing the EmptyEpsilon Lua test suite")
    set(EE_TESTS_RUNNER "${EE_TESTS_DIR}/run_lua_tests.sh")
    if(EXISTS "${EE_TESTS_RUNNER}")
        add_test(NAME lua_api
            COMMAND ${CMAKE_COMMAND} -E env
                "EE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                "EE_BIN=$<TARGET_FILE:${PROJECT_NAME}>"
                "${EE_TESTS_RUNNER}" --timeout 180)
        set_tests_properties(lua_api PROPERTIES
            LABELS "lua"
            TIMEOUT 240
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    else()
        message(STATUS "Lua test runner not found at ${EE_TESTS_RUNNER}; skipping lua_api test")
    endif()

    set(EE_DETERMINISM_RUNNER "${EE_TESTS_DIR}/run_determinism.sh")
    if(EXISTS "${EE_DETERMINISM_RUNNER}")
        add_test(NAME determinism
            COMMAND ${CMAKE_COMMAND} -E env
                "EE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                "EE_BIN=$<TARGET_FILE:${PROJECT_NAME}>"
                "${EE_DETERMINISM_RUNNER}")
        set_tests_properties(determinism PROPERTIES
            LABELS "determinism"
            TIMEOUT 120
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/assets/test_manifest.py")
        add_test(NAME assets_manifest
            COMMAND ${Python3_EXECUTABLE} -m unittest discover
                -s tools/assets -p "test_*.py" -v)
        set_tests_properties(assets_manifest PROPERTIES
            LABELS "assets"
            TIMEOUT 120
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    set(EE_CLIENT_SESSION_TEST "${EE_TESTS_DIR}/client/run_client_session.py")
    if(EXISTS "${EE_CLIENT_SESSION_TEST}")
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME client_session
                COMMAND ${Python3_EXECUTABLE} "${EE_CLIENT_SESSION_TEST}"
                    --ee-root "${CMAKE_CURRENT_SOURCE_DIR}"
                    --ee-bin "$<TARGET_FILE:${PROJECT_NAME}>")
            set_tests_properties(client_session PROPERTIES
                LABELS "client"
                TIMEOUT 90
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

            add_test(NAME client_session_ws
                COMMAND ${Python3_EXECUTABLE} "${EE_CLIENT_SESSION_TEST}"
                    --ee-root "${CMAKE_CURRENT_SOURCE_DIR}"
                    --ee-bin "$<TARGET_FILE:${PROJECT_NAME}>"
                    --transport ws)
            set_tests_properties(client_session_ws PROPERTIES
                LABELS "client;transport"
                TIMEOUT 90
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
    endif()
endif()

include(InstallRequiredSystemLibraries)


set(EE_RESOURCES resources scripts packs)
if(WIN32 OR STEAMSDK)
    # Steam builds on macOS are app bundles. The bundle target itself is
    # installed by the APPLE block. Resources and the Steam API dylib are
    # installed into the bundle here.
    if(APPLE)
      install(FILES logo.icns DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources" RENAME "${PROJECT_NAME}.icns")
      install(DIRECTORY ${EE_RESOURCES} DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources")
      install(FILES "${STEAMSDK}/redistributable_bin/osx/libsteam_api.dylib" DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/MacOS")
    else()
      install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION .)
      install(DIRECTORY ${EE_RESOURCES} DESTINATION .)
    endif()

    if(MSVC)
      # Not all configuration emit a pdb (ie Release), make this optional.
      install(FILES "$<TARGET_PDB_FILE:${PROJECT_NAME}>" DESTINATION . OPTIONAL)
    endif()
elseif(APPLE)
  install(FILES logo.icns DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources" RENAME "${PROJECT_NAME}.icns")
  install(DIRECTORY ${EE_RESOURCES} DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources")
elseif(ANDROID)
  android_apk(EmptyEpsilon ${APK_WITH_PACKS})
else()
    install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(DIRECTORY ${EE_RESOURCES} DESTINATION "${CMAKE_INSTALL_DATADIR}/emptyepsilon")
endif()

if(WITH_DISCORD)
    set(discord_install_prefix)
    if(WIN32)
        set(discord_install_prefix ".")
    elseif(APPLE)
        set(discord_install_prefix "${PROJECT_NAME}.app/Contents/Resources")
    else()
        set(discord_install_prefix "${CMAKE_INSTALL_DATADIR}/emptyepsilon")
    endif()

    if(POLICY CMP0177)
        cmake_policy(SET CMP0177 OLD)
    endif()
    install(PROGRAMS "$<TARGET_PROPERTY:discord,IMPORTED_LOCATION>" DESTINATION "${discord_install_prefix}/plugins")
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    set(SCRIPT_REFERENCE_HTML "${PROJECT_BINARY_DIR}/script_reference.html")
    file(GLOB_RECURSE SCRIPT_REFERENCE_SOURCES
        "${CMAKE_SOURCE_DIR}/src/script.cpp"
        "${CMAKE_SOURCE_DIR}/src/script/*.cpp"
        "${CMAKE_SOURCE_DIR}/scripts/api/*.lua"
        "${CMAKE_SOURCE_DIR}/script_docs/*.py"
        "${CMAKE_SOURCE_DIR}/script_docs/template.html")
    add_custom_command(
        OUTPUT "${SCRIPT_REFERENCE_HTML}"
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/script_docs/main.py "${SCRIPT_REFERENCE_HTML}"
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        DEPENDS ${SCRIPT_REFERENCE_SOURCES}
        COMMENT "Building script reference documentation.")
    add_custom_target(script_reference ALL DEPENDS "${SCRIPT_REFERENCE_HTML}")

  # Matches install logic above.
  if(WIN32 OR STEAMSDK)
    install(FILES "${SCRIPT_REFERENCE_HTML}" DESTINATION . OPTIONAL)
  elseif(APPLE)
    install(FILES "${SCRIPT_REFERENCE_HTML}" DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources" OPTIONAL)
  elseif(NOT ANDROID)
    # DOCDIR already has PROJECT_NAME (EmptyEpsilon) appended (from CMake docs)
    install(FILES "${SCRIPT_REFERENCE_HTML}" DESTINATION "${CMAKE_INSTALL_DOCDIR}" OPTIONAL)
  endif()
endif()

add_custom_target(update_locale
    COMMAND xgettext --keyword=tr:1c,2 --keyword=tr:1 --keyword=trn:2c,3,4 --keyword=trn:2,3 --keyword=trMark:1c,2 --keyword=trMark:1 --add-comments=TRANSLATORS --omit-header -d resources/locale/main.en_US ${MAIN_SOURCES} ${GUI_LIB_SOURCES}
    COMMAND python3 update_locale.py
    COMMAND python3 convert_en_gb.py
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

if(APPLE)
  # This *MUST* be the last install target.
  # Otherwise, for some messed up reason,
  # other install targets will not be accounted for when creating a DMG bundle.
  install(TARGETS ${PROJECT_NAME} BUNDLE DESTINATION . RUNTIME DESTINATION bin)
endif()

# Generic settings
set(CPACK_PACKAGE_EXECUTABLES "${PROJECT_NAME};Empty Epsilon (${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH})")
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}")
set(CPACK_PACKAGE_CONTACT "https://github.com/daid/")

set(CPACK_PACKAGE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/logo.png")
set(CPACK_PACKAGE_CHECKSUM SHA256)

# WIX (win installer)
# Setup the upgrade GUID to have one per version.
# https://tools.ietf.org/html/rfc4122#appendix-C
set(GUID_NAMESPACE_URL 6ba7b810-9dad-11d1-80b4-00c04fd430c8) # "Name string is URL" - in the appendix linked above.
string(UUID EMPTYEPSILON_GUID NAMESPACE ${GUID_NAMESPACE_URL} NAME "https://github.com/daid/EmptyEpsilon" TYPE SHA1)

string(UUID CPACK_WIX_UPGRADE_GUID NAMESPACE ${EMPTYEPSILON_GUID} NAME "${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH}" TYPE SHA1)
set(CPACK_WIX_UI_BANNER "${CMAKE_CURRENT_SOURCE_DIR}/resources/logo_full.png")
set(CPACK_WIX_UI_DIALOG "${CMAKE_CURRENT_SOURCE_DIR}/resources/logo_white.png")
# Add/Remove programs info.
set(CPACK_WIX_PROPERTY_ARPHELPLINK "https://daid.github.io/EmptyEpsilon/#tabs=6")
set(CPACK_WIX_PROPERTY_APPURLINFOABOUT "https://daid.github.io/EmptyEpsilon/#tabs=0")
set(CPACK_WIX_PROPERTY_ARPURLUPDATEINFO "https://daid.github.io/EmptyEpsilon/#tabs=5")
set(CPACK_WIX_PRODUCT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/logo.ico")

if(NOT DEFINED CPACK_GENERATOR)
  if(WIN32 OR STEAMSDK)
    set(CPACK_GENERATOR "ZIP")
  elseif(UNIX)
    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libfreetype6, libsdl3-0")
  endif()
endif()

# Allows injection of per-generator logic.
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CPackProjectConfig.cmake.in" "${PROJECT_BINARY_DIR}/CPackProjectConfig.cmake" @ONLY)
set(CPACK_PROJECT_CONFIG_FILE "${PROJECT_BINARY_DIR}/CPackProjectConfig.cmake")

if(APPLE)
  if("DragNDrop" IN_LIST CPACK_GENERATOR)
    if(SDL3_LIBRARIES MATCHES "\\.framework$")
      # SDL3_LIBRARIES points to the framework itself.
      # For fixup_bundle to pick it up, we need to get its parent directory as the 'root'.
      # SDL3 also depends on hidapi.framework, which comes with the official DMG (https://libsdl.org/download-3.0.php)
      # Same idea - need the path to it for the dependency manager to pick it up.
      install(CODE "
        include(BundleUtilities)
        fixup_bundle(\"\${CMAKE_INSTALL_PREFIX}/EmptyEpsilon.app\" \"\" \"${SDL3_LIBRARIES}/..;${SDL3_LIBRARIES}/Versions/Current/Frameworks\")
      ")
    else()
      message(WARNING "macOS DMG packaging: ${SDL3_LIBRARIES} does not appear to be a framework. The bundle will not be fixed up properly.")
    endif()
  endif()
endif()

set(sp_runtime_root "/")

if ("WIX" IN_LIST CPACK_GENERATOR)
    if (EmptyEpsilon_VERSION_MAJOR GREATER 100)
      # WIX does not like major version number > 256.
      # So if we're above 100, assume it's a year-like format and strip out century/millenium.
      math(EXPR wix_major "${EmptyEpsilon_VERSION_MAJOR} % 100")

        # WIX only care for the bundled PACKAGE_VERSION - fix only this one.
        set(CPACK_PACKAGE_VERSION "${wix_major}.${EmptyEpsilon_VERSION_MINOR}.${EmptyEpsilon_VERSION_PATCH}")
    endif()

    # WIX is... weird.
    # When packaging, it puts each 'component' into a subdirectory.
    # Things without a specific component fall under an 'Unspecified' catch-all one[1]
    # Now when using components, with install targets coming from different projects (via the CPACK_INSTALL_CMAKE_PROJECTS below)
    # it seems it's just... lost: components ends up in the root directory of the packaging tree instead of the component's.
    # So we shove everything that's coming from runtime straight under the 'runtime' tree, and voila, we pleased the CMake gods.
    #
    # [1]: https://cmake.org/cmake/help/v3.8/variable/CMAKE_INSTALL_DEFAULT_COMPONENT_NAME.html#variable:CMAKE_INSTALL_DEFAULT_COMPONENT_NAME
    set(sp_runtime_root "/runtime")
endif()

if(WIN32)
    # Since the runtime component is mandatory, no point in presenting it to the user.
    # This ensures we only display one entry as a 'bundle' in the MSI.
    set(CPACK_COMPONENT_UNSPECIFIED_DEPENDS runtime)
    set(CPACK_COMPONENT_RUNTIME_HIDDEN TRUE)
    set(CPACK_COMPONENT_RUNTIME_REQUIRED TRUE)
endif()

# Setup install targets:
# - For EE, we use everything that's been provided with install command.
# - For SP, we use only the things having the 'runtime' component (ie shared libs).
set(CPACK_INSTALL_CMAKE_PROJECTS
    "${PROJECT_BINARY_DIR};${PROJECT_NAME};ALL;/"
    "${PROJECT_BINARY_DIR}/SeriousProton;SeriousProton;runtime;${sp_runtime_root}"
)

include(CPack)

configure_file(io.github.daid.EmptyEpsilon.metainfo.xml.in io.github.daid.EmptyEpsilon.metainfo.xml)

if(UNIX AND NOT APPLE AND NOT STEAMSDK)
  install(FILES io.github.daid.EmptyEpsilon.desktop DESTINATION "share/applications")
  install(FILES resources/logo_icon.png DESTINATION "share/icons/hicolor/512x512/apps" RENAME "io.github.daid.EmptyEpsilon.png")
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.daid.EmptyEpsilon.metainfo.xml DESTINATION "share/metainfo")
endif()
