#pragma once

#include <vector>
#include "gui/gui2_overlay.h"
#include "hardware/hardwareController.h"

class GuiBlinkenlight;
class GuiLabel;

class BlinkenlightsScreen : public GuiOverlay
{
private:
    enum class ChannelType
    {
        White,
        Red,
        Green,
        Blue
    };

    struct LightInfo
    {
        GuiBlinkenlight* element = nullptr;
        std::vector<int> channels;
    };

    P<HardwareController> hardware_simulator;
    std::vector<ChannelType> channel_types;
    std::vector<LightInfo> lights;
    GuiElement* grid = nullptr;
    GuiLabel* message_label = nullptr;

    static std::vector<ChannelType> loadChannelTypes(const string& filename);
    glm::u8vec4 calculateLightColor(const std::vector<int>& channels) const;
    void showMessage(const string& message);
    void updateGridLayout();

public:
    BlinkenlightsScreen(GuiContainer* owner);
    virtual ~BlinkenlightsScreen();

    virtual void onUpdate() override;
};
