#pragma once

#include "gui2_element.h"
#include "theme.h"

class GuiButton : public GuiElement
{
public:
    typedef std::function<void()> func_t;

protected:
    string text;
    float text_size;
    sp::Alignment text_alignment;
    func_t func;
    string icon_name;
    sp::Alignment icon_alignment;
    float icon_rotation;
    float icon_size = 0.8f;
    glm::u8vec4 color{255, 255, 255, 255};
    bool color_set = false;
    glm::u8vec4 icon_color{255, 255, 255, 255};
    bool icon_color_set = false;
    const GuiThemeStyle* back_style;
    const GuiThemeStyle* front_style;
public:
    GuiButton(GuiContainer* owner, string id, string text, func_t func);

    virtual void onDraw(sp::RenderTarget& renderer) override;
protected:
    void drawButton(sp::RenderTarget& renderer, const GuiThemeStyle::StateStyle& back, const GuiThemeStyle::StateStyle& front);
public:
    virtual bool onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onMouseUp(glm::vec2 position, sp::io::Pointer::ID id) override;

    GuiButton* setText(string text);
    GuiButton* setTextSize(float size);
    GuiButton* setIcon(string icon_name, sp::Alignment icon_alignment = sp::Alignment::CenterLeft, float rotation = 0);
    GuiButton* setIconSize(float size);
    GuiButton* setColor(glm::u8vec4 color);
    GuiButton* setIconColor(glm::u8vec4 color);
    GuiButton* setStyle(const string& style);
    string getText() const;
    string getIcon() const;
};
