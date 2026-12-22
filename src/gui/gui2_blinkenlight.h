#pragma once

#include "gui2_element.h"

class GuiLabel;

class GuiBlinkenlight : public GuiElement
{
public:
    static constexpr float LIGHT_WIDTH = 150.0f;
    static constexpr float LIGHT_HEIGHT = 150.0f;
    static constexpr float LABEL_HEIGHT = 25.0f;
    static constexpr float TOTAL_HEIGHT = LABEL_HEIGHT + LIGHT_HEIGHT;
    static constexpr float LABEL_TEXT_SIZE = 16.0f;

private:
    GuiLabel* label;
    glm::u8vec4 color;
public:
    GuiBlinkenlight(GuiContainer* owner, const string& id, const string& label_text);

    virtual void onDraw(sp::RenderTarget& renderer) override;

    GuiBlinkenlight* setColor(glm::u8vec4 color);
    GuiBlinkenlight* setLabel(const string& label_text);
};
