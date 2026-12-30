#include "singularityRenderer.h"

#include "ecs/query.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include "logging.h"

#include "components/collision.h"
#include "components/rendering.h"
#include "components/teleporter.h"

#include <graphics/gpuUniforms.h>
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace SingularityRenderPass
{
    namespace
    {
        bool enabled = false;

        struct OffscreenTarget
        {
            SDL_GPUTexture* color = nullptr;
            SDL_GPUTexture* depth = nullptr;
            glm::ivec2 size{0};
            unsigned int format = 0;
            unsigned int depth_format = 0;
        };

    }

    struct Context
    {
        OffscreenTarget offscreens[MAX_PORTAL_RECURSION + 1];
        OffscreenTarget overlays[MAX_PORTAL_RECURSION + 1];
        OffscreenTarget portal_targets[MAX_PORTAL_RECURSION + 1][MAX_PORTAL_VIEWS];
        bool portal_ready[MAX_PORTAL_RECURSION + 1][MAX_PORTAL_VIEWS] = {};
        bool frame_used_offscreen[MAX_PORTAL_RECURSION + 1] = {};
        bool frame_used_overlay[MAX_PORTAL_RECURSION + 1] = {};
        bool frame_used_portal[MAX_PORTAL_RECURSION + 1][MAX_PORTAL_VIEWS] = {};

        glm::ivec2 frame_viewport_size{0};
        glm::ivec2 last_frame_size{0};
        ViewInfo current_view;
        sp::RenderTarget* active_target = nullptr;
        std::vector<VisibleSingularity> current_singularities;
        int active_portal_slot = -1;
        int active_portal_depth = -1;
        int current_pass_depth = 0;
        int current_pass_destination_slot = -1;
        bool pass_active = false;
        bool overlay_ready = false;

        SDL_GPUTexture* active_skybox_global = nullptr;
        SDL_GPUTexture* active_skybox_local = nullptr;
        float active_skybox_factor = 0.0f;
        SDL_GPUTexture* fallback_skybox = nullptr;
        bool resources_released = false;
    };

    namespace
    {
        Context* active_context = nullptr;
        std::vector<Context*> contexts;

        SDL_GPUTexture* ensureFallbackSkybox(SDL_GPUDevice* device, Context& context)
        {
            if (!device) return nullptr;
            if (context.fallback_skybox) return context.fallback_skybox;

            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_CUBE;
            info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = 1;
            info.height = 1;
            info.layer_count_or_depth = 6;
            info.num_levels = 1;
            info.sample_count = SDL_GPU_SAMPLECOUNT_1;
            context.fallback_skybox = SDL_CreateGPUTexture(device, &info);
            if (!context.fallback_skybox)
                LOG(Error, "[singularity] Fallback skybox creation failed: ", SDL_GetError());
            return context.fallback_skybox;
        }

        void releaseTarget(SDL_GPUDevice* device, OffscreenTarget& target)
        {
            if (!device)
            {
                target = {};
                return;
            }
            if (target.color) SDL_ReleaseGPUTexture(device, target.color);
            if (target.depth) SDL_ReleaseGPUTexture(device, target.depth);
            target = {};
        }

        bool ensureTarget(SDL_GPUDevice* device, OffscreenTarget& target, glm::ivec2 size,
            unsigned int format, unsigned int depth_format, bool require_depth = true)
        {
            if (!device
                || size.x <= 0 || size.y <= 0
                || !format || (require_depth && !depth_format)
            ) return false;

            if (target.color
                && (!require_depth || target.depth)
                && target.size == size
                && target.format == format
                && (!require_depth || target.depth_format == depth_format)
            ) return true;

            releaseTarget(device, target);

            SDL_GPUTextureCreateInfo color_info{};
            color_info.type = SDL_GPU_TEXTURETYPE_2D;
            color_info.format = static_cast<SDL_GPUTextureFormat>(format);
            color_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            color_info.width = static_cast<Uint32>(size.x);
            color_info.height = static_cast<Uint32>(size.y);
            color_info.layer_count_or_depth = 1;
            color_info.num_levels = 1;
            color_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
            target.color = SDL_CreateGPUTexture(device, &color_info);

            if (require_depth)
            {
                SDL_GPUTextureCreateInfo depth_info{};
                depth_info.type = SDL_GPU_TEXTURETYPE_2D;
                depth_info.format = static_cast<SDL_GPUTextureFormat>(depth_format);
                depth_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
                depth_info.width = static_cast<Uint32>(size.x);
                depth_info.height = static_cast<Uint32>(size.y);
                depth_info.layer_count_or_depth = 1;
                depth_info.num_levels = 1;
                depth_info.sample_count = SDL_GPU_SAMPLECOUNT_1;

                target.depth = SDL_CreateGPUTexture(device, &depth_info);
            }

            if (!target.color || (require_depth && !target.depth))
            {
                LOG(Error, "[singularity] Offscreen target creation failed: ", SDL_GetError());
                releaseTarget(device, target);
                return false;
            }

            target.size = size;
            target.format = format;
            target.depth_format = require_depth ? depth_format : 0;

            return true;
        }

        bool beginOffscreenPass(sp::RenderTarget& render_target, OffscreenTarget& target,
            const ViewInfo& view, unsigned int color_format, unsigned int depth_format)
        {
            SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
            if (!commands) return false;
            sp::RenderTarget::endGpuPass();

            SDL_GPUColorTargetInfo color{};
            color.texture = target.color;

            if (view.clear_background)
            {
                color.clear_color = {
                    view.background_color.r / 255.0f,
                    view.background_color.g / 255.0f,
                    view.background_color.b / 255.0f,
                    view.background_color.a / 255.0f
                };
            }
            else color.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};

            color.load_op = SDL_GPU_LOADOP_CLEAR;
            color.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUDepthStencilTargetInfo depth{};
            depth.texture = target.depth;
            depth.clear_depth = sp::gpu::depthClearValue(depth_format);
            depth.load_op = SDL_GPU_LOADOP_CLEAR;
            depth.store_op = SDL_GPU_STOREOP_STORE;
            depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
            if (!pass)
            {
                LOG(Error, "[singularity] Offscreen pass creation failed: ", SDL_GetError());
                sp::RenderTarget::resumeGpuPass();
                return false;
            }

            sp::RenderTarget::pushGpuTarget(
                target.color, target.depth, view.viewport_size, color_format,
                depth_format, SDL_GPU_SAMPLECOUNT_1
            );

            if (!sp::RenderTarget::beginGpuDirectPass(commands, pass))
            {
                SDL_EndGPURenderPass(pass);
                sp::RenderTarget::popGpuTarget();
                sp::RenderTarget::resumeGpuPass();

                return false;
            }

            return true;
        }
    }

    namespace
    {
        void releaseAllTargets(SDL_GPUDevice* device, Context& context)
        {
            for (unsigned int d = 0; d <= MAX_PORTAL_RECURSION; d++)
            {
                releaseTarget(device, context.offscreens[d]);
                releaseTarget(device, context.overlays[d]);
                for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
                {
                    releaseTarget(device, context.portal_targets[d][n]);
                    context.portal_ready[d][n] = false;
                }
            }
            for (unsigned int d = 0; d <= MAX_PORTAL_RECURSION; d++)
            {
                for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
                    context.frame_used_portal[d][n] = false;
                context.frame_used_offscreen[d] = false;
                context.frame_used_overlay[d] = false;
            }
        }

        void resetPortalCache(Context& context)
        {
            for (unsigned int d = 0; d <= MAX_PORTAL_RECURSION; d++)
                for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
                    context.portal_ready[d][n] = false;
        }
    }

    Context* createContext()
    {
        auto* context = new Context();
        contexts.push_back(context);
        return context;
    }

    void destroyContext(Context* context)
    {
        if (!context) return;
        if (!context->resources_released)
            releaseContextResources(*context);
        contexts.erase(std::remove(contexts.begin(), contexts.end(), context), contexts.end());
        if (active_context == context) active_context = nullptr;
        delete context;
    }

    void releaseContextResources(Context& context)
    {
        SDL_GPUDevice* device = sp::gpu::getDevice();
        releaseAllTargets(device, context);
        if (context.fallback_skybox)
        {
            if (device) SDL_ReleaseGPUTexture(device, context.fallback_skybox);
            context.fallback_skybox = nullptr;
        }
        context.active_skybox_global = nullptr;
        context.active_skybox_local = nullptr;
        context.active_skybox_factor = 0.0f;
        context.active_target = nullptr;
        context.current_singularities.clear();
        context.active_portal_slot = -1;
        context.active_portal_depth = -1;
        context.pass_active = false;
        context.overlay_ready = false;
        context.resources_released = true;
        if (active_context == &context) active_context = nullptr;
    }

    void beginViewportFrame(Context& context, glm::ivec2 viewport_size)
    {
        if (context.last_frame_size.x > 0 && context.last_frame_size.y > 0
            && context.last_frame_size != viewport_size)
        {
            SDL_GPUDevice* device = sp::gpu::getDevice();
            releaseAllTargets(device, context);
            resetPortalCache(context);
        }
        context.last_frame_size = viewport_size;
        context.frame_viewport_size = viewport_size;
        context.resources_released = false;
        for (unsigned int d = 0; d <= MAX_PORTAL_RECURSION; d++)
        {
            context.frame_used_offscreen[d] = false;
            context.frame_used_overlay[d] = false;
            for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
                context.frame_used_portal[d][n] = false;
        }
    }

    void endViewportFrame(Context& context)
    {
        SDL_GPUDevice* device = sp::gpu::getDevice();
        if (!device) return;
        for (unsigned int d = 0; d <= MAX_PORTAL_RECURSION; d++)
        {
            if (!context.frame_used_offscreen[d])
                releaseTarget(device, context.offscreens[d]);
            if (!context.frame_used_overlay[d])
                releaseTarget(device, context.overlays[d]);
            for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
            {
                if (!context.frame_used_portal[d][n])
                {
                    releaseTarget(device, context.portal_targets[d][n]);
                    context.portal_ready[d][n] = false;
                }
            }
        }
    }

    bool isEnabled()
    {
        return enabled;
    }

    void setEnabled(bool value)
    {
        if (enabled == value) return;
        enabled = value;
        if (!value)
        {
            for (auto* context : contexts)
            {
                if (!context->pass_active && context->active_portal_slot < 0)
                    releaseContextResources(*context);
            }
        }
    }

    std::vector<VisibleSingularity> collectVisible(const ViewInfo& view)
    {
        std::vector<VisibleSingularity> result;
        if (!enabled
            || view.viewport_size.x <= 0 || view.viewport_size.y <= 0
            || !std::isfinite(view.tan_half_fov) || view.tan_half_fov <= 0.0f
            || !std::isfinite(view.aspect) || view.aspect <= 0.0f
        ) return result;

        const glm::vec2 viewport_size(view.viewport_size);
        const float near_plane = view.near_plane;

        for (auto [entity, singularity, transform] : sp::ecs::Query<SingularityRenderer, sp::Transform>())
        {
            // The ray-traced black hole shadow is magnified by gravitational
            // lensing, so scale its geometric core radius down relative to the
            // full effect radius.
            const bool is_wormhole = singularity.type == SingularityRenderer::Type::WormHole;
            const float base_radius_scale = is_wormhole
                ? WORMHOLE_CORE_RADIUS_SCALE : BLACK_HOLE_CORE_RADIUS_SCALE;
            const float radius = rendering_sanitize::range(singularity.radius,
                0.0f, 1000000.0f, 0.0f) * base_radius_scale;

            if (radius <= 0.0f) continue;

            const float ring_inner_scale = rendering_sanitize::range(singularity.ring_inner_scale,
                0.05f, 100.0f, 1.45f);
            const float ring_outer_scale = std::max(
                rendering_sanitize::range(singularity.ring_outer_scale, 0.05f, 100.0f,
                    ring_inner_scale + 0.05f),
                ring_inner_scale + 0.05f);
            float influence_scale = WORMHOLE_INFLUENCE_RADIUS_SCALE;
            if (!is_wormhole)
                influence_scale = std::max(INFLUENCE_RADIUS_SCALE, ring_outer_scale * 1.02f);
            const float bound = radius * influence_scale;
            const glm::vec3 position(transform.getPosition(), 0.0f);
            const glm::vec3 rel = position - view.camera_position;
            const float depth = glm::dot(rel, view.camera_forward);
            // Don't far-cull here: render buckets extend the scene far plane
            // with distance, so a distant billboard fallback would still render
            // and flip between the shader effect and the billboard.
            if (depth + bound <= near_plane)
                continue;

            // Conservatively test the projected bounding sphere by projecting
            // its world-aligned bounding cube.
            bool intersects = false;
            bool any_in_front = false;
            float min_u = 1e9f;
            float min_v = 1e9f;
            float max_u = -1e9f;
            float max_v = -1e9f;

            for (int corner = 0; corner < 8 && !intersects; corner++)
            {
                const float sx = (corner & 1) ? 1.0f : -1.0f;
                const float sy = (corner & 2) ? 1.0f : -1.0f;
                const float sz = (corner & 4) ? 1.0f : -1.0f;
                const glm::vec3 point = position + view.camera_right * (sx * bound) + view.camera_up * (sy * bound) + view.camera_forward * (sz * bound);
                const glm::vec3 corner_rel = point - view.camera_position;
                const float corner_depth = glm::dot(corner_rel, view.camera_forward);

                if (corner_depth <= near_plane)
                {
                    intersects = true;
                    break;
                }

                any_in_front = true;

                const float ndc_x = glm::dot(corner_rel, view.camera_right) / (corner_depth * view.tan_half_fov * view.aspect);
                const float ndc_y = glm::dot(corner_rel, view.camera_up) / (corner_depth * view.tan_half_fov);
                const float u = ndc_x * 0.5f + 0.5f;
                const float v = 0.5f - ndc_y * 0.5f;

                min_u = std::min(min_u, u);
                max_u = std::max(max_u, u);
                min_v = std::min(min_v, v);
                max_v = std::max(max_v, v);
            }

            if (!intersects)
            {
                if (!any_in_front) continue;
                intersects = max_u >= 0.0f && min_u <= 1.0f && max_v >= 0.0f && min_v <= 1.0f;
            }
            if (!intersects) continue;

            float screen_radius = radius / (std::max(depth, near_plane) * view.tan_half_fov) * 0.5f * viewport_size.y;
            screen_radius = std::max(screen_radius, 1.0f);

            VisibleSingularity visible;
            visible.entity = entity;
            visible.position = position;
            visible.radius = radius;
            visible.type = is_wormhole ? 1 : 0;
            visible.ring_inner_scale = ring_inner_scale;
            visible.ring_outer_scale = ring_outer_scale;
            visible.lensing_strength = rendering_sanitize::range(
                singularity.lensing_strength, 0.0f, 100.0f, 1.0f);
            visible.brightness = rendering_sanitize::range(
                singularity.brightness, 0.0f, 100.0f, 1.0f);
            visible.glow_strength = rendering_sanitize::range(
                singularity.glow_strength, 0.0f, 100.0f, 1.0f);
            visible.spin_speed = rendering_sanitize::range(
                singularity.spin_speed, -100.0f, 100.0f, 1.0f);
            visible.screen_radius = screen_radius;

            if (is_wormhole)
            {
                if (auto teleporter = entity.getComponent<Teleporter>())
                {
                    if (teleporter->target_coordinates.x != 0.0f
                        || teleporter->target_coordinates.y != 0.0f)
                    {
                        visible.target_position = teleporter->target_coordinates;
                        visible.has_target = true;
                    }
                }

                // Portal faces should only be rendered when the actual portal
                // sphere is visible, not merely when the larger lensing
                // influence volume overlaps the view.
                const float portal_radius = radius * PORTAL_RADIUS_SCALE;
                const float center_dist = glm::length(rel);
                bool portal_visible = center_dist <= portal_radius;
                if (!portal_visible)
                {
                    const float tx = view.tan_half_fov * view.aspect;
                    const float ty = view.tan_half_fov;
                    const glm::vec3 right = view.camera_right;
                    const glm::vec3 up = view.camera_up;
                    const glm::vec3 forward = view.camera_forward;
                    auto visible_plane = [&](const glm::vec3& normal, float offset)
                    {
                        return glm::dot(rel, normal)
                            <= offset + portal_radius * glm::length(normal);
                    };
                    portal_visible =
                        visible_plane(-forward, -near_plane)
                        && visible_plane(right - forward * tx, 0.0f)
                        && visible_plane(-right - forward * tx, 0.0f)
                        && visible_plane(up - forward * ty, 0.0f)
                        && visible_plane(-up - forward * ty, 0.0f);
                }
                visible.portal_visible = portal_visible;
            }
            result.push_back(visible);
        }

        std::sort(result.begin(), result.end(),
            [](const VisibleSingularity& a, const VisibleSingularity& b)
            { return a.screen_radius > b.screen_radius; }
        );

        if (result.size() > MAX_SINGULARITIES) result.resize(MAX_SINGULARITIES);

        return result;
    }

    void setBackgroundSkybox(SDL_GPUTexture* global_cubemap,
        SDL_GPUTexture* local_cubemap, float local_factor)
    {
        if (!active_context) return;
        active_context->active_skybox_global = global_cubemap;
        active_context->active_skybox_local = local_cubemap ? local_cubemap : global_cubemap;
        active_context->active_skybox_factor = global_cubemap
            ? rendering_sanitize::range(local_factor, 0.0f, 1.0f, 0.0f) : 0.0f;
    }

    bool beginPass(Context& context, sp::RenderTarget& target,
        const std::vector<VisibleSingularity>& singularities, const ViewInfo& view,
        int view_depth, int destination_portal_slot)
    {
        if (!enabled || active_context != nullptr || context.pass_active
            || context.active_portal_slot >= 0 || singularities.empty()
            || view.viewport_size.x <= 0 || view.viewport_size.y <= 0)
            return false;

        if (view_depth < 0 || view_depth > static_cast<int>(MAX_PORTAL_RECURSION))
            return false;
        if (destination_portal_slot >= 0
            && (view_depth < 1
                || destination_portal_slot >= static_cast<int>(MAX_PORTAL_VIEWS)))
            return false;

        SDL_GPUDevice* device = sp::gpu::getDevice();
        if (!device || !GpuShaderRegistry::get("singularity")) return false;

        const unsigned int color_format = sp::RenderTarget::getGpuTargetFormat();
        const unsigned int depth_format = sp::RenderTarget::getGpuDepthFormat();
        auto& offscreen_target = context.offscreens[view_depth];
        auto& overlay_target = context.overlays[view_depth];
        if (!ensureTarget(device, offscreen_target, view.viewport_size, color_format, depth_format))
            return false;
        if (!ensureTarget(device, overlay_target, view.viewport_size, color_format, 0, false))
            return false;
        context.resources_released = false;
        if (destination_portal_slot >= 0)
        {
            auto& portal_target = context.portal_targets[view_depth][destination_portal_slot];
            if (!ensureTarget(device, portal_target, view.viewport_size, color_format, depth_format))
                return false;
            context.portal_ready[view_depth][destination_portal_slot] = false;
        }
        if (!beginOffscreenPass(target, offscreen_target, view, color_format, depth_format))
            return false;

        context.current_view = view;
        context.active_target = &target;
        context.current_singularities = singularities;
        context.current_pass_depth = view_depth;
        context.current_pass_destination_slot = destination_portal_slot;
        context.overlay_ready = false;
        context.pass_active = true;
        context.frame_used_offscreen[view_depth] = true;
        active_context = &context;

        return true;
    }

    bool beginOverlayPass()
    {
        Context* context = active_context;
        if (!context || !context->pass_active) return false;
        const int depth = context->current_pass_depth;
        auto& offscreen = context->offscreens[depth];
        auto& overlay = context->overlays[depth];
        if (!overlay.color || !offscreen.depth) return false;
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        if (!commands) return false;

        sp::RenderTarget::endGpuPass();

        SDL_GPUColorTargetInfo color{};
        color.texture = overlay.color;
        color.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUDepthStencilTargetInfo depth_info{};
        depth_info.texture = offscreen.depth;
        depth_info.load_op = SDL_GPU_LOADOP_LOAD;
        depth_info.store_op = SDL_GPU_STOREOP_STORE;
        depth_info.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth_info.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth_info);
        if (!pass)
        {
            sp::RenderTarget::resumeGpuPass();
            return false;
        }
        sp::RenderTarget::pushGpuTarget(overlay.color, offscreen.depth,
            offscreen.size, overlay.format, offscreen.depth_format,
            SDL_GPU_SAMPLECOUNT_1);
        if (!sp::RenderTarget::beginGpuDirectPass(commands, pass))
        {
            SDL_EndGPURenderPass(pass);
            sp::RenderTarget::popGpuTarget();
            sp::RenderTarget::resumeGpuPass();
            return false;
        }

        context->overlay_ready = true;
        context->frame_used_overlay[depth] = true;
        return true;
    }

    // Return to the offscreen scene pass before finishPass() closes it.
    void endOverlayPass()
    {
        if (!active_context) return;
        sp::RenderTarget::endGpuPass();
        sp::RenderTarget::popGpuTarget();
        sp::RenderTarget::resumeGpuPass();
    }

    void resetPortalViews(Context& context, int depth)
    {
        if (depth < 1 || depth > static_cast<int>(MAX_PORTAL_RECURSION)) return;
        for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
            context.portal_ready[depth][n] = false;
    }

    void resetPortalView(Context& context, int depth, int slot)
    {
        if (depth < 1 || depth > static_cast<int>(MAX_PORTAL_RECURSION)
            || slot < 0 || slot >= static_cast<int>(MAX_PORTAL_VIEWS))
            return;
        context.portal_ready[depth][slot] = false;
    }

    bool beginPortalView(Context& context, sp::RenderTarget& target, int depth, int slot,
        const ViewInfo& view)
    {
        if (!enabled || active_context != nullptr || context.pass_active
            || context.active_portal_slot >= 0
            || depth < 1 || depth > static_cast<int>(MAX_PORTAL_RECURSION)
            || slot < 0 || slot >= static_cast<int>(MAX_PORTAL_VIEWS)
            || view.viewport_size.x <= 0 || view.viewport_size.y <= 0)
            return false;
        SDL_GPUDevice* device = sp::gpu::getDevice();

        if (!device || !GpuShaderRegistry::get("singularity")) return false;

        const unsigned int color_format = sp::RenderTarget::getGpuTargetFormat();
        const unsigned int depth_format = sp::RenderTarget::getGpuDepthFormat();

        auto& portal_target = context.portal_targets[depth][slot];
        if (!ensureTarget(device, portal_target, view.viewport_size, color_format, depth_format))
            return false;
        context.resources_released = false;

        context.portal_ready[depth][slot] = false;
        if (!beginOffscreenPass(target, portal_target, view, color_format, depth_format))
            return false;

        context.active_portal_slot = slot;
        context.active_portal_depth = depth;
        context.active_target = &target;
        active_context = &context;

        return true;
    }

    void endPortalView(int depth, int slot)
    {
        Context* context = active_context;
        if (!context || context->active_portal_slot != slot
            || context->active_portal_depth != depth) return;
        if (context->active_target) context->active_target->endGpuFrame();

        context->active_target = nullptr;
        context->active_portal_slot = -1;
        context->active_portal_depth = -1;
        sp::RenderTarget::popGpuTarget();
        // Leave the outer target suspended until the parent pass resumes.
        context->portal_ready[depth][slot] = true;
        context->frame_used_portal[depth][slot] = true;
        active_context = nullptr;
    }

    void markPortalUsed(Context& context, int depth, int slot)
    {
        if (depth < 1 || depth > static_cast<int>(MAX_PORTAL_RECURSION)
            || slot < 0 || slot >= static_cast<int>(MAX_PORTAL_VIEWS))
            return;
        context.frame_used_portal[depth][slot] = true;
    }

    bool isPortalReady(Context& context, int depth, int slot)
    {
        if (depth < 1 || depth > static_cast<int>(MAX_PORTAL_RECURSION)
            || slot < 0 || slot >= static_cast<int>(MAX_PORTAL_VIEWS))
            return false;
        return context.portal_ready[depth][slot];
    }

    bool finishPass()
    {
        Context* context = active_context;
        if (!context || !context->pass_active) return false;
        active_context = nullptr;

        context->pass_active = false;
        const bool has_overlay = context->overlay_ready;
        context->overlay_ready = false;
        const bool has_skybox = context->active_skybox_global != nullptr;
        const float skybox_factor = context->active_skybox_factor;
        SDL_GPUTexture* skybox_global = context->active_skybox_global;
        SDL_GPUTexture* skybox_local = context->active_skybox_local;
        context->active_skybox_global = nullptr;
        context->active_skybox_local = nullptr;
        context->active_skybox_factor = 0.0f;

        SDL_GPUDevice* device = sp::gpu::getDevice();
        const int pass_depth = context->current_pass_depth;
        const int destination_slot = context->current_pass_destination_slot;
        auto& offscreen_target = context->offscreens[pass_depth];
        auto& overlay_target = context->overlays[pass_depth];
        const ViewInfo view = context->current_view;
        sp::RenderTarget* active_target = context->active_target;
        context->active_target = nullptr;
        context->current_pass_depth = 0;
        context->current_pass_destination_slot = -1;

        if (active_target) active_target->endGpuFrame();
        sp::RenderTarget::popGpuTarget();

        const bool portal_destination = destination_slot >= 0;
        bool portal_pass_pushed = false;
        SDL_GPURenderPass* pass = nullptr;
        if (device && portal_destination)
        {
            SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
            auto& target = context->portal_targets[pass_depth][destination_slot];
            if (commands && target.color)
            {
                SDL_GPUColorTargetInfo color{};
                color.texture = target.color;
                color.clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
                color.load_op = SDL_GPU_LOADOP_CLEAR;
                color.store_op = SDL_GPU_STOREOP_STORE;

                pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
                if (pass)
                {
                    sp::RenderTarget::pushGpuTarget(target.color, nullptr, target.size,
                        target.format, 0, SDL_GPU_SAMPLECOUNT_1);
                    portal_pass_pushed = true;
                    if (!sp::RenderTarget::beginGpuDirectPass(commands, pass))
                    {
                        SDL_EndGPURenderPass(pass);
                        pass = nullptr;
                        sp::RenderTarget::popGpuTarget();
                        portal_pass_pushed = false;
                    }
                }
            }
        }
        else
        {
            pass = sp::RenderTarget::resumeGpuPass();
        }

        auto fail = [&]() -> bool
        {
            if (portal_destination && portal_pass_pushed)
            {
                sp::RenderTarget::endGpuPass();
                sp::RenderTarget::popGpuTarget();
            }
            else if (!portal_destination && !sp::RenderTarget::getGpuPass())
            {
                sp::RenderTarget::resumeGpuPass();
            }
            context->current_singularities.clear();
            return false;
        };

        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("singularity");
        if (!device || !pass || !stages || !offscreen_target.color || !overlay_target.color
            || context->current_singularities.empty())
            return fail();

        Gpu3D::setViewportFromPixels(
            portal_destination ? 0 : view.viewport_origin.x,
            portal_destination ? 0 : view.viewport_origin.y,
            view.viewport_size.x, view.viewport_size.y
        );

        // TODO: Move uniforms out of SP
        sp::gpu::SingularityFragmentUniforms uniforms{};
        uniforms.cameraPosition = glm::vec4(view.camera_position, view.time);
        uniforms.cameraRight = glm::vec4(view.camera_right, view.tan_half_fov);
        uniforms.cameraUp = glm::vec4(view.camera_up, view.aspect);
        uniforms.cameraForward = glm::vec4(view.camera_forward, view.near_plane);
        uniforms.depthParams = glm::vec4(
            view.far_plane,
            sp::gpu::isReversedDepthFormat(offscreen_target.depth_format) ? 1.0f : 0.0f,
            static_cast<float>(view.viewport_size.x),
            static_cast<float>(view.viewport_size.y)
        );
        const int portal_bank_for_blur = pass_depth + 1;
        glm::ivec2 nested_portal_size{0};
        if (pass_depth >= 1 && portal_bank_for_blur >= 1
            && portal_bank_for_blur <= static_cast<int>(MAX_PORTAL_RECURSION))
        {
            for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
            {
                if (context->portal_ready[portal_bank_for_blur][n]
                    && context->portal_targets[portal_bank_for_blur][n].color)
                {
                    nested_portal_size = context->portal_targets[portal_bank_for_blur][n].size;
                    break;
                }
            }
        }
        uniforms.counts = glm::vec4(
            static_cast<float>(context->current_singularities.size()),
            has_overlay ? 1.0f : 0.0f,
            nested_portal_size.x > 0 ? 1.5f / static_cast<float>(nested_portal_size.x) : 0.0f,
            nested_portal_size.y > 0 ? 1.5f / static_cast<float>(nested_portal_size.y) : 0.0f
        );
        if (!has_skybox)
        {
            skybox_global = ensureFallbackSkybox(device, *context);
            skybox_local = skybox_global;
        }
        if (!skybox_global || !skybox_local)
            return fail();
        uniforms.backgroundParams = glm::vec4(
            skybox_factor, has_skybox ? 1.0f : 0.0f,
            view.oblique_clipped ? 1.0f : 0.0f, 0.0f);
        uniforms.inverseClipProjection = view.oblique_clipped
            ? view.inverse_clip_projection
            : glm::mat4(1.0f);

        for (size_t n = 0; n < context->current_singularities.size() && n < MAX_SINGULARITIES; n++)
        {
            const auto& singularity = context->current_singularities[n];
            uniforms.positionRadius[n] = glm::vec4(singularity.position, singularity.radius);
            uniforms.params[n] = glm::vec4(
                static_cast<float>(singularity.type),
                singularity.lensing_strength,
                singularity.ring_inner_scale,
                singularity.ring_outer_scale
            );
            uniforms.params2[n] = glm::vec4(
                singularity.brightness,
                singularity.glow_strength,
                singularity.spin_speed,
                static_cast<float>(singularity.portal_slot)
            );
        }

        const int portal_bank = pass_depth + 1;
        const bool has_portal_bank = portal_bank >= 1
            && portal_bank <= static_cast<int>(MAX_PORTAL_RECURSION);
        SDL_GPUTexture* textures[2 + MAX_PORTAL_VIEWS + 3] = {
            offscreen_target.color, offscreen_target.depth
        };
        SDL_GPUSampler* samplers[2 + MAX_PORTAL_VIEWS + 3] = {
            sp::gpu::linearClampSampler(device),
            sp::gpu::nearestClampSampler(device)
        };

        for (unsigned int n = 0; n < MAX_PORTAL_VIEWS; n++)
        {
            const bool ready = has_portal_bank
                && context->portal_ready[portal_bank][n]
                && context->portal_targets[portal_bank][n].color;
            textures[2 + n] = ready
                ? context->portal_targets[portal_bank][n].color
                : offscreen_target.color;
            samplers[2 + n] = sp::gpu::linearClampSampler(device);
        }

        textures[2 + MAX_PORTAL_VIEWS] = has_overlay && overlay_target.color
            ? overlay_target.color
            : offscreen_target.color;
        samplers[2 + MAX_PORTAL_VIEWS] = sp::gpu::linearClampSampler(device);
        textures[2 + MAX_PORTAL_VIEWS + 1] = skybox_global;
        samplers[2 + MAX_PORTAL_VIEWS + 1] = sp::gpu::linearClampSampler(device);
        textures[2 + MAX_PORTAL_VIEWS + 2] = skybox_local;
        samplers[2 + MAX_PORTAL_VIEWS + 2] = sp::gpu::linearClampSampler(device);

        bool drew = Gpu3D::drawPostQuadCustom(
            device, stages, textures, samplers, 2 + MAX_PORTAL_VIEWS + 3, &uniforms,
            sizeof(uniforms), Gpu3D::Blend::PremultipliedAlpha,
            Gpu3D::DepthWrite::Off
        );

        if (portal_destination)
        {
            if (portal_pass_pushed)
            {
                sp::RenderTarget::endGpuPass();
                sp::RenderTarget::popGpuTarget();
            }
            if (drew && pass_depth >= 1 && pass_depth <= static_cast<int>(MAX_PORTAL_RECURSION)
                && destination_slot < static_cast<int>(MAX_PORTAL_VIEWS))
            {
                context->portal_ready[pass_depth][destination_slot] = true;
                context->frame_used_portal[pass_depth][destination_slot] = true;
            }
        }
        else if (!drew)
        {
            if (!sp::RenderTarget::getGpuPass()) sp::RenderTarget::resumeGpuPass();
        }

        context->current_singularities.clear();
        return drew;
    }

    bool isPassActive()
    {
        return active_context && active_context->pass_active;
    }

    void setPassDepthInfo(float far_plane, const glm::mat4& inverse_clip_projection,
        bool oblique_clipped)
    {
        if (!active_context || !active_context->pass_active) return;
        active_context->current_view.far_plane = far_plane;
        active_context->current_view.inverse_clip_projection = inverse_clip_projection;
        active_context->current_view.oblique_clipped = oblique_clipped;
    }

    bool isSuppressed(sp::ecs::Entity entity)
    {
        if (!isPassActive()) return false;

        const auto& singularities = active_context->current_singularities;
        return std::find_if(singularities.begin(), singularities.end(),
            [&](const VisibleSingularity& singularity) { return singularity.entity == entity; }
        ) != singularities.end();
    }

    bool isInFrontOfSingularity(const glm::vec3& position)
    {
        if (!active_context || !active_context->pass_active) return false;
        const auto& view = active_context->current_view;
        const float point_depth = glm::dot(position - view.camera_position, view.camera_forward);
        for (const auto& singularity : active_context->current_singularities)
        {
            const float singularity_depth = glm::dot(
                singularity.position - view.camera_position, view.camera_forward);
            if (point_depth < singularity_depth)
                return true;
        }
        return false;
    }

    void shutdown()
    {
        for (auto* context : contexts)
            releaseContextResources(*context);
        active_context = nullptr;
    }
}
