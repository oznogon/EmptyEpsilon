#include "rotatingModelView.h"
#include <i18n.h>
#include "engine.h"
#include "featureDefs.h"

#include "shaderRegistry.h"
#include "systems/rendering.h"
#include "gpuRender3D.h"
#include <graphics/renderTarget.h>
#include <SDL3/SDL_gpu.h>

#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>

#include <algorithm>

#ifdef DEBUG
#include "gui/gui2_label.h"
#include "gui/gui2_panel.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_slider.h"
#include "gui/gui2_togglebutton.h"
#endif

GuiRotatingModelView::GuiRotatingModelView(GuiContainer* owner, string id, sp::ecs::Entity& entity)
: GuiElement(owner, id), entity(entity)
{
}

void GuiRotatingModelView::onDraw(sp::RenderTarget& renderer)
{
    if (rect.size.x <= 0 || rect.size.y <= 0) return;

    auto mrc = entity.getComponent<MeshRenderComponent>();
    if (!mrc) return;

    renderer.finish();

    // The model gets the element minus whatever a subclass reserved at the
    // bottom for its own controls.
    auto view_rect = rect;
    view_rect.size.y = rect.size.y - bottom_inset;
    if (view_rect.size.y <= 0.f) return;

    float camera_fov = 60.0f;
    auto p0 = renderer.virtualToPixelPosition(view_rect.position);
    auto p1 = renderer.virtualToPixelPosition(view_rect.position + view_rect.size);
    Gpu3D::setViewportFromPixels(p0.x, p0.y, p1.x - p0.x, p1.y - p0.y);
    // Recreate the pass for the preview viewport and clear its depth, matching
    // the main 3D viewport path. Drawing into the shared GUI pass can retain
    // the full-target viewport/scissor state, which clips the model out.
    sp::RenderTarget::clearGpuDepthRect(p0.x, p0.y, p1.x - p0.x, p1.y - p0.y);

    if (!mrc->getMesh()) return;
    auto mesh_radius = mrc->getMesh()->greatest_distance_from_center * mrc->scale;
    float near_clip_boundary = 1.f;

    float aspect_ratio = view_rect.size.x / view_rect.size.y;
    auto projection_matrix = glm::perspective(glm::radians(camera_fov), aspect_ratio, near_clip_boundary, 25000.f);

    // Calculate distance needed to fit the model in both dimensions based on
    // the element's aspect ratio.
    float vertical_fov_rad = glm::radians(camera_fov / 2.0f);
    float horizontal_fov_rad = glm::atan(glm::tan(vertical_fov_rad) * aspect_ratio);

    float view_distance = glm::max(mesh_radius / glm::tan(vertical_fov_rad), mesh_radius / glm::tan(horizontal_fov_rad)) / (desired_fill_percentage * zoom_level);

    // Camera coordinates: X across (left-to-right), Y up, Z towards.
    auto view_matrix = glm::rotate(glm::identity<glm::mat4>(), glm::radians(90.f), glm::vec3(1.f, 0.f, 0.f));
    view_matrix = glm::scale(view_matrix, glm::vec3(1.f, 1.f, -1.f));
    // TODO: This could be better
    if (height)
        view_matrix = glm::translate(view_matrix, glm::vec3(0.f, height, height));
    view_matrix = glm::translate(view_matrix, glm::vec3(0.f, -1.f * view_distance - near_clip_boundary, 0.f));

    // Apply rotation
    if (manual_rotation_mode)
    {
        view_matrix = glm::rotate(view_matrix, glm::radians(manual_rotation_x), glm::vec3(1.f, 0.f, 0.f));
        view_matrix = glm::rotate(view_matrix, glm::radians(manual_rotation_z), glm::vec3(0.f, 0.f, 1.f));
    }
    else
    {
        view_matrix = glm::rotate(view_matrix, glm::radians(-30.f), glm::vec3(1.f, 0.f, 0.f));
        if (is_rotating)
            view_matrix = glm::rotate(view_matrix, glm::radians(engine->getElapsedTime() * 360.0f / 10.0f), glm::vec3(0.f, 0.f, 1.f));
        else if (angle)
            view_matrix = glm::rotate(view_matrix, glm::radians(angle), glm::vec3(0.f, 0.f, 1.f));
    }

    Gpu3D::setPassState(Gpu3D::Blend::Opaque, Gpu3D::DepthWrite::On);

    ShaderRegistry::updateProjectionView(projection_matrix, view_matrix);

    auto model_matrix = calculateModelMatrix(glm::vec2{}, 0.f, mrc->mesh_offset, mrc->scale);

    MeshDrawOptions options;
    // The preview view matrix mirrors Z, which flips triangle winding. Keep
    // backface culling off so models don't disappear on Metal. The preview
    // pass clears its depth above, so depth testing is safe and sorts the
    // front and back faces correctly.
    options.cull_backfaces = false;
    // Use a fixed studio light; the normal active-camera light direction is
    // meaningless for this isolated preview camera.
    options.override_light_directions = true;
    options.ambient_light_direction = glm::normalize(glm::vec3(0.3f, 0.6f, 0.5f));
    options.specular_light_direction = glm::normalize(glm::vec3(-0.4f, 0.7f, 0.8f));
#ifdef DEBUG
    mrc->getNormalTexture();
    mrc->getSpecularTexture();
    mrc->getIlluminationTexture();
    mrc->getTexture();

    // Compute light direction once; used for model shading.
    const float debug_az = glm::radians(debug_light_azimuth);
    const float debug_el = glm::radians(debug_light_elevation);
    const glm::vec3 debug_light_dir = glm::normalize(glm::vec3{
        glm::cos(debug_el) * glm::sin(debug_az),
        glm::cos(debug_el) * glm::cos(debug_az),
        glm::sin(debug_el)
    });

    options.base_texture = debugBaseTexture(mrc->getTexture(), debug_base_texture);
    options.use_normal_map = debug_show_normal_map;
    options.use_mipmaps = debug_mipmap_filtering;
    options.override_light_directions = true;
    options.ambient_light_direction = debug_light_dir;
    options.specular_light_direction = debug_light_dir;
#endif

    renderMeshGpu(*mrc, model_matrix, static_cast<int>(Gpu3D::currentBlend()),
        static_cast<int>(Gpu3D::currentDepthWrite()), engine->getElapsedTime(), &options);

    Gpu3D::setPassState(Gpu3D::Blend::Alpha, Gpu3D::DepthWrite::Off);
    Gpu3D::setViewportFromPixels(0, 0, renderer.getPhysicalSize().x, renderer.getPhysicalSize().y);
    if (auto* pass = sp::RenderTarget::getGpuPass())
    {
        SDL_Rect scissor{0, 0, renderer.getPhysicalSize().x, renderer.getPhysicalSize().y};
        SDL_SetGPUScissor(pass, &scissor);
    }
}

