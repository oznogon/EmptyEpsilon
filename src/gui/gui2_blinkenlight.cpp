#include "gui2_blinkenlight.h"
#include "gui2_label.h"

GuiBlinkenlight::GuiBlinkenlight(GuiContainer* owner, const string& id, const string& label_text)
: GuiElement(owner, id), color(0, 0, 0, 255)
{
    label = new GuiLabel(this, id + "_LABEL", label_text, LABEL_TEXT_SIZE);
    label->setAlignment(sp::Alignment::Center);
    label->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft);
    label->setSize(LIGHT_WIDTH, LABEL_HEIGHT);
    label->setClipped();
}

void GuiBlinkenlight::onDraw(sp::RenderTarget& renderer)
{
    const float label_height = rect.size.y - LIGHT_HEIGHT;
    const sp::Rect light_rect(rect.position.x, rect.position.y + label_height, rect.size.x, LIGHT_HEIGHT);
    renderer.fillRect(light_rect, color);
    renderer.drawRectOutline(light_rect, 1.0f, glm::u8vec4(128, 128, 128, 255));
}

GuiBlinkenlight* GuiBlinkenlight::setColor(glm::u8vec4 color)
{
    this->color = color;
    return this;
}

GuiBlinkenlight* GuiBlinkenlight::setLabel(const string& label_text)
{
    label->setText(label_text);
    return this;
}
