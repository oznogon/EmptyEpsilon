#include "gui2_label.h"
#include "gui2_textfit.h"
#include "theme.h"

GuiLabel::GuiLabel(GuiContainer* owner, string id, string text, float text_size)
: GuiElement(owner, id), text(text), text_size(text_size), text_color(glm::u8vec4{255,255,255,255}), text_alignment(sp::Alignment::Center), background(false), override_bg_color(false), font_flag(0)
{
    front_style = theme->getStyle("label.front");
    back_style = theme->getStyle("label.back");
}

void GuiLabel::onDraw(sp::RenderTarget& renderer)
{
    const auto& back = back_style->get(getState());
    const auto& front = front_style->get(getState());

    if (background) renderer.drawStretchedHV(rect, 8.0f, back.texture, override_bg_color ? bg_color : back.color);

    sp::Font* font = front.font ? front.font : sp::RenderTarget::getDefaultFont();
    sp::Rect text_rect = rect;
    const bool is_vertical = (font_flag & sp::Font::FlagVertical) != 0;
    if (background)
        text_rect = gui_text_fit::constrainToMiddleSegment(text_rect, rect, 8.0f, is_vertical);

    string draw_text = text;
    float draw_size = text_size;
    if (text.find('\n') < 0 && !(font_flag & sp::Font::FlagLineWrap)
        && text_rect.size.x > 0.0f && text_rect.size.y > 0.0f)
    {
        const float max_width = is_vertical ? text_rect.size.y : text_rect.size.x;
        const float max_height = is_vertical ? text_rect.size.x : text_rect.size.y;
        const auto layout = gui_text_fit::layoutButtonText(font, text, text_size, max_width, max_height);
        draw_text = layout.text;
        draw_size = layout.text_size;
    }

    if (!draw_text.empty())
        renderer.drawText(text_rect, draw_text, text_alignment, draw_size, font, text_color, font_flag);
}

GuiLabel* GuiLabel::setText(string text)
{
    this->text = text;
    return this;
}

string GuiLabel::getText() const
{
    return text;
}

GuiLabel* GuiLabel::setFrontStyle(const GuiThemeStyle* style)
{
    front_style = style;
    return this;
}

GuiLabel* GuiLabel::setBackStyle(const GuiThemeStyle* style)
{
    back_style = style;
    return this;
}

GuiLabel* GuiLabel::setAlignment(sp::Alignment alignment)
{
    text_alignment = alignment;
    return this;
}

GuiLabel* GuiLabel::addBackground()
{
    background = true;
    return this;
}

GuiLabel* GuiLabel::setTextColor(glm::u8vec4 color)
{
    text_color = color;
    return this;
}

GuiLabel* GuiLabel::setBackgroundColor(glm::u8vec4 color)
{
    override_bg_color = true;
    bg_color = color;
    return this;
}

GuiLabel* GuiLabel::setVertical()
{
    font_flag |= sp::Font::FlagVertical;
    return this;
}

GuiLabel* GuiLabel::setWrapped()
{
    font_flag |= sp::Font::FlagLineWrap;
    return this;
}

GuiLabel* GuiLabel::setClipped()
{
    font_flag |= sp::Font::FlagClip;
    return this;
}

float GuiLabel::getRenderedHeight() const
{
    const auto& front = front_style->get(State::Normal);
    auto pfs = front.font->prepare(text, 32, text_size, {255, 255, 255, 255}, rect.size, sp::Alignment::TopLeft, font_flag);
    return pfs.getUsedAreaSize().y;
}

float GuiLabel::getRenderedHeight(float width) const
{
    const auto& front = front_style->get(State::Normal);
    auto pfs = front.font->prepare(text, 32, text_size, {255, 255, 255, 255}, {width, 0.0f}, sp::Alignment::TopLeft, font_flag);
    return pfs.getUsedAreaSize().y;
}

GuiAutoSizeLabel::GuiAutoSizeLabel(GuiContainer* owner, string id, string text, glm::vec2 min_size, glm::vec2 max_size, float min_text_size, float max_text_size)
: GuiLabel(owner, id, text, max_text_size), min_size(min_size), max_size(max_size), min_text_size(min_text_size), max_text_size(max_text_size)
{
}

void GuiAutoSizeLabel::onUpdate()
{
    auto font = front_style->get(getState()).font;
    text_size = max_text_size;
    glm::vec2 size;

    while (true)
    {
        size = min_size;
        auto pfs = font->prepare(text, 32, text_size, {255, 255, 255, 255}, size, text_alignment, font_flag);
        size = pfs.getUsedAreaSize();
        size.x = std::max(size.x, min_size.x);
        size.y = std::max(size.y, min_size.y);
        if (size.x <= max_size.x && size.y <= max_size.y) break;
        text_size -= 1.0f;
        if (text_size < min_text_size) break;
    }

    text_size = std::max(text_size, min_text_size);
    setSize(size);
}
