#pragma once

#include <deque>
#include <cstdint>
#include "gui/gui2_resizabledialog.h"
#include "timer.h"
#include "engine.h"

class GuiKeyValueDisplay;
class GuiToggleButton;
class GuiButton;
class GuiSlider;
class GuiLabel;

class DebugRenderer : public GuiResizableDialog
{
private:
    static constexpr size_t MAX_TIMING_POINTS = 1800;

    enum class GraphMode
    {
        None,
        Timing,
        Packets,
    };

    struct GraphSeries
    {
        std::map<string, bool> enabled;
        std::vector<string> key_order;
        std::map<string, std::deque<float>> points;
        std::vector<glm::vec2> draw_points;
        float scale = 10.0f;
        float default_scale = 10.0f;
        float scale_min = 0.5f;
        float scale_max = 100.0f;
        bool stacked = false;
        uint32_t last_tick = 0;
        bool has_tick = false;
    };

    sp::SystemStopwatch fps_timer;
    float fps = 0.0f;
    int fps_counter = 0;

    bool show_datarate = true;
    bool show_atlas = false;

    GraphMode graph_mode = GraphMode::None;
    GraphSeries timing_series;
    GraphSeries packet_series;
    bool packet_total_egress = false;

    bool scale_press_handled = false;
    bool timing_paused = false;
    float time_window = 300.0f;
    sp::io::Pointer::Button mouse_down_button;

    // Toolbar widgets
    GuiElement* toolbar;
    GuiToggleButton* pause_button;
    GuiLabel* scale_label;
    GuiSlider* scale_slider;
    GuiButton* scale_down_button;
    GuiButton* scale_reset_button;
    GuiButton* scale_up_button;
    GuiLabel* tw_label;
    GuiSlider* tw_slider;
    GuiButton* tw_down_button;
    GuiButton* tw_reset_button;
    GuiButton* tw_up_button;
    GuiToggleButton* stack_button;
    GuiToggleButton* packet_button;
    GuiToggleButton* egress_button;

    GuiKeyValueDisplay* fps_display;
    GuiKeyValueDisplay* threat_display;
    GuiKeyValueDisplay* rate_display;
    GuiToggleButton* high_latency_button;
    GuiToggleButton* random_latency_button;
    GuiLabel* version_number_label;

    GraphSeries* activeGraphSeries();
    void setGraphMode(GraphMode mode);

public:
    DebugRenderer(GuiContainer* owner);

    virtual void onDraw(sp::RenderTarget& target) override;
    virtual bool onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onMouseUp(glm::vec2 position, sp::io::Pointer::ID id) override;
    void onClose() override;
};
