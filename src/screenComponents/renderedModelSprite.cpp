
#include "engine.h"
#include "featureDefs.h"
#include "renderedModelSprite.h"

#include "textureManager.h"

#include "shaderRegistry.h"
#include "systems/rendering.h"
#include "gpuRender3D.h"
#include <graphics/gpuContext.h>
#include <graphics/renderTarget.h>
#include <graphics/texture.h>
#include <SDL3/SDL_gpu.h>

#include <array>

#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>

GuiRenderedModelSprite::GuiRenderedModelSprite(GuiContainer* owner, string id, sp::ecs::Entity& entity)
: GuiElement(owner, id), entity(entity)
{
}

GuiRenderedModelSprite::~GuiRenderedModelSprite()
{
    if (sp::gpu::isAvailable())
    {
        auto* device = sp::gpu::getDevice();
        if (gpu_render_texture) SDL_ReleaseGPUTexture(device, gpu_render_texture);
        if (gpu_depth_texture) SDL_ReleaseGPUTexture(device, gpu_depth_texture);
    }
}

bool GuiRenderedModelSprite::renderToTexture(sp::RenderTarget& renderer, glm::ivec2 size)
{
    if (rect.size.x <= 0) return false;
    if (rect.size.y <= 0) return false;

    auto mrc = entity.getComponent<MeshRenderComponent>();
    if (!mrc) return false;

    SDL_GPUDevice* device = sp::gpu::getDevice();
    SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
    if (!device || !commands)
        return false;
    unsigned int color_format = sp::RenderTarget::getGpuTargetFormat();
    unsigned int depth_format = sp::RenderTarget::getGpuDepthFormat();
    if (!gpu_render_texture || gpu_texture_reference->getGpuSize() != size
        || gpu_color_format != color_format)
    {
        if (gpu_render_texture) SDL_ReleaseGPUTexture(device, gpu_render_texture);
        if (gpu_depth_texture) SDL_ReleaseGPUTexture(device, gpu_depth_texture);
        SDL_GPUTextureCreateInfo color_info{};
        color_info.type = SDL_GPU_TEXTURETYPE_2D;
        color_info.format = static_cast<SDL_GPUTextureFormat>(color_format);
        color_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        color_info.width = static_cast<Uint32>(size.x);
        color_info.height = static_cast<Uint32>(size.y);
        color_info.layer_count_or_depth = 1;
        color_info.num_levels = 1;
        color_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        gpu_render_texture = SDL_CreateGPUTexture(device, &color_info);
        SDL_GPUTextureCreateInfo depth_info{};
        depth_info.type = SDL_GPU_TEXTURETYPE_2D;
        depth_info.format = static_cast<SDL_GPUTextureFormat>(depth_format);
        depth_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        depth_info.width = static_cast<Uint32>(size.x);
        depth_info.height = static_cast<Uint32>(size.y);
        depth_info.layer_count_or_depth = 1;
        depth_info.num_levels = 1;
        depth_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        gpu_depth_texture = SDL_CreateGPUTexture(device, &depth_info);
        gpu_color_format = color_format;
        gpu_depth_format = depth_format;
        gpu_texture_reference = std::make_unique<sp::GpuTextureReference>(gpu_render_texture, size);
    }
    if (!gpu_render_texture || !gpu_depth_texture)
        return false;

    glm::mat4 projection_matrix = glm::perspective(glm::radians(60.0f),
        static_cast<float>(size.x) / static_cast<float>(size.y), 1.0f, 25000.0f);
    auto mesh_radius = mrc->getMesh()->greatest_distance_from_center * mrc->scale;
    float view_distance = zoom_factor * ((mesh_radius * 2.0f) / glm::tan(glm::radians(30.0f)));
    auto view_matrix = glm::rotate(glm::identity<glm::mat4>(), glm::radians(90.0f), glm::vec3(1, 0, 0));
    view_matrix = glm::scale(view_matrix, glm::vec3(1, 1, -1));
    if (height) view_matrix = glm::translate(view_matrix, glm::vec3(0, height, height));
    view_matrix = glm::translate(view_matrix, glm::vec3(0, -view_distance - 1.0f, 0));
    view_matrix = glm::rotate(view_matrix, glm::radians(-30.0f), glm::vec3(1, 0, 0));
    if (angle) view_matrix = glm::rotate(view_matrix, glm::radians(angle), glm::vec3(0, 0, 1));

    renderer.finish();
    sp::RenderTarget::endGpuPass();
    sp::RenderTarget::pushGpuTarget(gpu_render_texture, gpu_depth_texture, size,
        gpu_color_format, gpu_depth_format);
    SDL_GPUColorTargetInfo color{};
    color.texture = gpu_render_texture;
    color.clear_color = {0, 0, 0, 0};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = gpu_depth_texture;
    depth.clear_depth = sp::gpu::depthClearValue(gpu_depth_format);
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
    if (!pass || !renderer.beginGpuFrame(commands, pass))
    {
        if (pass) SDL_EndGPURenderPass(pass);
        sp::RenderTarget::popGpuTarget();
        sp::RenderTarget::resumeGpuPass();
        return false;
    }
    ShaderRegistry::updateProjectionView(projection_matrix, view_matrix);
    auto model_matrix = calculateModelMatrix(glm::vec2{}, 0.0f, mrc->mesh_offset, mrc->scale);
    // The preview view matrix mirrors Z, which flips triangle winding. Keep
    // backface culling off so ships don't disappear on Metal.
    MeshDrawOptions options;
    // The offscreen pass clears depth, so depth testing sorts the mirrored
    // front/back faces correctly while culling stays off.
    options.cull_backfaces = false;
    // The preview camera is not the active 3D camera, so the default light
    // direction calculation degenerates to zero. Use a fixed studio light.
    options.override_light_directions = true;
    options.ambient_light_direction = glm::normalize(glm::vec3(0.3f, 0.6f, 0.5f));
    options.specular_light_direction = glm::normalize(glm::vec3(-0.4f, 0.7f, 0.8f));
    renderMeshGpu(*mrc, model_matrix, static_cast<int>(Gpu3D::Blend::Opaque),
        static_cast<int>(Gpu3D::DepthWrite::On), engine->getElapsedTime(), &options);
    renderer.endGpuFrame();
    sp::RenderTarget::popGpuTarget();
    sp::RenderTarget::resumeGpuPass();
    needs_rerender = false;
    return true;
}

