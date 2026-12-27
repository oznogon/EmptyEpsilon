#include "planet.h"
#include "components/rendering.h"
#include "engine.h"
#include "textureManager.h"
#include "gpuRender3D.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>
#include <graphics/gpuTexture.h>
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>


static Mesh* planet_mesh[16];
static SDL_GPUBuffer* planet_ring_vertex_buffer = nullptr;
static SDL_GPUBuffer* planet_ring_index_buffer = nullptr;

class PlanetMeshGenerator
{
public:
    std::vector<MeshVertex> vertices;
    int max_iterations;

    PlanetMeshGenerator(int iterations)
    {
        max_iterations = iterations;

        createFace(0, glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), glm::vec3(1, 0, 0), glm::vec2(0, 1), glm::vec2(0, 0.5), glm::vec2(0.25, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(1, 0, 0), glm::vec3(0,-1, 0), glm::vec2(0.25, 1), glm::vec2(0.25, 0.5), glm::vec2(0.5, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(0,-1, 0), glm::vec3(-1, 0, 0), glm::vec2(0.5, 1), glm::vec2(0.5, 0.5), glm::vec2(0.75, 0.5));
        createFace(0, glm::vec3(0, 0, 1), glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec2(0.75, 1), glm::vec2(0.75, 0.5), glm::vec2(1.0, 0.5));

        createFace(0, glm::vec3(0, 0,-1), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec2(0, 0), glm::vec2(0.25, 0.5), glm::vec2(0.0, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(0,-1, 0), glm::vec3(1, 0, 0), glm::vec2(0.25, 0), glm::vec2(0.5, 0.5), glm::vec2(0.25, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(-1, 0, 0), glm::vec3(0,-1, 0), glm::vec2(0.5, 0), glm::vec2(0.75, 0.5), glm::vec2(0.5, 0.5));
        createFace(0, glm::vec3(0, 0,-1), glm::vec3(0,1, 0), glm::vec3(-1, 0, 0), glm::vec2(0.75, 0), glm::vec2(1.0, 0.5), glm::vec2(0.75, 0.5));

        for(unsigned int n=0; n<vertices.size(); n++)
        {
            float u = vec2ToAngle(glm::vec2(vertices[n].position[1], vertices[n].position[0])) / 360.0f;
            if (u < 0.0f)
                u = 1.0f + u;
            if (std::abs(u - vertices[n].uv[0]) > 0.5f)
                u += 1.0f;
            vertices[n].uv[0] = u;
            vertices[n].uv[1] = 0.5f + vec2ToAngle(glm::vec2(glm::length(glm::vec2(vertices[n].position[0], vertices[n].position[1])), -vertices[n].position[2])) / 180.0f;
        }
    }

    void createFace(int iteration, glm::vec3 v0, glm::vec3 v1, glm::vec3 v2, glm::vec2 uv0, glm::vec2 uv1, glm::vec2 uv2)
    {
        if (iteration < max_iterations)
        {
            glm::vec3 v01 = v0 + v1;
            glm::vec3 v12 = v1 + v2;
            glm::vec3 v02 = v0 + v2;
            glm::vec2 uv01 = (uv0 + uv1) / 2.0f;
            glm::vec2 uv12 = (uv1 + uv2) / 2.0f;
            glm::vec2 uv02 = (uv0 + uv2) / 2.0f;
            v01 /= glm::length(v01);
            v12 /= glm::length(v12);
            v02 /= glm::length(v02);
            createFace(iteration + 1, v0, v01, v02, uv0, uv01, uv02);
            createFace(iteration + 1, v01, v1, v12, uv01, uv1, uv12);
            createFace(iteration + 1, v01, v12, v02, uv01, uv12, uv02);
            createFace(iteration + 1, v2, v02, v12, uv2, uv02, uv12);
        }else{
            vertices.emplace_back();
            vertices.back().position[0] = v0.x;
            vertices.back().position[1] = v0.y;
            vertices.back().position[2] = v0.z;
            vertices.back().normal[0] = v0.x;
            vertices.back().normal[1] = v0.y;
            vertices.back().normal[2] = v0.z;
            vertices.back().uv[0] = uv0.x;
            vertices.back().uv[1] = uv0.y;

            vertices.emplace_back();
            vertices.back().position[0] = v1.x;
            vertices.back().position[1] = v1.y;
            vertices.back().position[2] = v1.z;
            vertices.back().normal[0] = v1.x;
            vertices.back().normal[1] = v1.y;
            vertices.back().normal[2] = v1.z;
            vertices.back().uv[0] = uv1.x;
            vertices.back().uv[1] = uv1.y;

            vertices.emplace_back();
            vertices.back().position[0] = v2.x;
            vertices.back().position[1] = v2.y;
            vertices.back().position[2] = v2.z;
            vertices.back().normal[0] = v2.x;
            vertices.back().normal[1] = v2.y;
            vertices.back().normal[2] = v2.z;
            vertices.back().uv[0] = uv2.x;
            vertices.back().uv[1] = uv2.y;
        }
    }
};

void PlanetRenderSystem::update(float delta)
{
}

void PlanetRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, PlanetRender& pr)
{
    float distance = glm::length(camera_position - glm::vec3(transform.getPosition().x, transform.getPosition().y, pr.distance_from_movement_plane));

    //view_scale ~= about the size the planet is on the screen.
    float view_scale = pr.size / distance;
    int level_of_detail = 4;
    if (view_scale < 0.01f)
        level_of_detail = 2;
    if (view_scale < 0.1f)
        level_of_detail = 3;

    if (pr.texture != "" && pr.size > 0)
    {
        if (!planet_mesh[level_of_detail])
        {
            PlanetMeshGenerator planet_mesh_generator(level_of_detail);
            planet_mesh[level_of_detail] = new Mesh(std::move(planet_mesh_generator.vertices));
        }

        auto position = transform.getPosition();
        auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, pr.distance_from_movement_plane });
        model_matrix = glm::rotate(model_matrix, glm::radians(transform.getRotation()), glm::vec3{ 0.f, 0.f, 1.f });

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planet");
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (pipeline && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.texture), gpu_texture, sampler))
        {
            auto planet_matrix = glm::scale(model_matrix, glm::vec3(pr.size));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            Gpu3D::pushVertexModel(commands, planet_matrix);
            Gpu3D::pushPlanet(commands,
                Gpu3D::specularDirection(planet_matrix * glm::vec4{glm::vec3{0.f}, 1.f}),
                glm::vec4(1.0f), glm::vec4(pr.atmosphere_color, 1.0f), engine->getElapsedTime());
            Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
            planet_mesh[level_of_detail]->renderGpu(pass);
        }
    }
}

void PlanetRenderSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity e, glm::vec2 screen_position, float scale, float rotation, PlanetRender& component)
{
    auto physics = e.getComponent<sp::Physics>();
    if (physics)
    {
        renderer.fillCircle(screen_position, physics->getSize().x * scale, glm::u8vec4(component.atmosphere_color * 255.f, 128));
    }
}

void PlanetTransparentRenderSystem::update(float delta)
{
}

void PlanetTransparentRenderSystem::render3D(sp::ecs::Entity e, sp::Transform& transform, PlanetRender& pr)
{
    float distance = glm::length(camera_position - glm::vec3(transform.getPosition().x, transform.getPosition().y, pr.distance_from_movement_plane));

    // view_scale ~= about the size the planet is on the screen.
    float view_scale = pr.size / distance;
    int level_of_detail = 4;
    if (view_scale < 0.01f) level_of_detail = 2;
    if (view_scale < 0.1f) level_of_detail = 3;

    auto position = transform.getPosition();
    auto model_matrix = glm::translate(glm::identity<glm::mat4>(), glm::vec3{ position.x, position.y, pr.distance_from_movement_plane });
    model_matrix = glm::rotate(model_matrix, glm::radians(transform.getRotation()), glm::vec3{ 0.f, 0.f, 1.f });

    // Generate a radial texture and render it as a ring around the planet, if
    // enabled.
    if (pr.ring)
    {
        const float inner_radius = std::max(0.0f, pr.size * pr.ring_relative_radius);
        const float ring_width = std::max(0.0f, pr.ring_width);
        const float outer_radius = inner_radius + ring_width;

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planetRing");

        if (outer_radius > 0.0f
            && ring_width > 0.0f
            && device
            && pass
            && commands
            && stages
        )
        {
            // Add a ring vertex buffer if we don't already have one.
            if (!planet_ring_vertex_buffer)
            {
                static const float vertices[] = {
                    -1.0f, -1.0f, 0.0f, 1.0f, -1.0f, 0.0f,
                    1.0f, 1.0f, 0.0f, -1.0f, 1.0f, 0.0f
                };
                planet_ring_vertex_buffer = Gpu3D::createStaticBuffer(
                    device, vertices, sizeof(vertices), false);
                static const uint16_t indices[] = {0, 2, 1, 0, 3, 2};
                planet_ring_index_buffer = Gpu3D::createStaticBuffer(
                    device, indices, sizeof(indices), true);
            }

            // Draw the ring around the planet's equator.
            // TODO: Tilt the ring? Or tilt the whole planet?
            SDL_GPUGraphicsPipeline* pipeline = Gpu3D::getPipeline(device, stages,
                &Gpu3D::positionLayout(), Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off,
                Gpu3D::DepthTest::On, Gpu3D::Cull::None, Gpu3D::Topology::Triangles);
            if (pipeline && planet_ring_vertex_buffer && planet_ring_index_buffer)
            {
                auto ring_matrix = glm::translate(glm::identity<glm::mat4>(),
                    glm::vec3{position.x, position.y, pr.distance_from_movement_plane});
                ring_matrix = glm::scale(ring_matrix, glm::vec3{outer_radius, outer_radius, 1.0f});
                SDL_BindGPUGraphicsPipeline(pass, pipeline);

                Gpu3D::pushVertexModel(commands, ring_matrix);
                Gpu3D::pushPlanetRing(commands,
                    glm::vec4(pr.ring_color, 1.0f), inner_radius / outer_radius,
                    pr.getRingBandFrequency(), pr.getRingBandContrast(),
                    pr.getRingGaps(), pr.getRingOpacity());
                SDL_GPUBuffer* vbos[] = {planet_ring_vertex_buffer};
                Gpu3D::bindBuffersAndDraw(pass, vbos, 1, planet_ring_index_buffer, 6, 0);
            }
        }
    }

    if (pr.cloud_texture != "" && pr.cloud_size > 0)
    {
        if (!planet_mesh[level_of_detail])
        {
            PlanetMeshGenerator planet_mesh_generator(level_of_detail);
            planet_mesh[level_of_detail] = new Mesh(std::move(planet_mesh_generator.vertices));
        }

        SDL_GPUDevice* device = sp::gpu::getDevice();
        SDL_GPURenderPass* pass = sp::RenderTarget::getGpuPass();
        SDL_GPUCommandBuffer* commands = sp::RenderTarget::getGpuCommands();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("planet");
        SDL_GPUGraphicsPipeline* pipeline = (device && pass && stages) ? Gpu3D::getPipeline(device,
            stages, &Gpu3D::meshLayout(), Gpu3D::currentBlend(), Gpu3D::currentDepthWrite(),
            Gpu3D::DepthTest::On, Gpu3D::Cull::Back, Gpu3D::Topology::Triangles) : nullptr;
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;

        if (pipeline && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.cloud_texture), gpu_texture, sampler))
        {
            auto cloud_matrix = glm::scale(model_matrix, glm::vec3(pr.cloud_size));
            cloud_matrix = glm::rotate(cloud_matrix, glm::radians(engine->getElapsedTime() * 1.0f), glm::vec3(0.f, 0.f, 1.f));
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            Gpu3D::pushVertexModel(commands, cloud_matrix);
            Gpu3D::pushPlanet(commands,
                Gpu3D::specularDirection(cloud_matrix * glm::vec4{glm::vec3{0.f}, 1.f}),
                glm::vec4(1.0f), glm::vec4(0.0f), engine->getElapsedTime());
            Gpu3D::bindOneSampler(pass, gpu_texture, sampler);
            planet_mesh[level_of_detail]->renderGpu(pass);
        }
    }

    if (pr.atmosphere_texture != "" && pr.atmosphere_size > 0)
    {
        SDL_GPUDevice* device = sp::gpu::getDevice();
        const sp::gpu::ShaderStages* stages = GpuShaderRegistry::get("billboard");
        SDL_GPUTexture* gpu_texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
        if (device && stages
            && Gpu3D::resolveTexture(device, textureManager.getTexture(pr.atmosphere_texture), gpu_texture, sampler))
        {
            glm::vec4 color(pr.atmosphere_color, pr.atmosphere_size * 2.0f);
            Gpu3D::drawBillboard(device, stages, gpu_texture, sampler,
                glm::vec3(position, pr.distance_from_movement_plane), color, 0.0f, {0.0f, 0.0f}, 0.0f,
                Gpu3D::currentBlend(), Gpu3D::currentDepthWrite());
        }
    }
}