bool GuiRotatingModelView::onMouseWheelScroll(glm::vec2 position, float value)
{
    // Positive value = scroll up = zoom in, negative value = scroll down = zoom out
    zoom_level += value * 0.5f;

    // Clamp zoom level to reasonable bounds
    zoom_level = glm::clamp(zoom_level, 0.3f, 5.0f);

    return true;
}

GuiRotatingModelView* GuiRotatingModelView::setFillPercentage(float percentage)
{
    desired_fill_percentage = glm::clamp(percentage, 0.3f, 2.0f);
    return this;
}

GuiRotatingModelView* GuiRotatingModelView::setZoom(float zoom)
{
    zoom_level = glm::clamp(zoom, 0.3f, 5.0f);
    return this;
}

GuiRotatingModelView* GuiRotatingModelView::setManualRotationAllowed(bool allowed)
{
    manual_rotation_allowed = allowed;
    return this;
}

GuiRotatingModelView* GuiRotatingModelView::setBottomInset(float height)
{
    bottom_inset = std::max(0.0f, height);
    return this;
}

bool GuiRotatingModelView::onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id)
{
    if (!manual_rotation_allowed || button != sp::io::Pointer::Button::Left) return false;

    mouse_down = true;
    is_dragging = false;
    mouse_down_position = position;
    return true;

    return false;
}

void GuiRotatingModelView::onMouseDrag(glm::vec2 position, sp::io::Pointer::ID id)
{
    if (!manual_rotation_allowed || !mouse_down) return;

    glm::vec2 drag_delta = position - mouse_down_position;

    // Only register as a drag with significant movement
    float drag_threshold = 2.0f;
    if (!is_dragging && glm::length(drag_delta) > drag_threshold)
    {
        is_dragging = true;
        manual_rotation_mode = true;
    }

    if (is_dragging)
    {
        // Update rotation based on drag
        // Degrees per pixel
        float sensitivity = 0.5f;
        // Horizontal: drag X, model Z; Vertical: drag y, model X
        // Both are intentionally inverted so that click-drag rotates model
        // as if pulling it at the clicked point
        manual_rotation_z -= drag_delta.x * sensitivity;
        manual_rotation_x -= drag_delta.y * sensitivity;

        // Clamp X rotation to prevent flipping
        manual_rotation_x = glm::clamp(manual_rotation_x, -89.0f, 89.0f);

        // Normalize Z rotation
        manual_rotation_z = fmod(manual_rotation_z, 360.0f);
        if (manual_rotation_z < 0.0f) manual_rotation_z += 360.0f;

        // Update mouse down position for next frame
        mouse_down_position = position;
    }
}

