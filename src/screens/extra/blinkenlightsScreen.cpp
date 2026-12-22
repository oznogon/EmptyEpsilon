#include "blinkenlightsScreen.h"
#include "i18n.h"
#include "logging.h"
#include "preferenceManager.h"
#include "init/config.h"

#include "gui/theme.h"
#include "gui/gui2_blinkenlight.h"
#include "gui/gui2_label.h"

#include <algorithm>
#include <filesystem>

BlinkenlightsScreen::BlinkenlightsScreen(GuiContainer* owner)
: GuiOverlay(owner, "BLINKENLIGHTS_SCREEN", GuiTheme::getColor("background"))
{
    // Draw background elements.
    (new GuiOverlay(this, "BACKGROUND_CROSSES", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiledThemed("background.crosses");

    message_label = new GuiLabel(this, "BLINKENLIGHTS_MESSAGE", "", 40.0f);
    message_label
        ->setAlignment(sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->hide();

    string filename = PreferencesManager::get("blinkenlights", "").strip();
    if (filename.empty())
    {
        showMessage(tr("blinkenlights", "No blinkenlights configuration selected"));
        return;
    }

    std::filesystem::path path(filename.c_str());
    if (!path.is_absolute())
        path = std::filesystem::path(getConfigurationPath().c_str()) / path;
    string path_string = path.string();

    FILE* f = fopen(path_string.c_str(), "r");
    if (!f)
    {
        LOG(Error, "[blinkenlights] Configuration file not found: ", path_string);
        showMessage(tr("blinkenlights", "Blinkenlights configuration not found"));
        return;
    }
    fclose(f);

    hardware_simulator = new HardwareController();
    hardware_simulator->loadConfiguration(path_string, false);
    channel_types = loadChannelTypes(path_string);

    const auto& targets = hardware_simulator->getTargetOrder();
    const auto& mappings = hardware_simulator->getChannelMapping();

    std::vector<string> valid_targets;
    for (const string& target : targets)
    {
        if (mappings.find(target) != mappings.end())
            valid_targets.push_back(target);
    }

    if (valid_targets.empty())
    {
        hardware_simulator->destroy();
        hardware_simulator = nullptr;
        showMessage(tr("blinkenlights", "No blinkenlights configured"));
        return;
    }

    const int count = static_cast<int>(valid_targets.size());

    grid = new GuiElement(this, "BLINKENLIGHTS_GRID");

    lights.reserve(count);
    for (int i = 0; i < count; i++)
    {
        LightInfo info;
        info.channels = mappings.find(valid_targets[i])->second;
        info.element = new GuiBlinkenlight(grid, "BLINKENLIGHT_" + string(i), valid_targets[i]);
        info.element->setSize(GuiBlinkenlight::LIGHT_WIDTH, GuiBlinkenlight::TOTAL_HEIGHT);
        lights.push_back(info);
    }

    updateGridLayout();

    LOG(Info, "[blinkenlights] Loaded ", count, " lights from ", path_string);
}

BlinkenlightsScreen::~BlinkenlightsScreen()
{
    if (hardware_simulator.isAlive())
        hardware_simulator->destroy();
}

std::vector<BlinkenlightsScreen::ChannelType> BlinkenlightsScreen::loadChannelTypes(const string& filename)
{
    int channel_count = 512;
    string virtual_types;

    FILE* f = fopen(filename.c_str(), "r");
    if (f)
    {
        string section = "";
        char buffer[8192];
        while (fgets(buffer, sizeof(buffer), f))
        {
            string line = string(buffer).strip();
            if (line.find("#") > -1) line = line.substr(0, line.find("#")).strip();
            if (line.startswith("[") && line.endswith("]"))
                section = line;
            else if (section == "[hardware]" && line.find("=") > -1)
            {
                string key = line.substr(0, line.find("=")).strip();
                string value = line.substr(line.find("=") + 1).strip();
                if (key == "channels")
                    channel_count = std::max(1, std::min(512, value.toInt()));
                else if (key == "virtual_types")
                    virtual_types = value;
            }
        }
        fclose(f);
    }

    std::vector<ChannelType> types(channel_count, ChannelType::White);
    if (!virtual_types.empty())
    {
        auto type_strings = virtual_types.split(",");
        unsigned int index = 0;
        for (string type_string : type_strings)
        {
            type_string = type_string.strip();
            if (type_string.length() < 1) type_string = "W";
            if (index + type_string.length() < static_cast<unsigned int>(channel_count))
            {
                for (char c : type_string)
                {
                    if (index < types.size())
                    {
                        switch (c)
                        {
                        case 'R': case 'r': types[index] = ChannelType::Red; break;
                        case 'G': case 'g': types[index] = ChannelType::Green; break;
                        case 'B': case 'b': types[index] = ChannelType::Blue; break;
                        default: types[index] = ChannelType::White; break;
                        }
                    }
                    index++;
                }
            }
        }
    }
    return types;
}

glm::u8vec4 BlinkenlightsScreen::calculateLightColor(const std::vector<int>& channels) const
{
    glm::u8vec4 color{0, 0, 0, 255};
    if (!hardware_simulator.isAlive())
        return color;

    const auto& values = hardware_simulator->getChannelValues();
    for (int channel : channels)
    {
        if (channel < 0 || channel >= static_cast<int>(values.size()))
            continue;

        const float value = std::clamp(values[channel], 0.0f, 1.0f);
        const ChannelType type = channel < static_cast<int>(channel_types.size()) ? channel_types[channel] : ChannelType::White;

        auto addComponent = [value](uint8_t& component)
        {
            component = static_cast<uint8_t>(std::min(255, static_cast<int>(component + value * 255.0f)));
        };

        switch (type)
        {
        case ChannelType::White:
            addComponent(color.r);
            addComponent(color.g);
            addComponent(color.b);
            break;
        case ChannelType::Red:
            addComponent(color.r);
            break;
        case ChannelType::Green:
            addComponent(color.g);
            break;
        case ChannelType::Blue:
            addComponent(color.b);
            break;
        }
    }
    return color;
}

void BlinkenlightsScreen::showMessage(const string& message)
{
    message_label->setText(message)->show();
}

void BlinkenlightsScreen::updateGridLayout()
{
    if (!grid || lights.empty())
        return;

    const float screen_width = getRect().size.x;
    const float screen_height = getRect().size.y;
    if (screen_width <= 0.0f || screen_height <= 0.0f)
        return;

    constexpr float OUTER_MARGIN = 5.0f;
    constexpr float ITEM_MARGIN = 10.0f;
    constexpr float ITEM_WIDTH = GuiBlinkenlight::LIGHT_WIDTH;
    constexpr float ITEM_HEIGHT = GuiBlinkenlight::TOTAL_HEIGHT;

    int max_columns_that_fit = static_cast<int>((screen_width - 2.0f * OUTER_MARGIN + ITEM_MARGIN) / (ITEM_WIDTH + ITEM_MARGIN));
    max_columns_that_fit = std::clamp(max_columns_that_fit, 1, 20);
    const int count = static_cast<int>(lights.size());
    const int columns = std::min(count, max_columns_that_fit);
    const int rows = (count + columns - 1) / columns;

    const float grid_width = columns * ITEM_WIDTH + (columns - 1) * ITEM_MARGIN;
    const float grid_height = rows * ITEM_HEIGHT + (rows - 1) * ITEM_MARGIN;
    grid
        ->setPosition((screen_width - grid_width) * 0.5f, (screen_height - grid_height) * 0.5f)
        ->setSize(grid_width, grid_height);

    for (int i = 0; i < count; i++)
    {
        lights[i].element
            ->setPosition((i % columns) * (ITEM_WIDTH + ITEM_MARGIN), (i / columns) * (ITEM_HEIGHT + ITEM_MARGIN))
            ->setSize(ITEM_WIDTH, ITEM_HEIGHT);
    }
}

void BlinkenlightsScreen::onUpdate()
{
    if (!hardware_simulator.isAlive())
        return;

    updateGridLayout();

    for (auto& light : lights)
    {
        if (light.element)
            light.element->setColor(calculateLightColor(light.channels));
    }
}
