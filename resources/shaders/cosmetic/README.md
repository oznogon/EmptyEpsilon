# Cosmetic post-processing shaders

This directory contains optional full-screen cosmetic post-processing shaders, such as color and monitor-style effects. EmptyEpsilon discovers and applies them at runtime.

Players can enable multiple cosmetic shaders from **Options -> Graphics -> Cosmetic shaders** while running EmptyEpsilon.

## Files

Each cosmetic shader that EmptyEpsilon loads is a pair of precompiled SPIR-V modules:

```
<name>.vert.spv
<name>.frag.spv
```

The `<name>.shader` files next to them are the Vulkan GLSL sources used to build the SPIR-V modules. EmptyEpsilon doesn't read them at runtime.

The shader's filename (`<name>`) is what's displayed for them in the Options menu.

## How discovery works

At startup, EmptyEpsilon calls `findResources("shaders/cosmetic/*.frag.spv")` through the normal resource provider. This includes all resource paths (relative to the executable, HOME, mods, etc.), but cosmetic shaders in `.pack` files aren't tested or supported.

For every `<name>.frag.spv` found, the matching `<name>.vert.spv` is loaded from the same directory. Pairs are compiled to work with the system's drivers at runtime.

If either part of a pair is missing or invalid, EmptyEpsilon logs a warning about it and skips that shader.

## Shader interface

EmptyEpsilon renders a full-screen post-processing quad over the display and applies the shader to it.

Shaders must include

- Vertex inputs:
  - `location = 0`: `vec2 a_position`
  - `location = 1`: `vec2 a_texcoords`
- Fragment output:
  - `location = 0`: `vec4 o_color`
- Fragment sampler:
  - `set = 2, binding = 0`: `sampler2D u_texture` (the rendered scene)
- Fragment uniform buffer:
  - `set = 3, binding = 0`
  - 16 bytes: `(screen_width, screen_height, time_seconds, 0)`
  - `time_seconds` increases monotonically while the game runs. Shaders that
    don't need animation can ignore it.

The GLSL sources use `#version 450` and Vulkan GLSL syntax (`in`/`out`, `texture()`, explicit `layout(location=...)`). These files follow EmptyEpsilon's traditional and non-standard method of combining vertex and fragment shaders in a single file, delineated by `[vertex]` and `[fragment]` markers.

## Compiling shader sources

The repository ships pre-compiled `.spv` files. If you edit a `<name>.shader` source, regenerate its pair with the optional CMake target:

```sh
cmake --build EmptyEpsilon/_build --target cosmetic-shaders
```

The target globs `resources/shaders/cosmetic/*.shader`, and CMake re-runs the glob and writes compiled `.spv` files automatically when shader files are added or removed. This uses the `glslang-standalone` SDL3 GPU target that CMake already fetches and provides.

To compile a single shader manually, run:

```sh
# Split the [vertex]/[fragment] source into separate GLSL stage files.
cmake -DSHADER=resources/shaders/cosmetic/00_grayscale.shader \
      -DVERT_OUT=/tmp/00_grayscale.vert \
      -DFRAG_OUT=/tmp/00_grayscale.frag \
      -P SeriousProton/cmake/SplitShader.cmake

# Compile each stage to SPIR-V (Vulkan 1.0 target).
glslang -V -S vert --target-env vulkan1.0 \
        -o resources/shaders/cosmetic/00_grayscale.vert.spv /tmp/00_grayscale.vert
glslang -V -S frag --target-env vulkan1.0 \
        -o resources/shaders/cosmetic/00_grayscale.frag.spv /tmp/00_grayscale.frag
```

`glslang` is usually available at the build directory's `_deps/glslang-build/StandAlone/glslang`.

## Adding a shader

1. Add `<name>.shader` with `[vertex]` and `[fragment]` sections following the interface above.
1. Run the `cosmetic-shaders` target, or compile them manually, to produce `<name>.vert.spv` and `<name>.frag.spv`.
1. Restart the game and enable the shader under **Options -> Graphics -> Cosmetic shaders**.

If you're building a mod or other EmptyEpsilon distributions and don't want to distribute a shader's source, just place the compiled `.spv` files in the `shaders/cosmetic/` resource provider path.
