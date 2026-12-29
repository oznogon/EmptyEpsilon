#include "gui2_keyvaluedisplay.h"
#include "gui2_textfit.h"
#include "textureManager.h"
#include "theme.h"

GuiKeyValueDisplay::GuiKeyValueDisplay(GuiContainer* owner, const string& id, float div_distance, const string& key, const string& value)
: GuiElement(owner, id), div_distance(div_distance), key(key), value(value)
{
    back_style = theme->getStyle("keyvalue.back");
    key_style = theme->getStyle("keyvalue.key");
    value_style = theme->getStyle("keyvalue.value");
    useThemeColors();
}

void GuiKeyValueDisplay::onDraw(sp::RenderTarget& renderer)
{
    const auto& back = back_style->get(getState());
    const auto& key = key_style->get(getState());
    const auto& value = value_style->get(getState());

    const float div_size = 5.0f;
    const float corner_size = is_background_visible ? 8.0f : 0.0f;

    if (rect.size.x >= rect.size.y)
    {
        if (is_background_visible)
        {
            renderer.drawStretchedHV(
                rect,
                8.0f,
                back.texture,
                back_color,
                sp::RenderTarget::StretchedRotation::Rotate0
            );
        }
        const float icon_space = icon_texture != "" ? rect.size.y : 0.0f;
        sp::Rect text_rect(
            rect.position.x + icon_space,
            rect.position.y,
            std::max(0.0f, rect.size.x - icon_space),
            rect.size.y
        );
        sp::Rect key_rect(
            rect.position.x,
            rect.position.y,
            rect.size.x * div_distance - div_size,
            rect.size.y
        );
        sp::Rect value_rect(
            rect.position.x + rect.size.x * div_distance + div_size,
            rect.position.y,
            rect.size.x * (1.0f - div_distance) - div_size,
            rect.size.y
        );

        // Constrain a text rect's size if necessary.
        auto constrain = [&](sp::Rect candidate)
        {
            candidate = gui_text_fit::constrainToMiddleSegment(candidate, rect, corner_size, false);
            const float left = std::max(candidate.position.x, text_rect.position.x);
            const float right = std::min(candidate.position.x + candidate.size.x, text_rect.position.x + text_rect.size.x);
            candidate.position.x = left;
            candidate.size.x = std::max(0.0f, right - left);

            return candidate;
        };

        key_rect = constrain(key_rect);
        value_rect = constrain(value_rect);
        sp::Font* key_font = key.font ? key.font : sp::RenderTarget::getDefaultFont();
        sp::Font* value_font = value.font ? value.font : sp::RenderTarget::getDefaultFont();
        const string key_text = gui_text_fit::truncateToWidth(key_font, this->key, text_size, key_rect.size.x);
        const string value_text = gui_text_fit::truncateToWidth(value_font, this->value, text_size, value_rect.size.x);
        renderer.drawText(
            key_rect,
            key_text,
            sp::Alignment::CenterRight,
            text_size,
            key_font,
            key_color
        );
        renderer.drawText(
            value_rect,
            value_text,
            sp::Alignment::CenterLeft,
            text_size,
            value_font,
            value_color
        );
        if (icon_texture != "")
        {
            renderer.drawSprite(
                icon_texture,
                glm::vec2(
                    rect.position.x + rect.size.y * 0.5f,
                    rect.position.y + rect.size.y * 0.5f
                ),
                rect.size.y * 0.8f,
                key_color
            );
        }
    }
    else
    {
        if (is_background_visible)
        {
            renderer.drawStretchedHV(
                rect,
                8.0f,
                back.texture,
                back_color,
                sp::RenderTarget::StretchedRotation::Rotate270
            );
        }
        sp::Rect key_rect(
            rect.position.x,
            rect.position.y + rect.size.y * (1.0f - div_distance) + div_size,
            rect.size.x,
            rect.size.y * div_distance - div_size
        );
        sp::Rect value_rect(
            rect.position.x,
            rect.position.y,
            rect.size.x,
            rect.size.y * (1.0f - div_distance) - div_size
        );
        key_rect = gui_text_fit::constrainToMiddleSegment(key_rect, rect, corner_size, true);
        value_rect = gui_text_fit::constrainToMiddleSegment(value_rect, rect, corner_size, true);
        sp::Font* key_font = key.font ? key.font : sp::RenderTarget::getDefaultFont();
        sp::Font* value_font = value.font ? value.font : sp::RenderTarget::getDefaultFont();
        const string key_text = gui_text_fit::truncateToWidth(key_font, this->key, text_size, key_rect.size.y);
        const string value_text = gui_text_fit::truncateToWidth(value_font, this->value, text_size, value_rect.size.y);
        renderer.drawText(
            key_rect,
            key_text,
            sp::Alignment::TopCenter,
            text_size,
            key_font,
            key_color,
            sp::Font::FlagVertical
        );
        renderer.drawText(
            value_rect,
            value_text,
            sp::Alignment::BottomCenter,
            text_size,
            value_font,
            value_color,
            sp::Font::FlagVertical
        );
    }
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setKey(const string& key)
{
    this->key = key;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setValue(const string& value)
{
    this->value = value;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setTextSize(float text_size)
{
    this->text_size = text_size;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setDivDistance(float div_distance)
{
    this->div_distance = div_distance;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setColor(glm::u8vec4 color)
{
    this->back_color = color;
    this->key_color = color;
    this->value_color = color;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setBackColor(glm::u8vec4 color)
{
    this->back_color = color;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setKeyColor(glm::u8vec4 color)
{
    this->key_color = color;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setValueColor(glm::u8vec4 color)
{
    this->value_color = color;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::useThemeColors()
{
    this->back_color = this->back_style->get(getState()).color;
    this->key_color = this->key_style->get(getState()).color;
    this->value_color = this->value_style->get(getState()).color;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setIcon(const string& icon_texture)
{
    this->icon_texture = icon_texture;
    return this;
}

GuiKeyValueDisplay* GuiKeyValueDisplay::setBackgroundVisible(bool is_visible)
{
    this->is_background_visible = is_visible;
    return this;
}
