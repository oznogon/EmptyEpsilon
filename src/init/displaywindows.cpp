#include "displaywindows.h"
#include "main.h"
#include <preferenceManager.h>
#include "windowManager.h"
#include "engineThrusterEffect.h"
#include "cosmeticShaders.h"
#include "singularityRenderer.h"

#include "menus/luaConsole.h"
#include "menus/shipSelectionScreen.h"

#include "gui/debugRenderer.h"
#include "gui/hotkeyConfig.h"
#include "gui/mouseRenderer.h"
#include "gui/gui2_canvas.h"
#include "gpuShaderRegistry.h"
#include <graphics/gpuContext.h>

class DebugVisibilityToggle : public Renderable
{
public:
    DebugVisibilityToggle(RenderLayer* layer, DebugRenderer* renderer)
    : Renderable(layer), renderer(renderer) {}

    void render(sp::RenderTarget&) override
    {
        if (keys.debug_show.isDiscreteStepDown())
            renderer->setVisible(!renderer->isVisible());
    }

private:
    DebugRenderer* renderer;
};

bool createDisplayWindows()
{
    // Setup the rendering layers.
    defaultRenderLayer = new RenderLayer();
    consoleRenderLayer = new RenderLayer(defaultRenderLayer);
    mouseLayer = new RenderLayer(consoleRenderLayer);
    glitchPostProcessor = new PostProcessor("shaders/glitch", mouseLayer);
    glitchPostProcessor->enabled = false;
    warpPostProcessor = new PostProcessor("shaders/warp", glitchPostProcessor);
    warpPostProcessor->enabled = false;

    // Map cosmetic shader filenames to their GPU registry entries.
    PostProcessor::setShaderLookup([](const string& name) -> const sp::gpu::ShaderStages* {
        string key = name;
        const string prefix = "shaders/";

        if (key.substr(0, prefix.size()) == prefix)
            key = key.substr(prefix.size());
        for (auto& c : key) if (c == '/') c = '_';

        return GpuShaderRegistry::get(key);
    });

    // Discover cosmetic full-screen shaders as precompiled SPIR-V pairs in the
    // resource provider.
    cosmeticShaders.clear();
    {
        RenderChain* inner = warpPostProcessor;
        for (auto& shader : CosmeticShaders::discover())
        {
            string name = shader.name;
            string pref_key = "cosmetic_shader_" + name;
            bool enabled = PreferencesManager::get(pref_key, "0").toInt() != 0;
            auto* pp = new PostProcessor("shaders/cosmetic/" + name, inner);
            pp->enabled = enabled;
            cosmeticShaders.push_back({name, pp});
            inner = pp;
            GpuShaderRegistry::addDynamic("cosmetic_" + name,
                shader.vert.data(), shader.vert.size(),
                shader.frag.data(), shader.frag.size());
        }
    }

    // Shader-driven impulse engine thruster effect. On by default.
    EngineThrusterEffect::setEnabled(PreferencesManager::get("engine_thruster_shader", "1") == "1");

    // Optional shader-based black hole and wormhole rendering. Off by default.
    SingularityRenderPass::setEnabled(PreferencesManager::get("singularity_shader", "0") == "1");

    new LuaConsole();

    auto debug_canvas = new GuiCanvas(mouseLayer);
    auto debug_renderer = new DebugRenderer(debug_canvas);
    debug_renderer
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(400.0f, 175.0f);
#ifndef DEBUG
    debug_renderer->hide();
#endif
    new DebugVisibilityToggle(mouseLayer, debug_renderer);

    // Native behavior: GUI stays on a 1200x900 virtual canvas; Window scales
    // the physical window/fullscreen surface and setupView() adjusts the
    // virtual aspect to match.
    const glm::vec2 virtual_size{1200.0f, 900.0f};
    int fsaa = 0;
    Window::Mode fullscreen = (Window::Mode)PreferencesManager::get("fullscreen", "1").toInt();
    bool vsync = PreferencesManager::get("vsync", "1") == "1";

    if (PreferencesManager::get("fsaa").toInt() > 0)
    {
        fsaa = PreferencesManager::get("fsaa").toInt();
        if (fsaa < 2) fsaa = 2;
    }

#ifndef ANDROID
    if (PreferencesManager::get("touchscreen").toInt() == 0)
    {
        engine->registerObject("mouseRenderer", new MouseRenderer(mouseLayer));
        P<MouseRenderer> mouse_renderer = engine->getObject("mouseRenderer");
    }
#endif

    windows.push_back(new Window(virtual_size, fullscreen,
        cosmeticShaders.empty() ? static_cast<RenderChain*>(warpPostProcessor)
                                : static_cast<RenderChain*>(cosmeticShaders.back().processor),
        fsaa, vsync));
    window_render_layers.push_back(defaultRenderLayer);

    auto n = PreferencesManager::get("multimonitor", "0").toInt();
    if (n != 0)
    {
        int num_displays = 0;
        SDL_free(SDL_GetDisplays(&num_displays));

        // Cap fullscreen multimonitor displays to the number of displays.
        if (n < 2 || (fullscreen != Window::Mode::Window && n > num_displays))
            n = num_displays;

        SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");

        while (static_cast<int>(windows.size()) < n)
        {
            auto wrl = new RenderLayer();
            auto ml = new RenderLayer(wrl);
            new MouseRenderer(ml);
            windows.push_back(new Window(virtual_size, fullscreen, ml, fsaa, vsync));
            window_render_layers.push_back(wrl);
            new SecondMonitorScreen(static_cast<int>(windows.size() - 1));
        }
    }

    for (size_t n = 0; n < windows.size(); n++)
    {
        P<Window> window = windows[n];
        string postfix = "";

        if (n > 0) postfix = " - " + string(static_cast<int>(n));

        if (PreferencesManager::get("instance_name") != "")
            window->setTitle("EmptyEpsilon - " + PreferencesManager::get("instance_name") + postfix);
        else
            window->setTitle("EmptyEpsilon" + postfix);

        window->setIcon("logo_icon.png");
    }

    if (sp::gpu::isAvailable())
    {
        if (!GpuShaderRegistry::compileAll(sp::gpu::getDevice()))
        {
            LOG(Error, "[displaywin] Failed to compile GPU shaders, exiting.");
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", "Failed to compile GPU shaders", nullptr);
            return false;
        }
    }
    // Cosmetic shaders are optional data. If one failed to load or compile,
    // keep its PostProcessor in the chain (disabled) so the chain stays valid,
    // but hide it from the options menu and never let it render.
    for (auto& shader : cosmeticShaders)
    {
        shader.available = GpuShaderRegistry::get("cosmetic_" + shader.name) != nullptr;
        if (!shader.available)
            shader.processor->enabled = false;
    }

    return true;
}
