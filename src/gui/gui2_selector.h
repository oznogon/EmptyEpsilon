#pragma once

#include "gui2_entrylist.h"
#include "gui2_scrollcontainer.h"

class GuiArrowButton;
class GuiThemeStyle;
class GuiToggleButton;

class GuiSelector : public GuiEntryList
{
protected:
    float text_size = GuiElement::GuiSizeLabel;
    float popup_width = 0.0f;
    float button_height = GuiElement::GuiSizeRow;
    sp::Alignment text_alignment;
    GuiArrowButton* left;
    GuiArrowButton* right;
    GuiElement* popup;
    GuiScrollContainer* popup_scroll;
    std::vector<GuiToggleButton*> popup_buttons;
    const GuiThemeStyle* back_style;
    const GuiThemeStyle* front_style;
public:
    GuiSelector(GuiContainer* owner, string id, func_t func);
    ~GuiSelector();

    virtual void onUpdate() override;
    virtual void onDraw(sp::RenderTarget& renderer) override;
    virtual bool onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onMouseUp(glm::vec2 position, sp::io::Pointer::ID id) override;
    virtual void onFocusLost() override;

    GuiSelector* setTextSize(float size);
    // Define a width for the popup, but only if it's larger than the
    // GuiSelector's width,
    GuiSelector* setPopupWidth(float width);
    GuiSelector* setButtonHeight(float height);
};