void GuiRenderedModelSprite::onDraw(sp::RenderTarget& renderer)
{
    if (rect.size.x <= 0) return;
    if (rect.size.y <= 0) return;

    auto mrc = entity.getComponent<MeshRenderComponent>();
    if (!mrc) return;

    // Calculate desired texture size based on rect size in pixels
    auto p0 = renderer.virtualToPixelPosition(rect.position);
    auto p1 = renderer.virtualToPixelPosition(rect.position + rect.size);
    glm::ivec2 pixel_size(p1.x - p0.x, p1.y - p0.y);

    // Clamp to reasonable size
    pixel_size.x = std::max(1, std::min(pixel_size.x, 2048));
    pixel_size.y = std::max(1, std::min(pixel_size.y, 2048));

    // Re-render if size changed or flagged for rerender
    if (needs_rerender || pixel_size != last_render_size)
    {
        renderer.finish(); // Flush any pending 2D rendering
        bool render_success = renderToTexture(renderer, pixel_size);

        Gpu3D::setViewportFromPixels(0, 0, renderer.getPhysicalSize().x, renderer.getPhysicalSize().y);

        // If render failed, retry next frame. Do not record the size as
        // successfully rendered: the first attempt may happen while textures
        // are still loading.
        if (!render_success)
        {
            needs_rerender = true;
            return;
        }
        last_render_size = pixel_size;
    }

    // Draw the rendered texture as a sprite
    if (gpu_texture_reference)
    {
        // Flush any pending 2D rendering before drawing our custom buffer
        renderer.finish();

        // Create vertex data for a textured quad
        std::vector<sp::RenderTarget::VertexData> vertex_data;
        std::vector<uint16_t> index_data;

        glm::u8vec4 color(255, 255, 255, 255);

        // Define the quad vertices (two triangles)
        // Note: the preview camera mirrors Z, and the render target is sampled
        // bottom-up. Flipping U (not V) cancels both and presents the sprite the
        // same way as the direct-pass rotating model view.
        vertex_data.push_back({rect.position, color, {1.0f, 0.0f}});                                  // Top-left
        vertex_data.push_back({{rect.position.x + rect.size.x, rect.position.y}, color, {0.0f, 0.0f}}); // Top-right
        vertex_data.push_back({{rect.position.x, rect.position.y + rect.size.y}, color, {1.0f, 1.0f}}); // Bottom-left
        vertex_data.push_back({rect.position + rect.size, color, {0.0f, 1.0f}});                      // Bottom-right

        // Define indices for two triangles forming a quad
        index_data = {0, 1, 2, 1, 3, 2};

        // Use applyBuffer to draw with our RenderTexture
        renderer.applyBuffer(gpu_texture_reference.get(), vertex_data, index_data, 0);
        renderer.finish();
    }
}

void GuiRenderedModelSprite::setCameraZoomFactor(float new_factor)
{
    float new_zoom = std::max(0.1f, new_factor);
    if (zoom_factor != new_zoom)
    {
        zoom_factor = new_zoom;
        needs_rerender = true;
    }
}

void GuiRenderedModelSprite::setCameraRotation(float new_angle)
{
    // Validate angle
    float normalized_angle = std::fmod(new_angle, 360.0f);
    if (normalized_angle < 0.0f) normalized_angle += 360.0f;

    if (angle != normalized_angle)
    {
        angle = normalized_angle;
        needs_rerender = true;
    }
}

void GuiRenderedModelSprite::setCameraHeight(float new_height)
{
    if (height != new_height)
    {
        height = new_height;
        needs_rerender = true;
    }
}