void GuiRotatingModelView::onMouseUp(glm::vec2 position, sp::io::Pointer::ID id)
{
    if (!manual_rotation_allowed || !mouse_down) return;

    // Reset to default rotation behavior on single click
    if (!is_dragging)
    {
        manual_rotation_mode = false;
        manual_rotation_x = -30.0f;
        manual_rotation_z = 0.0f;
        zoom_level = 1.0f;
    }

    mouse_down = false;
    is_dragging = false;
}

void GuiRotatingModelView::setCameraZoomFactor(float new_factor)
{
    zoom_level = std::max(0.1f, new_factor);
}

void GuiRotatingModelView::setCameraRotation(float new_angle)
{
    // Validate angle
    angle = std::fmod(new_angle, 360.0f);
    if (angle < 0.0f) angle += 360.0f;
    angle = new_angle;
}

void GuiRotatingModelView::setCameraHeight(float new_height)
{
    height = new_height;
}

#ifdef DEBUG
GuiRotatingModelDebugView::GuiRotatingModelDebugView(GuiContainer* owner, string id, sp::ecs::Entity& entity)
: GuiRotatingModelView(owner, id, entity)
{
    constexpr float label_h = 20.f;
    constexpr float row_h = 56.f;
    constexpr float row_gap = 10.f;
    constexpr float panel_margin = 8.f;
    constexpr float panel_h = row_h * 2.f + row_gap + panel_margin * 2.f;

    // Two rows of equal-width cells, laid out by the gui layout engine so the
    // controls follow the width of whatever container the view sits in.
    auto* panel = (new GuiPanel(this, id + "_DEBUG_PANEL"))
        ->setPosition(0.f, 0.f, sp::Alignment::BottomLeft)
        ->setSize(GuiElement::GuiSizeMax, panel_h);
    auto* rows = new GuiElement(panel, id + "_DEBUG_ROWS");
    rows->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    rows->setAttribute("margin", string(static_cast<int>(panel_margin)));

    // Keep the 3D viewport above the panel.
    setBottomInset(panel_h);

    const auto addRow = [&](const string& row_id, float gap_below)
    {
        auto* row = new GuiElement(rows, row_id);
        row->setSize(GuiElement::GuiSizeMax, row_h)->setAttribute("layout", "horizontal");
        // margin: left/right, top, bottom
        row->setAttribute("margin", "0, 0, " + string(static_cast<int>(gap_below)));
        return row;
    };

    // Cells share the row width evenly; each holds an optional caption above
    // its control.
    const auto addCell = [&](GuiElement* row, const string& cell_id, const string& caption)
    {
        auto* cell = new GuiElement(row, cell_id);
        cell->setSize(GuiElement::GuiSizeMax, row_h)->setAttribute("layout", "vertical");
        cell->setAttribute("margin", "4");
        if (caption.empty())
            (new GuiElement(cell, cell_id + "_SPACER"))->setSize(GuiElement::GuiSizeMax, label_h);
        else
            (new GuiLabel(cell, cell_id + "_LABEL", caption, label_h))->setSize(GuiElement::GuiSizeMax, label_h);
        return cell;
    };

    auto* top_row = addRow(id + "_ROW_TOP", row_gap);

    // Toggles the normal map off so its contribution can be judged against the
    // flat-shaded model. State is shown by the toggle style, not the text.
    (new GuiToggleButton(addCell(top_row, id + "_NM", ""), id + "_NM_BTN", tr("debug", "Normal"),
        [this](bool active) { setDebugShowNormalMap(active); }))
        ->setValue(true)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    // Off reverts minification to the base level for this draw only, which is
    // how the model looked before textures carried mip chains.
    (new GuiToggleButton(addCell(top_row, id + "_MIP", ""), id + "_MIP_BTN", tr("debug", "Mipmap"),
        [this](bool active) { setDebugMipmapFiltering(active); }))
        ->setValue(true)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    (new GuiSelector(addCell(top_row, id + "_TEX", tr("debug", "Base map")), id + "_TEX_SELECTOR",
        [this](int index, string) { setDebugBaseTexture(static_cast<DebugBaseTexture>(index)); }))
        ->setOptions({"Model", "Checker", "Mipmap"})
        ->setSelectionIndex(0)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    auto* bottom_row = addRow(id + "_ROW_BOTTOM", 0.f);

    (new GuiSlider(addCell(bottom_row, id + "_AZ", tr("debug", "Light azimuth")), id + "_AZ_SLIDER", -180.f, 180.f, 45.f,
        [this](float value) { setDebugLightAzimuth(value); }))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    (new GuiSlider(addCell(bottom_row, id + "_EL", tr("debug", "Light elevation")), id + "_EL_SLIDER", -90.f, 90.f, 45.f,
        [this](float value) { setDebugLightElevation(value); }))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
}
#endif
