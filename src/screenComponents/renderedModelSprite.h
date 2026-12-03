#pragma once

#include "gui/gui2_element.h"
#include "components/rendering.h"
#include <memory>

struct SDL_GPUTexture;
namespace sp { class GpuTextureReference; }

class GuiRenderedModelSprite : public GuiElement
{
private:
    sp::ecs::Entity &entity;
    SDL_GPUTexture* gpu_render_texture = nullptr;
    SDL_GPUTexture* gpu_depth_texture = nullptr;
    std::unique_ptr<sp::GpuTextureReference> gpu_texture_reference;
    unsigned int gpu_color_format = 0;
    unsigned int gpu_depth_format = 0;
    float zoom_factor = 1.0f;
    float height = -1.0f;
    float angle = 90.0f;
    bool needs_rerender = true;
    glm::ivec2 last_render_size{0, 0};
public:
    GuiRenderedModelSprite(GuiContainer* owner, string id, sp::ecs::Entity& entity);
    ~GuiRenderedModelSprite() override;

    virtual void onDraw(sp::RenderTarget& target) override;

    void refresh() { needs_rerender = true; }
    void setCameraZoomFactor(float new_factor);
    float getCameraZoomFactor() { return zoom_factor; }
    void setCameraRotation(float new_angle);
    float getCameraRotation() { return angle; }
    void setCameraHeight(float new_height);
    float getCameraHeight() { return height; }
private:
    bool renderToTexture(sp::RenderTarget& renderer, glm::ivec2 size);
};
