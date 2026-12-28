#include "tweak.h"
#include <algorithm>
#include <cmath>
#include <i18n.h>
#include <limits>
#include <type_traits>
#include "gameMasterScreen.h"
#include "playerInfo.h"
#include "engine.h"
#include "ai/ai.h"
#include "ecs/query.h"
#include "tween.h"

#include "components/ai.h"
#include "components/avoidobject.h"
#include "components/beamweapon.h"
#include "components/briefing.h"
#include "components/cinematicCamera.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/constantParticleEmitter.h"
#include "components/coolant.h"
#include "components/customshipfunction.h"
#include "components/database.h"
#include "components/docking.h"
#include "components/dockingbaysystem.h"
#include "components/drone.h"
#include "components/faction.h"
#include "components/gravity.h"
#include "components/hacking.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/internalrooms.h"
#include "components/jumpdrive.h"
#include "components/lifetime.h"
#include "components/maneuveringthrusters.h"
#include "components/missile.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/moveto.h"
#include "components/name.h"
#include "components/name.h"
#include "components/orbit.h"
#include "components/pickup.h"
#include "components/player.h"
#include "components/probe.h"
#include "components/radar.h"
#include "components/radarblock.h"
#include "components/reactor.h"
#include "components/rendering.h"
#include "components/scanning.h"
#include "components/selfdestruct.h"
#include "components/sfx.h"
#include "components/shields.h"
#include "components/shiplog.h"
#include "components/spin.h"
#include "components/target.h"
#include "components/teleporter.h"
#include "components/utilityBeam.h"
#include "components/warpdrive.h"
#include "components/zone.h"

#include "systems/beamweapon.h"

#include "gui/gui2_keyvaluedisplay.h"
#include "gui/gui2_label.h"
#include "gui/gui2_listbox.h"
#include "gui/gui2_progressbar.h"
#include "gui/gui2_rotationdial.h"
#include "gui/gui2_scrollcontainer.h"
#include "gui/gui2_scrolltextcontainer.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_slider.h"
#include "gui/gui2_textentry.h"
#include "gui/gui2_togglebutton.h"
#include "gui/theme.h"

static float normalizeAngle(float angle)
{
    angle = fmodf(angle, 360.0f);
    if (angle < 0.0f) angle += 360.0f;
    return angle;
}

// Convert docking port states to string.
static string getDockingStateString(DockingPort::State state)
{
    switch (state)
    {
    case DockingPort::State::NotDocking: return tr("docking_state", "Not docking");
    case DockingPort::State::Docking:    return tr("docking_state", "Docking");
    case DockingPort::State::Docked:     return tr("docking_state", "Docked");
    }

    return tr("Unknown");
}

// Convert damage type to string.
static string damageTypeToString(DamageType t)
{
    switch (t)
    {
    case DamageType::Energy:  return tr("damage_type", "Energy");
    case DamageType::Kinetic: return tr("damage_type", "Kinetic");
    case DamageType::EMP:     return tr("damage_type", "EMP");
    }

    return tr("Unknown");
}

// Convert mount state to string.
static string getMountPointStateString(MountState state)
{
    switch (state)
    {
    case MountState::Empty:     return tr("tube_state", "Empty");
    case MountState::Loading:   return tr("tube_state", "Loading");
    case MountState::Loaded:    return tr("tube_state", "Loaded");
    case MountState::Unloading: return tr("tube_state", "Unloading");
    case MountState::Firing:    return tr("tube_state", "Firing");
    }

    return tr("Unknown");
}

// Convert mount type to string.
static string mountTypeToString(MountType t)
{
    switch (t)
    {
    case MountType::BeamWeapon:    return tr("mount_type", "Beam weapon");
    case MountType::MissileWeapon: return tr("mount_type", "Missile weapon");
    case MountType::UtilityBeam:   return tr("mount_type", "Utility beam");
    }

    return tr("Unknown");
}

// Convert CommsTransmitter state to string.
static string getCommsTransmitterStateString(CommsTransmitter::State state)
{
    switch (state)
    {
    case CommsTransmitter::State::Inactive:          return tr("comms_state", "Inactive");
    case CommsTransmitter::State::OpeningChannel:    return tr("comms_state", "Opening channel");
    case CommsTransmitter::State::BeingHailed:       return tr("comms_state", "Being hailed");
    case CommsTransmitter::State::BeingHailedByGM:   return tr("comms_state", "Being hailed by GM");
    case CommsTransmitter::State::ChannelOpen:       return tr("comms_state", "Channel open");
    case CommsTransmitter::State::ChannelOpenPlayer: return tr("comms_state", "Channel open (player)");
    case CommsTransmitter::State::ChannelOpenGM:     return tr("comms_state", "Channel open (GM)");
    case CommsTransmitter::State::ChannelFailed:     return tr("comms_state", "Channel failed");
    case CommsTransmitter::State::ChannelBroken:     return tr("comms_state", "Channel broken");
    case CommsTransmitter::State::ChannelClosed:     return tr("comms_state", "Channel closed");
    }

    return tr("Unknown");
}

// Convert a faction relation to a localized string.
static string factionRelationToString(FactionRelation relation)
{
    switch (relation)
    {
    case FactionRelation::Friendly: return tr("faction_relation", "Friendly");
    case FactionRelation::Neutral:  return tr("faction_relation", "Neutral");
    case FactionRelation::Enemy:    return tr("faction_relation", "Enemy");
    }

    return tr("Unknown");
}

// Display name for a faction, preferring its localized name.
static string getFactionDisplayName(const FactionInfo& info)
{
    return info.locale_name.empty() ? info.name : info.locale_name;
}

// Convert main screen mode to string.
static string mainScreenSettingToLocaleString(MainScreenSetting setting)
{
    switch (setting)
    {
    case MainScreenSetting::Front:     return tr("main_screen", "Front");
    case MainScreenSetting::Back:      return tr("main_screen", "Back");
    case MainScreenSetting::Left:      return tr("main_screen", "Left");
    case MainScreenSetting::Right:     return tr("main_screen", "Right");
    case MainScreenSetting::Target:    return tr("main_screen", "Target");
    case MainScreenSetting::Tactical:  return tr("main_screen", "Tactical");
    case MainScreenSetting::LongRange: return tr("main_screen", "Long range");
    case MainScreenSetting::Strategic: return tr("main_screen", "Strategic map");
    case MainScreenSetting::Camera:    return tr("main_screen", "Camera");
    }

    return tr("Unknown");
}

// Convert main screen overlay mode (comms) to string.
static string mainScreenOverlayToLocaleString(MainScreenOverlay overlay)
{
    switch (overlay)
    {
    case MainScreenOverlay::HideComms: return tr("main_screen", "Hide comms");
    case MainScreenOverlay::ShowComms: return tr("main_screen", "Show comms");
    }

    return tr("Unknown");
}

// Convert physics type to string.
static string physicsTypeToString(sp::Physics::Type type)
{
    switch (type)
    {
    case sp::Physics::Type::Sensor:  return tr("physics_type", "Sensor");
    case sp::Physics::Type::Dynamic: return tr("physics_type", "Dynamic");
    case sp::Physics::Type::Static:  return tr("physics_type", "Static");
    }

    return tr("Unknown");
}

// Convert physics shape to string.
static string physicsShapeToString(sp::Physics::Shape shape)
{
    switch (shape)
    {
    case sp::Physics::Shape::Circle:    return tr("physics_shape", "Circle");
    case sp::Physics::Shape::Rectangle: return tr("physics_shape", "Rectangle");
    }

    return tr("Unknown");
}

// END GM screen-specific enum-to-string conversions
// BEGIN GM screen-specific GUI subclasses

/*
    GUI subclasses that implement behaviors specific to GM tweaks.
    Macros further down this file will implement several GUI classes that are
    frequently combined.

    Most have a private last_value initialized with quiet_NaN() because it's
    possible for no entity or component to be selected, so it should be OK for
    these elements to not have a last value.

    TODOs:

    - Use consts for row heights (30.0f) and label (20.0f), input (18.0f), and
      list (16.0f) text sizes.
    - Split these into their own files for inclusion, since tweak.cpp has gotten
      too bloated and scope has crept too much.
*/

// Helper to create a standard label-GuiTextEntry combo in a row.
void createLabeledEntry(GuiContainer* row, const std::string& label_text, GuiTextEntry*& entry)
{
    (new GuiLabel(row, "", label_text, 16.0f))
        ->setSize(20.0f, GuiElement::GuiSizeMax);
    entry = new GuiTextEntry(row, "", "");
    entry
        ->setTextSize(18.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
}

// A single-line GuiTextEntry that tweaks a string property.
class GuiTextTweak : public GuiTextEntry
{
public:
    GuiTextTweak(GuiContainer* owner) : GuiTextEntry(owner, "", "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (!focus) setText(update_func());
        GuiTextEntry::onDraw(target);
    }

    std::function<string()> update_func;
};

// Preview an entity's radar trace, beam arcs, and/or missile tubes.
class GuiEntityTweakPreview : public GuiElement
{
public:
    enum class ShowDetails
    {
        None = 0,
        BeamArcs = 1 << 0,
        MissileTubes = 1 << 1,
    } show_options = ShowDetails::None;

    friend GuiEntityTweakPreview::ShowDetails operator|(GuiEntityTweakPreview::ShowDetails lhs, GuiEntityTweakPreview::ShowDetails rhs)
    {
        return static_cast<GuiEntityTweakPreview::ShowDetails>(
            static_cast<std::underlying_type_t<
            GuiEntityTweakPreview::ShowDetails>>(lhs) | static_cast<std::underlying_type_t<
            GuiEntityTweakPreview::ShowDetails>>(rhs)
        );
    }

    GuiEntityTweakPreview(GuiContainer* owner)
    : GuiElement(owner, "")
    {
    }

    bool has(ShowDetails detail) const
    {
        return (static_cast<uint32_t>(show_options) & static_cast<uint32_t>(detail)) != 0;
    }

    std::function<sp::ecs::Entity()> getEntity;

    virtual void onDraw(sp::RenderTarget& target) override
    {
        // Don't bother if we don't have an entity or a radar trace.
        auto preview_entity = getEntity ? getEntity() : sp::ecs::Entity();
        auto trace = preview_entity.getComponent<RadarTrace>();
        if (!trace) return;

        // Default heading is pointing up (east is rotation 0).
        float rotation = 270.0f;
        if (auto transform = preview_entity.getComponent<sp::Transform>())
            rotation = transform->getRotation();

        auto mounts = preview_entity.getComponent<Mounts>();
        bool draw_beams = mounts && has(ShowDetails::BeamArcs);
        bool draw_tubes = mounts && has(ShowDetails::MissileTubes);

        // Set camera distance.
        float range = 1500.0f;

        // If the trace is big, expand the distance.
        if (trace) range = std::max(range, trace->radius * 2.0f);

        // If drawing beam arcs and they're big, expand the distance.
        if (draw_beams)
        {
            for (auto& mount : mounts->mounts)
            {
                if (mount.type != MountType::BeamWeapon && mount.type != MountType::UtilityBeam)
                    continue;
                range = std::max(range, mount.range);
            }
        }

        float preview_radius = std::min(rect.size.x, rect.size.y) * 0.5f - 10.0f;
        if (preview_radius <= 0.0f) return;

        float scale = preview_radius / range;
        glm::vec2 center = rect.center();

        // Draw the radar trace.
        if (trace)
        {
            glm::u8vec4 color = (trace->flags & RadarTrace::ColorByFaction)
                ? Faction::getInfo(preview_entity).gm_color
                : trace->color;
            float size = std::clamp(trace->radius * scale * 2.0f, trace->min_size, trace->max_size);

            if ((trace->flags & RadarTrace::BlendAdd) && (trace->flags & RadarTrace::Rotate))
                target.drawRotatedSpriteBlendAdd(trace->icon, center, size, rotation);
            else if (trace->flags & RadarTrace::BlendAdd)
                target.drawRotatedSpriteBlendAdd(trace->icon, center, size, 0);
            else if (trace->flags & RadarTrace::Rotate)
                target.drawRotatedSprite(trace->icon, center, size, rotation, color);
            else
                target.drawSprite(trace->icon, center, size, color);
        }

        // Draw beam arcs just like Weapons does.
        if (draw_beams)
        {
            for (auto& mount : mounts->mounts)
            {
                if (mount.type != MountType::BeamWeapon && mount.type != MountType::UtilityBeam)
                    continue;

                // If the beam has no range, don't bother.
                if (mount.range == 0.0f) continue;

                // Draw the arc just like we do on Weapons.
                glm::u8vec4 color = Tween<glm::u8vec4>::linear(std::max(0.0f, mount.cooldown), 0, mount.cycle_time, mount.arc_color, mount.arc_color_fire);

                auto arc_center = center + rotateVec2(glm::vec2(mount.position.x, mount.position.y) * scale, rotation);

                drawArc(target, arc_center, rotation + (mount.direction - mount.arc * 0.5f), mount.arc, mount.range * scale, color);

                // Draw the turret arc only if it has one.
                if (mount.turret_arc == 0.0f) continue;

                // Draw the beam arc.
                color.a /= 4;
                drawArc(target, arc_center, rotation + (mount.turret_direction - mount.turret_arc * 0.5f), mount.turret_arc, mount.range * scale, color);
            }
        }

        // Draw missile tubes just like Helms does.
        if (draw_tubes)
        {
            const auto& color = theme->getStyle("radar.missile_tubes")->get(getState()).color;
            for (auto& mount : mounts->mounts)
            {
                if (mount.type != MountType::MissileWeapon) continue;

                auto fire_position = center + rotateVec2(glm::vec2(mount.position.x, mount.position.y) * scale, rotation);

                float fire_angle = rotation + mount.direction;

                // Draw the missile tube indicator.
                target.drawLine(fire_position, fire_position + vec2FromAngle(fire_angle) * 1000.0f * scale, 2.0f, color, glm::u8vec4{color.r, color.g, color.b, 0});
            }
        }
    }
};

// A GuiElement that tweaks a float value using a slider.
class GuiSliderTweak : public GuiElement
{
public:
    GuiSliderTweak(GuiContainer* owner, const string& label, float min_value, float max_value, float start_value, GuiSlider::func_t user_callback)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setAttribute("layout", "horizontal");

        slider = new GuiSlider(this, "", min_value, max_value, start_value, [this, user_callback](float value)
            {
                value_entry->setText(formatValue(value));
                if (user_callback) user_callback(value);
            }
        );
        slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        value_entry = new GuiTextEntry(this, "", "");
        value_entry
            ->setTextSize(18.0f)
            ->callback(
                [min_value, max_value, this, user_callback](string text)
                {
                    float scale = display_scale == 0.0f ? 1.0f : display_scale;
                    float val = std::clamp(text.toFloat() / scale, min_value, max_value);
                    slider->setValue(val);
                    if (user_callback) user_callback(val);
                }
            )
            ->setSize(75.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            float val = update_func();
            if (val != last_value)
            {
                last_value = val;
                slider->setValue(val);
                value_entry->setText(formatValue(val));
            }
        }
        GuiElement::onDraw(target);
    }

    GuiSliderTweak* setValue(float value)
    {
        slider->setValue(value);
        value_entry->setText(formatValue(value));
        return this;
    }

    GuiSliderTweak* setDisplayScale(float scale, int precision = 2)
    {
        display_scale = scale;
        display_precision = precision;
        return this;
    }

    float getValue() { return slider->getValue(); }

    GuiSliderTweak* addOverlay(uint8_t num_ticks, float size)
    {
        // The editable text entry already displays the value.
        return this;
    }

    GuiSliderTweak* addSnapValue(float value, float snap_distance)
    {
        slider->addSnapValue(value, snap_distance);
        return this;
    }

    GuiSliderTweak* setRange(float min_value, float max_value)
    {
        slider->setRange(min_value, max_value);
        return this;
    }

    std::function<float()> update_func;
    GuiSlider* slider;
    GuiTextEntry* value_entry;
private:
    string formatValue(float value) const
    {
        return string(value * display_scale, display_precision);
    }

    float display_scale = 1.0f;
    int display_precision = 2;
    float last_value = std::numeric_limits<float>::quiet_NaN();
};

// A GuiElement that displays a read-only float value as a progress bar.
class GuiProgressbarTweak : public GuiProgressbar
{
public:
    GuiProgressbarTweak(GuiContainer* owner, string id, float min_value, float max_value, float start_value)
    : GuiProgressbar(owner, id, min_value, max_value, start_value)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        string label;
        if (update_func)
        {
            float value = update_func();
            setValue(value);
            label = string(value * display_scale, display_precision);
        }
        setText("");
        GuiProgressbar::onDraw(target);
        target.drawText(rect, label, sp::Alignment::Center, 20.0f);
    }

    GuiProgressbarTweak* setValue(float value)
    {
        GuiProgressbar::setValue(value);
        return this;
    }

    GuiProgressbarTweak* setDisplayScale(float scale, int precision = 2)
    {
        display_scale = scale;
        display_precision = precision;
        return this;
    }

    float getRangeMax() const { return max_value; }

    std::function<float()> update_func;
private:
    float display_scale = 1.0f;
    int display_precision = 2;
};

// Read-only text value.
class GuiReadOnlyLabel : public GuiLabel
{
public:
    GuiReadOnlyLabel(GuiContainer* owner) : GuiLabel(owner, "", "", 20.0f)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
            setText(update_func());
        GuiLabel::onDraw(target);
    }

    std::function<string()> update_func;
};

// A GuiElement that tweaks a float value between 0-360 using a rotation dial.
// Unlike most tweak elements, this takes up two row heights.
class GuiRotationDialTweak : public GuiElement
{
public:
    GuiRotationDialTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 60.0f);
        setAttribute("layout", "horizontal");

        dial = new GuiRotationDial(this, "", 0.0f, 360.0f, 0.0f, 0.0f, 20.0f,
            [this](float value)
            {
                value_entry->setText(string(value, 1));
                if (callback) callback(value);
            }
        );
        dial
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        value_entry = new GuiTextEntry(this, "", "");
        value_entry
            ->setTextSize(18.0f)
            ->callback(
                [this](string text)
                {
                    float val = fmodf(text.toFloat() + 360.0f, 360.0f);
                    dial->setValue(val);
                    if (callback) callback(val);
                }
            )
            ->setSize(GuiElement::GuiSizeMax, 30.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            float val = fmodf(update_func() + 360.0f, 360.0f);
            if (val != last_value)
            {
                last_value = val;
                dial->setValue(val);
                value_entry->setText(string(val, 1));
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<float()> update_func;
    std::function<void(float)> callback;
    GuiRotationDial* dial;
    GuiTextEntry* value_entry;
private:
    float last_value = std::numeric_limits<float>::quiet_NaN();
};

// A GuiToggleButton that tweaks a Boolean value.
class GuiToggleTweak : public GuiToggleButton
{
public:
    GuiToggleTweak(GuiContainer* owner, const string& label, GuiToggleButton::func_t callback)
    : GuiToggleButton(owner, "", label, callback)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func) setValue(update_func());
        GuiToggleButton::onDraw(target);
    }

    std::function<bool()> update_func;
};

// Toggle buttons for editing a CrewPositions bitmask.
class GuiCrewPositionsTweak : public GuiElement
{
public:
    GuiCrewPositionsTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f * static_cast<float>(CrewPosition::MAX));
        setAttribute("layout", "vertical");
        for (int i = 0; i < static_cast<int>(CrewPosition::MAX); i++)
        {
            auto row = new GuiElement(this, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");
            auto ui = new GuiToggleTweak(row, crewPositionToString(static_cast<CrewPosition>(i)),
                [this, i](bool value)
                {
                    if (!setter) return;
                    auto positions = getter ? getter() : CrewPositions{};
                    if (value) positions.add(static_cast<CrewPosition>(i));
                    else positions.remove(static_cast<CrewPosition>(i));
                    setter(positions);
                }
            );
            ui->update_func = [this, i]() -> bool
            {
                auto positions = getter ? getter() : CrewPositions{};
                return positions.has(static_cast<CrewPosition>(i));
            };
        }
    }

    std::function<CrewPositions()> getter;
    std::function<void(CrewPositions)> setter;
};

// A GuiButton that updates its enabled state each frame from a function.
class GuiButtonTweak : public GuiButton
{
public:
    GuiButtonTweak(GuiContainer* owner, const string& text, GuiButton::func_t callback)
    : GuiButton(owner, "", text, callback)
    {
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (enable_update_func) setEnable(enable_update_func());
        GuiButton::onDraw(target);
    }

    std::function<bool()> enable_update_func;
};

// A GuiSelector that selects a vector member to tweak, for properties that are
// themselves vectors.
class GuiVectorTweak : public GuiSelector
{
public:
    GuiVectorTweak(GuiContainer* owner, string id)
    : GuiSelector(owner, id, [](int index, string value) {})
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        // Update list.
        if (update_func)
        {
            const int count = static_cast<int>(update_func());
            while (count > entryCount())
                addEntry(string(entryCount() + 1), entryCount());
            while (count < entryCount())
                removeEntry(entryCount() - 1);
            if (count > 0 && getSelectionIndex() < 0)
                setSelectionIndex(0);
            else if (getSelectionIndex() >= count)
                setSelectionIndex(count > 0 ? count - 1 : -1);
        }

        GuiSelector::onDraw(target);
    }

    std::function<size_t()> update_func;
    // Maps a selector entry index to the corresponding vector element index.
    // Used to filter the entries shown by this selector to a subset of the
    // vector. If not set, the entry index is used directly.
    std::function<int(int)> index_map;

    // Returns the vector element index for the current selection, translating
    // through index_map when set. Returns -1 if the selection doesn't map to a
    // vector element.
    int getSelectedVectorIndex()
    {
        const int selection = getSelectionIndex();
        if (index_map) return index_map(selection);
        return selection;
    }
};

// A GuiSelector that tweaks an integer value using the selected entry's index.
// Map values to indices to confine selections to indexed values and associate
// them with string description values.
class GuiSelectorTweak : public GuiSelector
{
public:
    GuiSelectorTweak(GuiContainer* owner, string id, GuiSelector::func_t callback)
    : GuiSelector(owner, id, callback)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto new_index = update_func();
            if (new_index != getSelectionIndex())
                setSelectionIndex(new_index);
        }

        GuiSelector::onDraw(target);
    }

    // Update function that returns the integer index used to update the
    // GuiSelector.
    std::function<int()> update_func;
};

// A GuiSelector that selects from a list of entities with the CallSign
// component, for instance to select a property's target entity.
class GuiEntityPicker : public GuiSelector
{
public:
    GuiEntityPicker(GuiContainer* owner, string id, GuiSelector::func_t callback)
    : GuiSelector(owner, id, callback)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(18.0f);
        setButtonHeight(20.0f);
        addEntry(tr("tweak-entity", "(None)"), "");
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        updateEntityList();
        if (update_func)
        {
            auto entity = update_func();
            // No entity returned by the update function, so default to (None).
            if (!entity) setSelectionIndex(0);
            // Find and select the returned entity in the list.
            // TODO: Search field to narrow by string.
            else
            {
                string search_key = getEntityKey(entity);
                int found_index = -1;
                for (int i = 0; i < entryCount(); i++)
                {
                    if (getEntryValue(i) == search_key)
                    {
                        found_index = i;
                        break;
                    }
                }
                // Keep picked entities visible even when they have no CallSign.
                if (found_index < 0)
                {
                    addEntry(getEntityLabel(entity), search_key);
                    found_index = entryCount() - 1;
                }
                if (getSelectionIndex() != found_index) setSelectionIndex(found_index);
            }
        }

        GuiSelector::onDraw(target);
    }

    // Update function that returns an entity, which is searched for to update
    // the GuiSelector.
    std::function<sp::ecs::Entity()> update_func;

private:
    float last_update_time = 0.0f;

    // Only update the entity list every second to avoid performance issues.
    void updateEntityList()
    {
        if (engine->getElapsedTime() - last_update_time < 1.0f) return;
        last_update_time = engine->getElapsedTime();

        int current_selection = getSelectionIndex();
        string current_value = current_selection >= 0
            ? getEntryValue(current_selection)
            : "";

        // Clear all except "(None)" entry.
        while (entryCount() > 1) removeEntry(entryCount() - 1);

        // Add all entities with callsigns.
        for (auto [entity, callsign] : sp::ecs::Query<CallSign>())
            addEntry(getEntityLabel(entity), getEntityKey(entity));

        // Restore the selection if the entity still exists.
        if (!current_value.empty())
        {
            for (int i = 0; i < entryCount(); i++)
            {
                if (getEntryValue(i) == current_value)
                {
                    setSelectionIndex(i);
                    return;
                }
            }
        }

        // Default to (None).
        setSelectionIndex(0);
    }

    string getEntityKey(sp::ecs::Entity entity) { return entity.toString(); }

    string getEntityLabel(sp::ecs::Entity entity)
    {
        string label;
        if (auto callsign = entity.getComponent<CallSign>())
            label = callsign->callsign;
        if (auto type_name = entity.getComponent<TypeName>())
        {
            if (label.empty())
                label = type_name->type_name;
            else
                label = tr("{label} ({type})").format({
                    {"label", label},
                    {"type", type_name->type_name}
                });
        }
        if (label.empty())
            label = tr("(Unnamed)") + " " + entity.toString();
        return label;
    }
};

// GuiSelector for selecting a Database component entity as a navigational
// parent. The list is filtered to show only Database entities.
// TODO: This mostly duplicates, and could be replaced by, GuiEntityPicker.
class GuiDatabaseParentPicker : public GuiSelector
{
public:
    GuiDatabaseParentPicker(GuiContainer* owner, string id, GuiSelector::func_t callback)
    : GuiSelector(owner, id, callback)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
        addEntry(tr("tweak-entity", "(None)"), "");
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        updateEntityList();
        if (update_func)
        {
            auto entity = update_func();
            // No entity returned by the update function, so default to (None).
            if (!entity) setSelectionIndex(0);
            // Find and select the returned entity in the list.
            // TODO: Search field to narrow by string.
            else
            {
                string search_key = getEntityKey(entity);
                for (int i = 0; i < entryCount(); i++)
                {
                    if (getEntryValue(i) == search_key)
                    {
                        if (getSelectionIndex() != i) setSelectionIndex(i);
                        break;
                    }
                }
            }
        }

        GuiSelector::onDraw(target);
    }

    std::function<sp::ecs::Entity()> update_func;

private:
    float last_update_time = 0.0f;

    // Only update the entity list every second to avoid performance issues.
    void updateEntityList()
    {
        if (engine->getElapsedTime() - last_update_time < 1.0f) return;
        last_update_time = engine->getElapsedTime();

        int current_selection = getSelectionIndex();
        string current_value = current_selection >= 0
            ? getEntryValue(current_selection)
            : "";

        // Clear all except "(None)" entry
        while (entryCount() > 1) removeEntry(entryCount() - 1);

        // Add all entities with the Database component.
        for (auto [entity, db] : sp::ecs::Query<Database>())
        {
            string label = db.name.empty()
                ? tr("(Unnamed)")
                : db.name;
            // Show current parent name, if it has one.
            if (db.parent)
            {
                if (auto parent_db = db.parent.getComponent<Database>())
                    label = parent_db->name + " > " + label;
            }

            addEntry(label, getEntityKey(entity));
        }

        // Restore the selection if the entity still exists.
        if (!current_value.empty())
        {
            for (int i = 0; i < entryCount(); i++)
            {
                if (getEntryValue(i) == current_value)
                {
                    setSelectionIndex(i);
                    return;
                }
            }
        }

        // Default to (None).
        setSelectionIndex(0);
    }

    string getEntityKey(sp::ecs::Entity entity)
    {
        return entity.toString();
    }
};

// GuiElement for tweaking 2D vector coordinate (X, Y) values.
class GuiVec2Tweak : public GuiElement
{
public:
    GuiVec2Tweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setAttribute("layout", "horizontal");

        (new GuiLabel(this, "", "X:", 20.0f))
            ->setSize(20.0f, GuiElement::GuiSizeMax);

        x_input = new GuiTextEntry(this, "", "");
        x_input
            ->setTextSize(20.0f)
            ->callback(
                [this](string text)
                {
                    if (callback)
                    {
                        glm::vec2 value = update_func
                            ? update_func()
                            : glm::vec2(0.0f, 0.0f);
                        value.x = text.toFloat();
                        callback(value);
                    }
                }
            )
            ->setSize(GuiElement::GuiSizeMax, 30.0f);

        (new GuiLabel(this, "", "Y:", 20.0f))
            ->setSize(20.0f, GuiElement::GuiSizeMax);

        y_input = new GuiTextEntry(this, "", "");
        y_input
            ->setTextSize(20.0f)
            ->callback(
                [this](string text)
                {
                    if (callback)
                    {
                        glm::vec2 value = update_func
                            ? update_func()
                            : glm::vec2(0.0f, 0.0f);
                        value.y = text.toFloat();
                        callback(value);
                    }
                }
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiButton(this, "PICK_POSITION", tr("tweak-button", "Pick"),
            [this]()
            {
                auto gm_screen = dynamic_cast<GameMasterScreen*>(getTopLevelContainer());
                if (!gm_screen) return;
                gm_screen->pickMapPosition([this](glm::vec2 value)
                {
                    if (map_pick_transform) value = map_pick_transform(value);
                    if (x_input) x_input->setText(string(value.x, 1));
                    if (y_input) y_input->setText(string(value.y, 1));
                    if (callback) callback(value);
                });
            }
        ))
            ->setTextSize(16.0f)
            ->setSize(55.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        // Update only if text hasn't been manually changed.
        if (update_func)
        {
            glm::vec2 value = update_func();

            if (x_input->getText().toFloat() != value.x)
                x_input->setText(string(value.x, 1));
            if (y_input->getText().toFloat() != value.y)
                y_input->setText(string(value.y, 1));
        }

        GuiElement::onDraw(target);
    }

    std::function<glm::vec2()> update_func;
    std::function<void(glm::vec2)> callback;
    // Optional conversion from map click world position to the field's coordinate space.
    std::function<glm::vec2(glm::vec2)> map_pick_transform;
    GuiTextEntry* x_input;
    GuiTextEntry* y_input;
};

// GuiElement for tweaking a float value and its corresponding maximum value on
// a single row, as [value] / [max]. Validates that the value doesn't exceed the
// maximum.
class GuiValueMaxTweak : public GuiElement
{
public:
    GuiValueMaxTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setAttribute("layout", "horizontal");

        val_input = new GuiTextEntry(this, "", "");
        val_input
            ->setTextSize(20.0f)
            ->callback(
                [this](string text)
                {
                    if (val_callback) val_callback(text.toFloat());
                }
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiLabel(this, "", "/", 20.0f))
            ->setSize(20.0f, GuiElement::GuiSizeMax);

        max_input = new GuiTextEntry(this, "", "");
        max_input
            ->setTextSize(20.0f)
            ->callback(
                [this](string text)
                {
                    if (max_callback) max_callback(text.toFloat());
                }
            )
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (val_update_func)
        {
            float val = val_update_func();
            if (val_input->getText().toFloat() != val)
                val_input->setText(string(val, display_precision));
        }
        if (max_update_func)
        {
            float max = max_update_func();
            if (max_input->getText().toFloat() != max)
                max_input->setText(string(max, display_precision));
        }
        GuiElement::onDraw(target);
    }

    GuiValueMaxTweak* setDisplayPrecision(int precision)
    {
        display_precision = precision;
        return this;
    }

    std::function<float()> val_update_func;
    std::function<float()> max_update_func;
    std::function<void(float)> val_callback;
    std::function<void(float)> max_callback;
    GuiTextEntry* val_input;
    GuiTextEntry* max_input;
private:
    int display_precision = 1;
};

// Sliders and text entry fields for editing RGBA or RGB color values, with a
// preview bar of the resulting color. Pass with_alpha=false for RGB-only use.
class GuiColorPicker : public GuiElement
{
public:
    GuiColorPicker(GuiContainer* owner, bool with_alpha = true) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, with_alpha ? 150.0f : 120.0f);
        setAttribute("layout", "vertical");

        // Red slider
        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-color-red", "R:"), 20.0f))
            ->setSize(30.0f, GuiElement::GuiSizeMax);

        r_slider = new GuiSliderTweak(row, "", 0.0f, 255.0f, 0.0f,
            [this](float value)
            {
                if (callback && update_func)
                {
                    auto color = update_func();
                    color.r = static_cast<uint8_t>(value);
                    callback(color);
                }
            }
        );
        r_slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Green slider
        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-color-green", "G:"), 20.0f))
            ->setSize(30.0f, GuiElement::GuiSizeMax);

        g_slider = new GuiSliderTweak(row, "", 0.0f, 255.0f, 0.0f,
            [this](float value)
            {
                if (callback && update_func)
                {
                    auto color = update_func();
                    color.g = static_cast<uint8_t>(value);
                    callback(color);
                }
            }
        );
        g_slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Blue slider
        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-color-blue", "B:"), 20.0f))
            ->setSize(30.0f, GuiElement::GuiSizeMax);

        b_slider = new GuiSliderTweak(row, "", 0.0f, 255.0f, 0.0f,
            [this](float value)
            {
                if (callback && update_func)
                {
                    auto color = update_func();
                    color.b = static_cast<uint8_t>(value);
                    callback(color);
                }
            }
        );
        b_slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        if (with_alpha)
        {
            // Alpha slider
            row = new GuiElement(this, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", tr("tweak-color-alpha", "A:"), 20.0f))
                ->setSize(30.0f, GuiElement::GuiSizeMax);

            a_slider = new GuiSliderTweak(row, "", 0.0f, 255.0f, 255.0f,
                [this](float value)
                {
                    if (callback && update_func)
                    {
                        auto color = update_func();
                        color.a = static_cast<uint8_t>(value);
                        callback(color);
                    }
                }
            );
            a_slider->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        }

        // Preview row
        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        glm::u8vec4 color{255, 255, 255, 255};

        if (update_func)
        {
            color = update_func();
            r_slider->setValue(static_cast<float>(color.r));
            g_slider->setValue(static_cast<float>(color.g));
            b_slider->setValue(static_cast<float>(color.b));
            if (a_slider) a_slider->setValue(static_cast<float>(color.a));
        }
        GuiElement::onDraw(target);

        // Draw color preview rect in the space reserved by the preview row.
        const float preview_y = rect.position.y + (a_slider ? 120.0f : 90.0f);
        target.fillRect(sp::Rect(rect.position.x, preview_y, rect.size.x, 30.0f), color);
    }

    std::function<glm::u8vec4()> update_func;
    std::function<void(glm::u8vec4)> callback;
    GuiSliderTweak* r_slider;
    GuiSliderTweak* g_slider;
    GuiSliderTweak* b_slider;
    GuiSliderTweak* a_slider = nullptr;
};

// A multiline GuiTextEntry that tweaks a multiline string property. The
// entry grows with its text, like the Lua console's entry, and scrolls to keep
// the cursor visible.
class GuiMultilineTextTweak : public GuiTextEntry
{
public:
    GuiMultilineTextTweak(GuiContainer* owner)
    : GuiTextEntry(owner, "", "")
    {
        getLayout().fill_width = true;
        getLayout().match_content_x = false;
        setTextSize(18.0f);
        setMultiline(true);
        setWrap(true);
        // Start at a comfortable editing height, then grow with the text.
        setMinHeight(getLineSpacing() * 5.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (!focus) setText(update_func());
        GuiTextEntry::onDraw(target);
    }

    std::function<string()> update_func;
};

// GuiSelector for tweaking an assigned Faction entity. On the GM screen, this
// is mostly redundant with the faction_selector.
// TODO: Redundant with entity selector?
class GuiFactionSelectorTweak : public GuiSelector
{
public:
    GuiFactionSelectorTweak(GuiContainer* owner, string id, GuiSelector::func_t callback)
    : GuiSelector(owner, id, callback)
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
        addEntry(tr("tweak-faction", "(None)"), "");
        setSortByName(true);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        updateFactionList();
        if (update_func)
        {
            if (auto faction_entity = update_func())
            {
                // Find faction in list.
                // TODO: Search by string
                string search_key = faction_entity.toString();
                for (int i = 0; i < entryCount(); i++)
                {
                    if (getEntryValue(i) == search_key)
                    {
                        if (getSelectionIndex() != i) setSelectionIndex(i);
                        break;
                    }
                }
            }
            else setSelectionIndex(0);
        }

        GuiSelector::onDraw(target);
    }

    std::function<sp::ecs::Entity()> update_func;

private:
    float last_update_time = 0.0f;

    // Only update faction list every 1 second to avoid performance issues.
    void updateFactionList()
    {
        if (engine->getElapsedTime() - last_update_time < 1.0f) return;
        last_update_time = engine->getElapsedTime();

        int current_selection = getSelectionIndex();
        string current_value = current_selection >= 0 ? getEntryValue(current_selection) : "";

        // Clear all except "(None)" entry
        while (entryCount() > 1) removeEntry(entryCount() - 1);

        // Add all factions
        for (auto [entity, faction_info] : sp::ecs::Query<FactionInfo>())
            addEntry(getFactionDisplayName(faction_info), entity.toString());

        // Restore selection if faction still exists.
        if (!current_value.empty())
        {
            for (int i = 0; i < entryCount(); i++)
            {
                if (getEntryValue(i) == current_value)
                {
                    setSelectionIndex(i);
                    return;
                }
            }
        }

        // Default to (None).
        setSelectionIndex(0);
    }
};

// Lists all other factions and lets the GM set the current faction's relation
// to each one. Relation changes are applied to both factions, matching the Lua
// setFriendly(), setEnemy(), and setNeutral() APIs.
class GuiFactionRelationListTweak : public GuiElement
{
public:
    GuiFactionRelationListTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setAttribute("layout", "vertical");
    }

    virtual void onUpdate() override
    {
        auto subject = getSubject();
        auto entries = getOtherFactions(subject);

        bool rebuild = subject != cached_subject || entries.size() != rows.size();
        for (size_t i = 0; !rebuild && i < entries.size(); i++)
        {
            if (rows[i].faction != entries[i].faction || rows[i].name != entries[i].name)
                rebuild = true;
        }

        if (!rebuild) return;

        cached_subject = subject;
        for (auto& row : rows)
            row.container->destroy();
        rows.clear();
        cleanTree();

        for (const auto& entry : entries)
        {
            auto row = new GuiElement(this, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", entry.name, 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto selector = new GuiSelectorTweak(row, "FACTION_RELATION",
                [this, other = entry.faction](int index, string value)
                {
                    if (index < 0 || index > static_cast<int>(FactionRelation::Enemy))
                        return;

                    auto subject = getSubject();
                    if (!subject) return;

                    auto relation = static_cast<FactionRelation>(index);
                    if (auto info = subject.getComponent<FactionInfo>())
                        info->setRelation(other, relation);
                    // The captured entity is const inside the lambda, so copy
                    // it before requesting a mutable component pointer.
                    auto other_faction = other;
                    if (auto other_info = other_faction.getComponent<FactionInfo>())
                        other_info->setRelation(subject, relation);
                }
            );
            for (int relation = static_cast<int>(FactionRelation::Friendly);
                 relation <= static_cast<int>(FactionRelation::Enemy);
                 relation++)
            {
                selector->addEntry(
                    factionRelationToString(static_cast<FactionRelation>(relation)),
                    string(relation)
                );
            }
            selector->update_func = [this, other = entry.faction]() -> int
            {
                auto subject = getSubject();
                if (subject)
                {
                    if (auto info = subject.getComponent<FactionInfo>())
                        return static_cast<int>(info->getRelation(other));
                }
                return static_cast<int>(FactionRelation::Neutral);
            };
            selector->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            rows.push_back({entry.faction, entry.name, row});
        }

        setSize(GuiElement::GuiSizeMax, std::max(30.0f, 30.0f * static_cast<float>(rows.size())));
    }

private:
    struct FactionEntry
    {
        sp::ecs::Entity faction;
        string name;
    };

    struct RelationRow
    {
        sp::ecs::Entity faction;
        string name;
        GuiElement* container;
    };

    sp::ecs::Entity getSubject() const
    {
        return faction_getter ? faction_getter() : sp::ecs::Entity();
    }

    static std::vector<FactionEntry> getOtherFactions(sp::ecs::Entity subject)
    {
        std::vector<FactionEntry> entries;
        for (auto [faction_entity, info] : sp::ecs::Query<FactionInfo>())
        {
            if (faction_entity == subject)
                continue;
            string display_name = getFactionDisplayName(info);
            if (display_name.empty())
                display_name = tr("(unnamed)");
            entries.push_back({faction_entity, display_name});
        }
        std::sort(entries.begin(), entries.end(),
            [](const FactionEntry& a, const FactionEntry& b)
            {
                return a.name.lower() < b.name.lower();
            }
        );
        return entries;
    }

public:
    std::function<sp::ecs::Entity()> faction_getter;

private:
    sp::ecs::Entity cached_subject;
    std::vector<RelationRow> rows;
};

// Refresh the missile weapon type registry at a limited rate while a missile
// type consumer page is visible. This picks up name and order edits made in
// the Missile weapon data page without rebuilding the whole tweak dialog.
static void refreshMissileWeaponDataRegistry()
{
    static float last_refresh_time = -1000.0f;
    const float now = engine->getElapsedTime();
    if (now - last_refresh_time < 0.25f) return;
    last_refresh_time = now;
    MissileWeaponDataRegistry::instance().rebuild();
}

// Lists missile weapon types from the registry. Rebuilds its rows when types
// are added, removed, or renamed so consumers such as missile systems and
// mounts see new types without reopening the tweak dialog.
class GuiMissileTypeListTweak : public GuiElement
{
public:
    GuiMissileTypeListTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setAttribute("layout", "vertical");
    }

    virtual void onUpdate() override
    {
        if (isEffectivelyVisible()) refreshMissileWeaponDataRegistry();

        auto& registry = MissileWeaponDataRegistry::instance();
        const int type_count = registry.getTypeCount();

        std::vector<string> display_names;
        display_names.reserve(type_count);
        for (int i = 0; i < type_count; i++)
            display_names.push_back(registry.getLocaleNameForIndex(i));

        bool rebuild = type_count != cached_type_count;
        for (int i = 0; !rebuild && i < type_count; i++)
        {
            if (display_names[i] != cached_names[i])
                rebuild = true;
        }
        if (!rebuild) return;

        cached_type_count = type_count;
        cached_names = display_names;

        for (auto* row : rows) row->destroy();
        rows.clear();
        cleanTree();

        if (add_row)
        {
            for (int i = 0; i < type_count; i++)
            {
                auto* row = add_row(this, i, cached_names[i]);
                if (row) rows.push_back(row);
            }
        }

        setSize(GuiElement::GuiSizeMax, std::max(30.0f, 30.0f * static_cast<float>(type_count)));
    }

    // Creates one row for the missile type at the given registry index.
    std::function<GuiElement*(GuiContainer*, int, const string&)> add_row;

private:
    std::vector<GuiElement*> rows;
    std::vector<string> cached_names;
    int cached_type_count = -1;
};

// Selects a missile weapon type by registry index, including a None entry.
// Rebuilds its entries when the registry changes.
class GuiMissileTypeSelectorTweak : public GuiSelector
{
public:
    GuiMissileTypeSelectorTweak(GuiContainer* owner)
    : GuiSelector(owner, "MISSILE_TYPE_SELECTOR",
        [this](int index, string value)
        {
            if (type_setter) type_setter(value.toInt());
        })
    {
        setSize(GuiElement::GuiSizeMax, 30.0f);
        setTextSize(20.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (isEffectivelyVisible())
            refreshMissileWeaponDataRegistry();

        auto& registry = MissileWeaponDataRegistry::instance();
        const int type_count = registry.getTypeCount();

        std::vector<string> display_names;
        display_names.reserve(type_count);
        for (int i = 0; i < type_count; i++)
            display_names.push_back(registry.getLocaleNameForIndex(i));

        bool rebuild = type_count != cached_type_count;
        for (int i = 0; !rebuild && i < type_count; i++)
        {
            if (display_names[i] != cached_names[i])
                rebuild = true;
        }
        if (rebuild)
        {
            cached_type_count = type_count;
            cached_names = display_names;

            setOptions({});
            addEntry(tr("tweak-missile-type", "(None)"), string(MW_None));
            for (int i = 0; i < type_count; i++)
                addEntry(cached_names[i], string(i));
        }

        const int loaded = type_getter ? type_getter() : MW_None;
        bool found = false;
        for (int i = 0; i < entryCount(); i++)
        {
            if (getEntryValue(i).toInt() == loaded)
            {
                if (getSelectionIndex() != i)
                    setSelectionIndex(i);
                found = true;
                break;
            }
        }
        if (!found && entryCount() > 0 && getSelectionIndex() != 0)
            setSelectionIndex(0);

        GuiSelector::onDraw(target);
    }

    std::function<int()> type_getter;
    std::function<void(int)> type_setter;

private:
    std::vector<string> cached_names;
    int cached_type_count = -1;
};

// GuiLabel for displaying the countdown to a jump in progress.
// TODO: This doesn't need its own class unless there's another place to use
// this.
class GuiJumpCountdownDisplay : public GuiLabel
{
public:
    GuiJumpCountdownDisplay(GuiContainer* owner, sp::ecs::Entity& entity_ref)
    : GuiLabel(owner, "", " ---", 20.0f), entity(entity_ref)
    {
        setAlignment(sp::Alignment::CenterLeft);
        setSize(GuiElement::GuiSizeMax, 30.0f);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        auto v = entity.getComponent<JumpDrive>();
        if (v && v->delay > 0.0f)
            setText(" " + string(v->getSecondsToJump()));
        else
            setText(" ---");

        GuiLabel::onDraw(target);
    }

private:
    sp::ecs::Entity& entity;
};

// Lists and adds edit, add, and delete controls to tweak properties that are
// unordered_set<string>, such as lists of docking classes.
class GuiStringSetTweak : public GuiElement
{
public:
    GuiStringSetTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 150.0f);
        setAttribute("layout", "vertical");

        // List of current items
        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
            }
        );
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        // Add new item controls.
        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        new_item_entry = new GuiTextEntry(row, "", "");
        new_item_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                string new_item = new_item_entry->getText();
                if (!new_item.empty() && on_add)
                {
                    on_add(new_item);
                    new_item_entry->setText("");
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    string item = item_list->getEntryValue(selected_index);
                    on_remove(item);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_set = update_func();

            // Rebuild list if set changed.
            if (current_set.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (const auto& item : current_set) item_list->addEntry(item, item);
            }
        }
        GuiElement::onDraw(target);
    }

    std::function<std::unordered_set<string>()> update_func;
    std::function<void(const string&)> on_add;
    std::function<void(const string&)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* new_item_entry;
    int selected_index = -1;
};

// Lists and adds edit, add, and delete controls to tweak properties that are
// unordered_map<string, string>.
// TODO: Is this necessary? Only added it because it's GuiStringSetTweak with
// a second field.
class GuiStringMapTweak : public GuiElement
{
public:
    GuiStringMapTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 180.0f);
        setAttribute("layout", "vertical");

        // List of current key-value pairs.
        item_list = new GuiListbox(this, "", [this](int index, string value)
        {
            selected_index = index;
        });
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        // Add new item controls.
        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        key_entry = new GuiTextEntry(row, "", "");
        key_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        value_entry = new GuiTextEntry(row, "", "");
        value_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                string key = key_entry->getText();
                string value = value_entry->getText();
                if (!key.empty() && on_add)
                {
                    on_add(key, value);
                    key_entry->setText("");
                    value_entry->setText("");
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    string key = item_list->getEntryValue(selected_index);
                    on_remove(key);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_map = update_func();

            // Rebuild list if map changed.
            if (current_map.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (const auto& [key, value] : current_map)
                    item_list->addEntry(key + " = " + value, key);
            }
        }
        GuiElement::onDraw(target);
    }

    std::function<std::unordered_map<string, string>()> update_func;
    std::function<void(const string&, const string&)> on_add;
    std::function<void(const string&)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* key_entry;
    GuiTextEntry* value_entry;
    int selected_index = -1;
};

// Lists and adds edit, add, and delete controls to tweak properties that are
// std::vector<glm::vec2>, such as Zone outline points.
class GuiVec2VectorTweak : public GuiElement
{
public:
    GuiVec2VectorTweak(GuiContainer* owner) : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 150.0f);
        setAttribute("layout", "vertical");

        // List of current points
        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
            }
        );
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        // Add new point controls
        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", "X:", 16.0f))
            ->setSize(20.0f, GuiElement::GuiSizeMax);

        x_entry = new GuiTextEntry(row, "", "");
        x_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiLabel(row, "", "Y:", 16.0f))
            ->setSize(20.0f, GuiElement::GuiSizeMax);

        y_entry = new GuiTextEntry(row, "", "");
        y_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                string x_str = x_entry->getText();
                string y_str = y_entry->getText();
                if (!x_str.empty()
                    && !y_str.empty()
                    && on_add)
                {
                    glm::vec2 point(x_str.toFloat(), y_str.toFloat());
                    on_add(point);
                    x_entry->setText("");
                    y_entry->setText("");
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Pick"),
            [this]()
            {
                auto gm_screen = dynamic_cast<GameMasterScreen*>(getTopLevelContainer());
                if (!gm_screen) return;
                gm_screen->pickMapPosition([this](glm::vec2 point)
                {
                    if (map_pick_transform) point = map_pick_transform(point);
                    x_entry->setText(string(point.x, 1));
                    y_entry->setText(string(point.y, 1));
                });
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(55.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Draw"),
            [this]()
            {
                auto gm_screen = dynamic_cast<GameMasterScreen*>(getTopLevelContainer());
                if (!gm_screen) return;
                gm_screen->beginMapDraw(
                    [this](glm::vec2 point)
                    {
                        if (map_pick_transform) point = map_pick_transform(point);
                        if (on_add) on_add(point);
                    },
                    [this]()
                    {
                        if (!on_remove) return;
                        int count = update_func ? static_cast<int>(update_func().size()) : item_list->entryCount();
                        if (count > 0) on_remove(count - 1);
                    }
                );
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();

            // Rebuild list if vector size changed.
            if (current_vector.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (size_t i = 0; i < current_vector.size(); i++)
                {
                    const auto& point = current_vector[i];
                    string display = tr("{index}: {x}, {y}").format({
                        {"index", string(static_cast<int>(i))},
                        {"x", string(point.x, 1)},
                        {"y", string(point.y, 1)}
                    });
                    item_list->addEntry(display, string(static_cast<int>(i)));
                }
            }
        }
        GuiElement::onDraw(target);
    }

    std::function<std::vector<glm::vec2>()> update_func;
    std::function<void(const glm::vec2&)> on_add;
    // Remove by index
    std::function<void(int)> on_remove;
    // Called after any modification
    std::function<void()> on_change;
    // Optional conversion from map click world position to the point's coordinate space.
    std::function<glm::vec2(glm::vec2)> map_pick_transform;

private:
    GuiListbox* item_list;
    GuiTextEntry* x_entry;
    GuiTextEntry* y_entry;
    int selected_index = -1;
};

// Lists and adds edit, add, and delete controls to tweak
// std::vector<Database::KeyValue> Database entries.
class GuiDatabaseKeyValueTweak : public GuiElement
{
public:
    GuiDatabaseKeyValueTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 180.0f);
        setAttribute("layout", "vertical");

        // List key-value pairs.
        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
            }
        );
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 120.0f);

        // Add new key-value controls
        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        key_entry = new GuiTextEntry(row, "", "");
        key_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        value_entry = new GuiTextEntry(row, "", "");
        value_entry
            ->setTextSize(18.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                string key = key_entry->getText();
                string value = value_entry->getText();

                if (!key.empty() && on_add)
                {
                    on_add(key, value);
                    key_entry->setText("");
                    value_entry->setText("");
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();

            // Rebuild list if vector size changed
            if (current_vector.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (size_t i = 0; i < current_vector.size(); i++)
                {
                    const auto& kv = current_vector[i];
                    string display = string("{key} = {value}").format({
                        {"key", kv.key},
                        {"value", kv.value}
                    });
                    item_list->addEntry(display, string(static_cast<int>(i)));
                }
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<std::vector<Database::KeyValue>()> update_func;
    std::function<void(const string&, const string&)> on_add;
    // Remove by index
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* key_entry;
    GuiTextEntry* value_entry;
    int selected_index = -1;
};

// Fields to tweak a vector of InternalRooms::Room entities.
class GuiRoomVectorTweak : public GuiElement
{
public:
    GuiRoomVectorTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 210.0f);
        setAttribute("layout", "vertical");

        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
            }
        );
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        createLabeledEntry(row, "X:", pos_x_entry);
        createLabeledEntry(row, "Y:", pos_y_entry);

        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        createLabeledEntry(row, tr("tweak-width", "W:"), size_x_entry);
        createLabeledEntry(row, tr("tweak-height", "H:"), size_y_entry);

        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-room", "Ship system"), 18.0f))
            ->setSize(90.0f, GuiElement::GuiSizeMax);

        system_selector = new GuiSelector(row, "ROOM_SYSTEM_SEL", nullptr);
        system_selector->addEntry(tr("tweak-room", "None"), "-1");
        for (int i = 0; i < ShipSystem::COUNT; i++)
            system_selector->addEntry(getLocaleSystemName(static_cast<ShipSystem::Type>(i)), string(i));
        system_selector
            ->setTextSize(18.0f)
            ->setSelectionIndex(0)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                if (on_add)
                {
                    InternalRooms::Room room;
                    room.position = glm::ivec2(pos_x_entry->getText().toInt(), pos_y_entry->getText().toInt());
                    room.size = glm::ivec2(size_x_entry->getText().toInt(), size_y_entry->getText().toInt());
                    room.system = static_cast<ShipSystem::Type>(system_selector->getSelectionIndex() - 1);
                    on_add(room);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();
            if (current_vector.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (size_t i = 0; i < current_vector.size(); i++)
                {
                    const auto& room = current_vector[i];
                    const string display = tr("tweak-room", "({position_x},{position_y} {size_w}x{size_h}) {system_name}").format({
                        {"position_x", string(room.position.x)},
                        {"position_y", string(room.position.y)},
                        {"size_w", string(room.size.x)},
                        {"size_h", string(room.size.y)},
                        {"system_name", room.system == ShipSystem::Type::None ? "-" : getLocaleSystemName(room.system)}
                    });
                    item_list->addEntry(display, string(static_cast<int>(i)));
                }
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<std::vector<InternalRooms::Room>()> update_func;
    std::function<void(const InternalRooms::Room&)> on_add;
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* pos_x_entry;
    GuiTextEntry* pos_y_entry;
    GuiTextEntry* size_x_entry;
    GuiTextEntry* size_y_entry;
    GuiSelector* system_selector;
    int selected_index = -1;
};

// Fields to tweak a vector of InternalRooms::Door entities.
class GuiDoorVectorTweak : public GuiElement
{
public:
    GuiDoorVectorTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 210.0f);
        setAttribute("layout", "vertical");

        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
            }
        );
        item_list
            ->setTextSize(18.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        auto row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        createLabeledEntry(row, "X:", pos_x_entry);
        createLabeledEntry(row, "Y:", pos_y_entry);

        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-room", "Ship system"), 18.0f))
            ->setSize(90.0f, GuiElement::GuiSizeMax);

        horizontal_toggle = new GuiToggleButton(row, "DOOR_HORIZ", tr("tweak-door", "Horizontal"), nullptr);
        horizontal_toggle
            ->setTextSize(18.0f)
            ->setSize(80.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                if (on_add)
                {
                    InternalRooms::Door door;
                    door.position = glm::ivec2(pos_x_entry->getText().toInt(), pos_y_entry->getText().toInt());
                    door.horizontal = horizontal_toggle->getValue();
                    on_add(door);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();
            if (current_vector.size() != static_cast<size_t>(item_list->entryCount()))
            {
                item_list->setOptions({});
                for (size_t i = 0; i < current_vector.size(); i++)
                {
                    const auto& door = current_vector[i];
                    const string display = tr("tweak-door", "({position_x},{position_y}) {orientation}").format({
                        {"position_x", string(door.position.x)},
                        {"position_y", string(door.position.y)},
                        {"orientation", door.horizontal ? tr("tweak-door", "Horizontal") : tr("tweak-door", "Vertical")}
                    });
                    item_list->addEntry(display, string(static_cast<int>(i)));
                }
            }
        }
        GuiElement::onDraw(target);
    }

    std::function<std::vector<InternalRooms::Door>()> update_func;
    std::function<void(const InternalRooms::Door&)> on_add;
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* pos_x_entry;
    GuiTextEntry* pos_y_entry;
    GuiToggleButton* horizontal_toggle;
    int selected_index = -1;
};

// Fields to tweak a vector of EngineEmitter::Emitter entities.
class GuiEngineEmittersTweak : public GuiElement
{
public:
    GuiEngineEmittersTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 270.0f);
        setAttribute("layout", "vertical");

        // List all emitters in a selectable Listbox.
        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
                if (update_func)
                {
                    auto emitters = update_func();
                    if (index >= 0 && index < static_cast<int>(emitters.size()))
                    {
                        const auto& e = emitters[index];
                        pos_x_entry->setText(string(e.position.x, 2));
                        pos_y_entry->setText(string(e.position.y, 2));
                        pos_z_entry->setText(string(e.position.z, 2));
                        scale_entry->setText(string(e.scale, 2));
                        edit_color = e.color;
                    }
                }
            }
        );
        item_list
            ->setTextSize(16.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        // Set the emitter's coordinates of relative to the model's center.
        auto row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");

        createLabeledEntry(row, "X:", pos_x_entry);
        createLabeledEntry(row, "Y:", pos_y_entry);
        createLabeledEntry(row, "Z:", pos_z_entry);

        // Set the emitter's color.
        color_picker = new GuiColorPicker(this, false);
        color_picker->update_func = [this]() -> glm::u8vec4 {
            return glm::u8vec4(
                static_cast<uint8_t>(edit_color.r * 255.0f),
                static_cast<uint8_t>(edit_color.g * 255.0f),
                static_cast<uint8_t>(edit_color.b * 255.0f),
                255);
        };
        color_picker->callback = [this](glm::u8vec4 color) {
            edit_color = glm::vec3(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f);
        };

        // Set the emitter's scale.
        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Scale:"), 20.0f))
            ->setSize(40.0f, GuiElement::GuiSizeMax);

        scale_entry = new GuiTextEntry(row, "", "");
        scale_entry
            ->setTextSize(20.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        // Add, apply changes to, or remove the selected emitter.
        row = new GuiElement(this, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                if (on_add)
                {
                    EngineEmitter::Emitter e;
                    e.position = glm::vec3(pos_x_entry->getText().toFloat(), pos_y_entry->getText().toFloat(), pos_z_entry->getText().toFloat());
                    e.color = edit_color;
                    e.scale = scale_entry->getText().toFloat();
                    on_add(e);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Apply"),
            [this]()
            {
                if (selected_index >= 0 && selected_index < item_list->entryCount() && on_update)
                {
                    EngineEmitter::Emitter e;
                    e.position = glm::vec3(pos_x_entry->getText().toFloat(), pos_y_entry->getText().toFloat(), pos_z_entry->getText().toFloat());
                    e.color = edit_color;
                    e.scale = scale_entry->getText().toFloat();
                    on_update(selected_index, e);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();
            std::vector<string> entries;
            entries.reserve(current_vector.size());

            // Update the emitter list's entries.
            for (size_t i = 0; i < current_vector.size(); i++)
            {
                const auto& e = current_vector[i];
                entries.push_back(string("{index}: x {x}, y {y}, z {z}; scale {scale}").format({
                    {"index", static_cast<int>(i)},
                    {"x", string(e.position.x, 1)},
                    {"y", string(e.position.y, 1)},
                    {"z", string(e.position.z, 1)},
                    {"scale", string(e.scale, 2)}
                }));
            }

            // Resize the emitter list.
            if (entries.size() != static_cast<size_t>(item_list->entryCount())
                || entries != cached_entries)
            {
                cached_entries = entries;
                item_list->setOptions({});
                for (size_t i = 0; i < entries.size(); i++)
                    item_list->addEntry(entries[i], string(static_cast<int>(i)));
                if (selected_index >= 0 && selected_index < item_list->entryCount())
                    item_list->setSelectionIndex(selected_index);
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<std::vector<EngineEmitter::Emitter>()> update_func;
    std::function<void(const EngineEmitter::Emitter&)> on_add;
    std::function<void(int, const EngineEmitter::Emitter&)> on_update;
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* pos_x_entry;
    GuiTextEntry* pos_y_entry;
    GuiTextEntry* pos_z_entry;
    GuiColorPicker* color_picker;
    glm::vec3 edit_color{1.0f, 1.0f, 1.0f};
    GuiTextEntry* scale_entry;
    int selected_index = -1;
    std::vector<string> cached_entries;
};

// Helper to get berth type name without a DockingBay instance.
static string getBerthTypeName(DockingBay::Berth::Type type)
{
    switch (type)
    {
        case DockingBay::Berth::Type::Hangar: return tr("dockingbay", "Hangar");
        case DockingBay::Berth::Type::Energy: return tr("dockingbay", "Energy");
        case DockingBay::Berth::Type::Supply: return tr("dockingbay", "Supply");
        case DockingBay::Berth::Type::Thermal: return tr("dockingbay", "Thermal");
        case DockingBay::Berth::Type::Repair: return tr("dockingbay", "Repair");
        case DockingBay::Berth::Type::Storage: return tr("dockingbay", "Storage");
    }
    return tr("dockingbay", "Unknown type");
}

// Custom widget to tweak DockingBay::berths.
class GuiBerthVectorTweak : public GuiElement
{
public:
    GuiBerthVectorTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 300.0f);
        setAttribute("layout", "vertical");

        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
                if (update_func)
                {
                    auto berths = update_func();
                    if (index >= 0 && index < static_cast<int>(berths.size()))
                    {
                        const auto& b = berths[index];
                        move_time_entry->setText(string(b.move_time, 2));
                        transfer_rate_entry->setText(string(b.transfer_rate, 2));
                        type_selector->setSelectionIndex(static_cast<int>(b.type));
                    }
                }
            }
        );
        item_list
            ->setTextSize(16.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        auto row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        (new GuiLabel(row, "", tr("tweak-text", "Type:"), 18.0f))
            ->setSize(60.0f, GuiElement::GuiSizeMax);
        type_selector = new GuiSelector(row, "BERTH_TYPE", nullptr);
        type_selector->addEntry(tr("dockingbay", "Hangar"), "0");
        type_selector->addEntry(tr("dockingbay", "Energy"), "1");
        type_selector->addEntry(tr("dockingbay", "Supply"), "2");
        type_selector->addEntry(tr("dockingbay", "Thermal"), "3");
        type_selector->addEntry(tr("dockingbay", "Repair"), "4");
        type_selector->addEntry(tr("dockingbay", "Storage"), "5");
        type_selector->setTextSize(18.0f)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        (new GuiLabel(row, "", tr("tweak-text", "Move time:"), 18.0f))
            ->setSize(80.0f, GuiElement::GuiSizeMax);
        move_time_entry = new GuiTextEntry(row, "", "");
        move_time_entry->setTextSize(18.0f)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        (new GuiLabel(row, "", tr("tweak-text", "Transfer rate:"), 18.0f))
            ->setSize(80.0f, GuiElement::GuiSizeMax);
        transfer_rate_entry = new GuiTextEntry(row, "", "");
        transfer_rate_entry->setTextSize(18.0f)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Apply"),
            [this]()
            {
                if (selected_index >= 0 && selected_index < item_list->entryCount() && on_update)
                {
                    DockingBay::Berth b;
                    b.type = static_cast<DockingBay::Berth::Type>(type_selector->getSelectionIndex());
                    b.move_time = move_time_entry->getText().toFloat();
                    b.transfer_rate = transfer_rate_entry->getText().toFloat();
                    on_update(selected_index, b);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();
            std::vector<string> entries;
            entries.reserve(current_vector.size());

            for (size_t i = 0; i < current_vector.size(); i++)
            {
                const auto& b = current_vector[i];
                entries.push_back(string("{index}: {type} move {move_time} rate {transfer_rate}").format({
                    {"index", static_cast<int>(i)},
                    {"type", getBerthTypeName(b.type)},
                    {"move_time", string(b.move_time, 1)},
                    {"transfer_rate", string(b.transfer_rate, 1)}
                }));
            }

            if (entries.size() != static_cast<size_t>(item_list->entryCount())
                || entries != cached_entries)
            {
                cached_entries = entries;
                item_list->setOptions({});
                for (size_t i = 0; i < entries.size(); i++)
                    item_list->addEntry(entries[i], string(static_cast<int>(i)));
                if (selected_index >= 0 && selected_index < item_list->entryCount())
                    item_list->setSelectionIndex(selected_index);
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<std::vector<DockingBay::Berth>()> update_func;
    std::function<void(int, const DockingBay::Berth&)> on_update;
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiSelector* type_selector;
    GuiTextEntry* move_time_entry;
    GuiTextEntry* transfer_rate_entry;
    int selected_index = -1;
    std::vector<string> cached_entries;
};

// Custom widget to tweak NebulaRenderer::clouds.
class GuiCloudVectorTweak : public GuiElement
{
public:
    GuiCloudVectorTweak(GuiContainer* owner)
    : GuiElement(owner, "")
    {
        setSize(GuiElement::GuiSizeMax, 210.0f);
        setAttribute("layout", "vertical");

        item_list = new GuiListbox(this, "",
            [this](int index, string value)
            {
                selected_index = index;
                if (update_func)
                {
                    auto clouds = update_func();
                    if (index >= 0 && index < static_cast<int>(clouds.size()))
                    {
                        const auto& c = clouds[index];
                        offset_x_entry->setText(string(c.offset.x, 2));
                        offset_y_entry->setText(string(c.offset.y, 2));
                        texture_entry->setText(c.texture.name);
                        size_entry->setText(string(c.size, 2));
                    }
                }
            }
        );
        item_list
            ->setTextSize(16.0f)
            ->setButtonHeight(20.0f)
            ->setSize(GuiElement::GuiSizeMax, 90.0f);

        auto row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        createLabeledEntry(row, "X:", offset_x_entry);
        createLabeledEntry(row, "Y:", offset_y_entry);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        createLabeledEntry(row, tr("tweak-text", "Texture:"), texture_entry);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        createLabeledEntry(row, tr("tweak-text", "Size:"), size_entry);

        row = new GuiElement(this, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Add"),
            [this]()
            {
                if (on_add)
                {
                    NebulaRenderer::Cloud c;
                    c.offset = glm::vec2(offset_x_entry->getText().toFloat(), offset_y_entry->getText().toFloat());
                    c.texture.name = texture_entry->getText();
                    c.size = size_entry->getText().toFloat();
                    on_add(c);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Apply"),
            [this]()
            {
                if (selected_index >= 0 && selected_index < item_list->entryCount() && on_update)
                {
                    NebulaRenderer::Cloud c;
                    c.offset = glm::vec2(offset_x_entry->getText().toFloat(), offset_y_entry->getText().toFloat());
                    c.texture.name = texture_entry->getText();
                    c.size = size_entry->getText().toFloat();
                    on_update(selected_index, c);
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Del"),
            [this]()
            {
                if (selected_index >= 0
                    && selected_index < item_list->entryCount()
                    && on_remove)
                {
                    on_remove(selected_index);
                    selected_index = -1;
                }
            }
        ))
            ->setTextSize(18.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);
    }

    virtual void onDraw(sp::RenderTarget& target) override
    {
        if (update_func)
        {
            auto current_vector = update_func();
            std::vector<string> entries;
            entries.reserve(current_vector.size());

            for (size_t i = 0; i < current_vector.size(); i++)
            {
                const auto& c = current_vector[i];
                entries.push_back(string("{index}: ({x},{y}) {texture} size {size}").format({
                    {"index", static_cast<int>(i)},
                    {"x", string(c.offset.x, 1)},
                    {"y", string(c.offset.y, 1)},
                    {"texture", c.texture.name},
                    {"size", string(c.size, 2)}
                }));
            }

            if (entries.size() != static_cast<size_t>(item_list->entryCount())
                || entries != cached_entries)
            {
                cached_entries = entries;
                item_list->setOptions({});
                for (size_t i = 0; i < entries.size(); i++)
                    item_list->addEntry(entries[i], string(static_cast<int>(i)));
                if (selected_index >= 0 && selected_index < item_list->entryCount())
                    item_list->setSelectionIndex(selected_index);
            }
        }

        GuiElement::onDraw(target);
    }

    std::function<std::vector<NebulaRenderer::Cloud>()> update_func;
    std::function<void(const NebulaRenderer::Cloud&)> on_add;
    std::function<void(int, const NebulaRenderer::Cloud&)> on_update;
    std::function<void(int)> on_remove;

private:
    GuiListbox* item_list;
    GuiTextEntry* offset_x_entry;
    GuiTextEntry* offset_y_entry;
    GuiTextEntry* texture_entry;
    GuiTextEntry* size_entry;
    int selected_index = -1;
    std::vector<string> cached_entries;
};

// BEGIN macros for GM tweak UI elements

// Add a new tweak page for the given component.
#define ADD_PAGE(LABEL, COMPONENT) \
    new_page = new GuiTweakPage(content); \
    new_page->has_component = [](sp::ecs::Entity e) { return e.hasComponent<COMPONENT>(); }; \
    new_page->add_component = [page_ptr = new_page](sp::ecs::Entity e) { \
        e.addComponent<COMPONENT>(); \
        for (auto& fn : page_ptr->apply_functions) fn(); \
    }; \
    new_page->remove_component = [](sp::ecs::Entity e) { e.removeComponent<COMPONENT>(); }; \
    pages.push_back(new_page); \
    page_labels.push_back(LABEL);
// Add a new label to this tweak page.
#define ADD_LABEL(LABEL) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        row->setAttribute("margin", "0, 0, 10, 0"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->addBackground()->setAlignment(sp::Alignment::Center)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
    } while(0)
// Add a field to tweak a string value for the given component.
#define ADD_TEXT_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, ui]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; return ui->getText(); }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text; }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text; } \
        }); \
    } while(0)
// Add a field to tweak a forced-uppercase string value for the given component.
#define ADD_UPPER_TEXT_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, ui]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; return ui->getText(); }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text.upper(); }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text.upper(); } \
        }); \
    } while(0)
// Add a text field to tweak a float value for the given component.
#define ADD_NUM_TEXT_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, ui]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(static_cast<float>(v->VALUE), 3); return ui->getText(); }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<decltype(v->VALUE)>(text.toFloat()); }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<decltype(v->VALUE)>(text.toFloat()); } \
        }); \
    } while(0)
// Add a text field to tweak a float value for the given component, using
// getter and setter methods instead of direct field access.
#define ADD_NUM_TEXT_TWEAK_GS(LABEL, COMPONENT, GETTER, SETTER) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, ui]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(static_cast<float>(v->GETTER()), 3); return ui->getText(); }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->SETTER(text.toFloat()); }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->SETTER(text.toFloat()); } \
        }); \
    } while(0)
// Add a slider and text field to tweak a float value within a range for the
// given component.
#define ADD_NUM_SLIDER_TWEAK(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f, [this](float number) { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->VALUE = number; \
        }); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return ui->value_entry->getText().toFloat(); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->value_entry->getText(); \
            if (!text.empty()) { \
                if (auto v = entity.getComponent<COMPONENT>()) \
                    v->VALUE = text.toFloat(); \
            } \
        }); \
    } while(0)
// Add a slider and text field to tweak an integer value within a range for the
// given component.
#define ADD_NUM_SLIDER_TWEAK_DETENT(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, VALUE, DETENT, SNAP) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f, [this](float number) { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->VALUE = number; \
        }); \
        ui->addSnapValue(DETENT, SNAP); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return ui->value_entry->getText().toFloat(); \
        }; \
    } while(0)
#define ADD_NUM_SLIDER_TWEAK_SCALED(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, VALUE, SCALE, PRECISION) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f, [this](float number) { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->VALUE = number; \
        }); \
        ui->setDisplayScale(SCALE, PRECISION); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return ui->value_entry->getText().toFloat() / (SCALE); \
        }; \
    } while(0)
#define ADD_NUM_SLIDER_TWEAK_GS_SCALED(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, GETTER, SETTER, SCALE, PRECISION) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f, [this](float number) { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->SETTER(number); \
        }); \
        ui->setDisplayScale(SCALE, PRECISION); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->GETTER(); \
            return ui->value_entry->getText().toFloat() / (SCALE); \
        }; \
    } while(0)
#define ADD_NUM_SLIDER_TWEAK_COOLANT(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", 0.0f, 0.0f, 0.0f, [this](float number) { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->VALUE = number; \
        }); \
        ui->update_func = [this, ui]() -> float { \
            auto coolant = entity.getComponent<Coolant>(); \
            float max_value = coolant ? Coolant::max_per_system : 0.0f; \
            if (ui->slider->getRangeMax() != max_value) \
                ui->setRange(0.0f, max_value); \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return 0.0f; \
        }; \
    } while(0)
#define ADD_INT_SLIDER_TWEAK(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", static_cast<float>(MIN_VALUE), static_cast<float>(MAX_VALUE), 0u, [this](float number) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<decltype(v->VALUE)>(number); }); \
        for (float i = static_cast<float>(MIN_VALUE); i <= static_cast<float>(MAX_VALUE); i++) \
            ui->addSnapValue(i, 0.5f); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return static_cast<float>(v->VALUE); \
            return ui->value_entry->getText().toFloat(); }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->value_entry->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text.toInt(); } \
        }); \
    } while(0)
#define ADD_INT_SLIDER_TWEAK_GS(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", static_cast<float>(MIN_VALUE), static_cast<float>(MAX_VALUE), 0u, [this](float number) { if (auto v = entity.getComponent<COMPONENT>()) v->SET(static_cast<decltype(v->VALUE)>(number)); }); \
        for (float i = static_cast<float>(MIN_VALUE); i <= static_cast<float>(MAX_VALUE); i++) \
            ui->addSnapValue(i, 0.5f); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return static_cast<float>(v->GET()); \
            return ui->value_entry->getText().toFloat(); }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->value_entry->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->SET(text.toInt()); } \
        }); \
    } while(0)
// Add a toggle button to tweak a Boolean field for the given component.
#define ADD_BOOL_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        auto ui = new GuiToggleTweak(row, LABEL, [this](bool value) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = value; }); \
        ui->update_func = [this, ui]() -> bool { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return ui->getValue(); \
        }; \
        new_page->apply_functions.push_back([this, ui]() \
        { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                v->VALUE = ui->getValue(); \
        }); \
    } while(0)
// Add a selector to select, add, and remove vector members of the given component.
#define ADD_VECTOR(LABEL, COMPONENT, VECTOR) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        vector_selector = new GuiVectorTweak(row, "VECTOR_SELECTOR"); \
        vector_selector->update_func = [this]() -> size_t { if (auto v = entity.getComponent<COMPONENT>()) return v->VECTOR.size(); return 0; }; \
        auto add = new GuiButton(row, "", tr("tweak-button", "Add"), [this, vector_selector](){ if (auto v = entity.getComponent<COMPONENT>()) { v->VECTOR.emplace_back(); vector_selector->setSelectionIndex(static_cast<int>(v->VECTOR.size())); } }); \
        add->setTextSize(20.0f)->setSize(50.0f, GuiElement::GuiSizeMax); \
        auto del = new GuiButton(row, "", tr("tweak-button", "Del"), [this](){ auto v = entity.getComponent<COMPONENT>(); if (v && v->VECTOR.size() > 0) v->VECTOR.pop_back(); }); \
        del->setTextSize(20.0f)->setSize(50.0f, GuiElement::GuiSizeMax); \
    } while(0)
// Add a text field to tweak a float value in a vector of the given component.
#define ADD_VECTOR_NUM_TEXT_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE); \
            return ui->getText(); \
        }; \
        ui->callback([this, vector_selector, new_page](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = static_cast<decltype(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE)>(text.toFloat()); \
            if (new_page->mark_dirty) new_page->mark_dirty(); \
        }); \
    } while(0)
// Add a text field to tweak a float value in a vector of the given component
// using getter and setter functions.
#define ADD_VECTOR_NUM_TEXT_TWEAK_GS(LABEL, COMPONENT, VECTOR, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(v->VECTOR[vector_selector->getSelectedVectorIndex()].GET()); \
            return ui->getText(); \
        }; \
        ui->callback([this, vector_selector, new_page](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].SET(static_cast<decltype(v->VECTOR[0].GET())>(text.toFloat())); \
            if (new_page->mark_dirty) new_page->mark_dirty(); \
        }); \
    } while(0)
// Add text fields to tweak a float value and its corresponding maximum value
// in a vector of the given component.
#define ADD_VECTOR_VALUE_MAX_TWEAK(LABEL, COMPONENT, VECTOR, VALUE, MAX_VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiValueMaxTweak(row); \
        ui->val_update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return static_cast<float>(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE); \
            return ui->val_input->getText().toFloat(); }; \
        ui->max_update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return static_cast<float>(v->VECTOR[vector_selector->getSelectedVectorIndex()].MAX_VALUE); \
            return ui->max_input->getText().toFloat(); }; \
        ui->val_callback = [this, vector_selector](float val) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = static_cast<std::remove_reference_t<decltype(v->VECTOR[0].VALUE)>>(val); }; \
        ui->max_callback = [this, vector_selector](float val) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].MAX_VALUE = static_cast<std::remove_reference_t<decltype(v->VECTOR[0].MAX_VALUE)>>(val); }; \
    } while(0)
// Add a toggle button to tweak a Boolean value in a vector of the given
// component.
#define ADD_VECTOR_BOOL_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiToggleTweak(row, "", [this, vector_selector](bool value) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = value; }); \
        ui->update_func = [this, vector_selector, ui]() -> bool { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return ui->getValue(); }; \
    } while(0)
// Add toggle buttons to tweak a bitwise mask in a vector of the given
// component.
#define ADD_VECTOR_TOGGLE_MASK_TWEAK(LABEL, COMPONENT, VECTOR, VALUE, MASK) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        auto ui = new GuiToggleTweak(row, LABEL, [this, vector_selector](bool value) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                if (value) v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE |= (MASK); else v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE &=~(MASK); } \
            }); \
        ui->update_func = [this, vector_selector, ui]() -> bool { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE & (MASK); \
            return ui->getValue(); }; \
    } while(0)
// Add a slider and text field to tweak a float value in a vector within a range
// for the given component.
#define ADD_VECTOR_NUM_SLIDER_TWEAK(LABEL, COMPONENT, VECTOR, MIN_VALUE, MAX_VALUE, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f, [this, vector_selector](float number) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = number; \
        }); \
        ui->addOverlay(2u, 20.0f); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return ui->value_entry->getText().toFloat(); \
        }; \
    } while(0)
// Add a rotation dial to tweak a 0-360 float value for the given component.
#define ADD_ROTATION_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 60.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiRotationDialTweak(row); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                auto& value = v->VALUE; \
                float normalized = normalizeAngle(value); \
                if (normalized != value) value = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(normalized); \
                return normalized; \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); \
        }; \
        ui->callback = [this](float val) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(normalizeAngle(val)); }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->value_entry->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(normalizeAngle(text.toFloat())); } \
        }); \
    } while(0)
#define ADD_ROTATION_TWEAK_GS(LABEL, COMPONENT, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 60.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiRotationDialTweak(row); \
        ui->update_func = [this, ui]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                auto value = v->GET(); \
                float normalized = normalizeAngle(value); \
                if (normalized != value) value = static_cast<std::remove_reference_t<decltype(v->GET())>>(normalized); \
                return normalized; \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); \
        }; \
        ui->callback = [this](float val) { if (auto v = entity.getComponent<COMPONENT>()) v->SET(static_cast<std::remove_reference_t<decltype(v->GET())>>(normalizeAngle(val))); }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->value_entry->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->SET(static_cast<std::remove_reference_t<decltype(v->GET())>>(normalizeAngle(text.toFloat()))); } \
        }); \
    } while(0)
// Add a rotation dial to tweak a 0-360 float value in a vector of the given
// component.
#define ADD_VECTOR_ROTATION_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 60.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiRotationDialTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                auto& value = v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
                float normalized = normalizeAngle(value); \
                if (normalized != value) value = static_cast<std::remove_reference_t<decltype(v->VECTOR[0].VALUE)>>(normalized); \
                return normalized; \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); }; \
        ui->callback = [this, vector_selector](float val) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = static_cast<std::remove_reference_t<decltype(v->VECTOR[0].VALUE)>>(normalizeAngle(val)); }; \
    } while(0)
// Add a rotation dial to tweak a 0-360 float value in a vector of the given
// component using getter and setter functions.
#define ADD_VECTOR_ROTATION_TWEAK_GS(LABEL, COMPONENT, VECTOR, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 60.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiRotationDialTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                const float value = v->VECTOR[vector_selector->getSelectedVectorIndex()].GET(); \
                const float normalized = normalizeAngle(value); \
                if (normalized != value) v->VECTOR[vector_selector->getSelectedVectorIndex()].SET(normalized); \
                return normalizeAngle(v->VECTOR[vector_selector->getSelectedVectorIndex()].GET()); \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); }; \
        ui->callback = [this, vector_selector](float val) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].SET(normalizeAngle(val)); }; \
    } while(0)
// Add a selector to tweak an enumerated value in a vector of the given
// component.
#define ADD_VECTOR_NUM_BAR_TWEAK_DYNAMIC(LABEL, COMPONENT, VECTOR, MIN_VALUE, MAX_MEMBER, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiProgressbarTweak(row, "", MIN_VALUE, 0.0f, 0.0f); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                const auto& entry = v->VECTOR[vector_selector->getSelectedVectorIndex()]; \
                float max_value = entry.MAX_MEMBER > 0.0f ? entry.MAX_MEMBER : 0.001f; \
                if (ui->getRangeMax() != max_value) ui->setRange(MIN_VALUE, max_value); \
                return entry.VALUE; \
            } \
            return 0.0f; \
        }; \
    } while(0)
#define ADD_VECTOR_READONLY_INT_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiReadOnlyLabel(row); \
        ui->update_func = [this, vector_selector]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(static_cast<int>(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE)); \
            return ""; \
        }; \
    } while(0)
#define ADD_VECTOR_ANGLE_SLIDER_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", 0.0f, 360.0f, 0.0f, [this, vector_selector](float number) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = normalizeAngle(number); \
        }); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                auto& value = v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
                float normalized = normalizeAngle(value); \
                if (normalized != value) value = normalized; \
                return normalized; \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); \
        }; \
    } while(0)
// Add a slider and text field to tweak a 0-360 float value in a vector of the
// given component using getter and setter functions.
#define ADD_VECTOR_ANGLE_SLIDER_TWEAK_GS(LABEL, COMPONENT, VECTOR, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSliderTweak(row, "", 0.0f, 360.0f, 0.0f, [this, vector_selector](float number) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].SET(normalizeAngle(number)); \
        }); \
        ui->update_func = [this, vector_selector, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                const float value = v->VECTOR[vector_selector->getSelectedVectorIndex()].GET(); \
                const float normalized = normalizeAngle(value); \
                if (normalized != value) v->VECTOR[vector_selector->getSelectedVectorIndex()].SET(normalized); \
                return normalizeAngle(v->VECTOR[vector_selector->getSelectedVectorIndex()].GET()); \
            } \
            return normalizeAngle(ui->value_entry->getText().toFloat()); \
        }; \
    } while(0)
#define ADD_VECTOR_ENUM_TWEAK(LABEL, COMPONENT, VECTOR, VALUE, MIN_VALUE, MAX_VALUE, STRING_CONVERT_FUNCTION) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSelectorTweak(row, "", [this, vector_selector, new_page](int index, string value) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = static_cast<decltype(decltype(COMPONENT::VECTOR)::value_type::VALUE)>(index + MIN_VALUE); \
            if (new_page->mark_dirty) new_page->mark_dirty(); \
        }); \
        for (int enum_value = MIN_VALUE; enum_value <= MAX_VALUE; enum_value++) \
            ui->addEntry(STRING_CONVERT_FUNCTION(static_cast<decltype(decltype(COMPONENT::VECTOR)::value_type::VALUE)>(enum_value)), string(enum_value)); \
        ui->update_func = [this, vector_selector, ui]() -> int { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return static_cast<int>(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE) - static_cast<int>(MIN_VALUE); \
            return ui->getSelectionIndex(); \
        }; \
    } while(0)
// Tweak the given ship system's properties using a collection of defined
// fields.
#define ADD_SHIP_SYSTEM_TWEAK(SYSTEM) \
      ADD_BOOL_TWEAK(tr("tweak-text", "Hackable"), SYSTEM, can_be_hacked); \
      ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Health current/max:"), SYSTEM, health, health_max); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Power level:"), SYSTEM, 0.0f, 3.0f, power_level); \
      ADD_NUM_SLIDER_TWEAK_DETENT(tr("tweak-text", "Power request:"), SYSTEM, 0.0f, 3.0f, power_request, 1.0f, 0.1f); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Heat:"), SYSTEM, 0.0f, 1.0f, heat_level); \
      ADD_NUM_SLIDER_TWEAK_COOLANT(tr("tweak-text", "Coolant:"), SYSTEM, coolant_level); \
      ADD_NUM_SLIDER_TWEAK_COOLANT(tr("tweak-text", "Coolant request:"), SYSTEM, coolant_request); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Hacked:"), SYSTEM, 0.0f, 1.0f, hacked_level); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy rate factor:"), SYSTEM, power_factor); \
      { \
          auto row = new GuiElement(new_page->tweaks, ""); \
          row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
          (new GuiLabel(row, "", tr("tweak-text", "Value x power level x 0.08 = energy drained/sec"), 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
      } \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Heat added/sec:"), SYSTEM, heat_add_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Coolant change/sec:"), SYSTEM, coolant_change_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Power change/sec:"), SYSTEM, power_change_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Auto repair/sec:"), SYSTEM, auto_repair_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Overheat damage/sec:"), SYSTEM, damage_per_second_on_overheat);
// As ADD_SHIP_SYSTEM_TWEAK, but for a ShipSystem that is a member of another
// component (i.e. front/rear shields as ship systems of the Shields component)
#define ADD_SHIP_SYSTEM_TWEAK_MEMBER(COMPONENT, SUBSYSTEM) \
      ADD_BOOL_TWEAK(tr("tweak-text", "Hackable"), COMPONENT, SUBSYSTEM.can_be_hacked); \
      ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Health current/max:"), COMPONENT, SUBSYSTEM.health, SUBSYSTEM.health_max); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Power level:"), COMPONENT, 0.0f, 3.0f, SUBSYSTEM.power_level); \
      ADD_NUM_SLIDER_TWEAK_DETENT(tr("tweak-text", "Power request:"), COMPONENT, 0.0f, 3.0f, SUBSYSTEM.power_request, 1.0f, 0.1f); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Heat:"), COMPONENT, 0.0f, 1.0f, SUBSYSTEM.heat_level); \
      ADD_NUM_SLIDER_TWEAK_COOLANT(tr("tweak-text", "Coolant:"), COMPONENT, SUBSYSTEM.coolant_level); \
      ADD_NUM_SLIDER_TWEAK_COOLANT(tr("tweak-text", "Coolant request:"), COMPONENT, SUBSYSTEM.coolant_request); \
      ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Hacked:"), COMPONENT, 0.0f, 1.0f, SUBSYSTEM.hacked_level); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy rate factor:"), COMPONENT, SUBSYSTEM.power_factor); \
      { \
          auto row = new GuiElement(new_page->tweaks, ""); \
          row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
          (new GuiLabel(row, "", tr("tweak-text", "Value x power level x 0.08 = energy drained/sec"), 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
      } \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Heat added/sec:"), COMPONENT, SUBSYSTEM.heat_add_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Coolant change/sec:"), COMPONENT, SUBSYSTEM.coolant_change_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Power change/sec:"), COMPONENT, SUBSYSTEM.power_change_rate_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Auto repair/sec:"), COMPONENT, SUBSYSTEM.auto_repair_per_second); \
      ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Overheat damage/sec:"), COMPONENT, SUBSYSTEM.damage_per_second_on_overheat);
// Select an entity from a list of extant entities as the value of a component
// property.
#define ADD_ENTITY_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiEntityPicker(row, "ENTITY_PICKER", [this](int index, string value) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = value.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(value); \
        }); \
        ui->update_func = [this, ui]() -> sp::ecs::Entity { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            int idx = ui->getSelectionIndex(); \
            if (idx < 0) return sp::ecs::Entity(); \
            string val = ui->getEntryValue(idx); \
            return val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            int idx = ui->getSelectionIndex(); \
            if (idx >= 0) { \
                string val = ui->getEntryValue(idx); \
                if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
            } \
        }); \
        (new GuiButton(row, "", tr("tweak-button", "Pick"), \
            [this]() \
            { \
                auto gm_screen = dynamic_cast<GameMasterScreen*>(getTopLevelContainer()); \
                if (!gm_screen) return; \
                gm_screen->pickMapEntity([this](sp::ecs::Entity picked) \
                { \
                    if (!picked) return; \
                    if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = picked; \
                }); \
            } \
        )) \
            ->setTextSize(18.0f) \
            ->setSize(55.0f, GuiElement::GuiSizeMax); \
    } while(0)
// Select an entity from a list of extant Database entities as the parent value
// of an entity with the Database component.
#define ADD_DATABASE_PARENT_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiDatabaseParentPicker(row, "DATABASE_PARENT_PICKER", [this](int index, string value) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = value.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(value); \
        }); \
        ui->update_func = [this, ui]() -> sp::ecs::Entity { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            int idx = ui->getSelectionIndex(); \
            if (idx < 0) return sp::ecs::Entity(); \
            string val = ui->getEntryValue(idx); \
            return val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            int idx = ui->getSelectionIndex(); \
            if (idx >= 0) { \
                string val = ui->getEntryValue(idx); \
                if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
            } \
        }); \
    } while(0)
// Add fields to tweak a float X/Y-coordinate value for the given component.
#define ADD_VEC2_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiVec2Tweak(row); \
        ui->update_func = [this, ui]() -> glm::vec2 { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return glm::vec2(ui->x_input->getText().toFloat(), ui->y_input->getText().toFloat()); \
        }; \
        ui->callback = [this](glm::vec2 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = val; \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string x_text = ui->x_input->getText(); \
            string y_text = ui->y_input->getText(); \
            if (!x_text.empty() || !y_text.empty()) { \
                if (auto v = entity.getComponent<COMPONENT>()) { \
                    glm::vec2 val = v->VALUE; \
                    if (!x_text.empty()) val.x = x_text.toFloat(); \
                    if (!y_text.empty()) val.y = y_text.toFloat(); \
                    v->VALUE = val; \
                } \
            } \
        }); \
    } while(0)
#define ADD_VEC2_TWEAK_GS(LABEL, COMPONENT, GET, SET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiVec2Tweak(row); \
        ui->update_func = [this, ui]() -> glm::vec2 { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->GET(); \
            return glm::vec2(ui->x_input->getText().toFloat(), ui->y_input->getText().toFloat()); \
        }; \
        ui->callback = [this](glm::vec2 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->SET(val); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string x_text = ui->x_input->getText(); \
            string y_text = ui->y_input->getText(); \
            if (!x_text.empty() || !y_text.empty()) { \
                if (auto v = entity.getComponent<COMPONENT>()) { \
                    glm::vec2 val = v->GET(); \
                    if (!x_text.empty()) val.x = x_text.toFloat(); \
                    if (!y_text.empty()) val.y = y_text.toFloat(); \
                    v->SET(val); \
                } \
            } \
        }); \
    } while(0)
// Add fields to tweak a float value and its corresponding maximum value.
#define ADD_VALUE_MAX_TWEAK(LABEL, COMPONENT, VALUE, MAX_VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiValueMaxTweak(row); \
        ui->val_update_func = [this, ui]() -> float { if (auto v = entity.getComponent<COMPONENT>()) return static_cast<float>(v->VALUE); return ui->val_input->getText().toFloat(); }; \
        ui->max_update_func = [this, ui]() -> float { if (auto v = entity.getComponent<COMPONENT>()) return static_cast<float>(v->MAX_VALUE); return ui->max_input->getText().toFloat(); }; \
        ui->val_callback = [this](float val) { if (auto v = entity.getComponent<COMPONENT>()) { val = std::min(val, static_cast<float>(v->MAX_VALUE)); v->VALUE = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(val); } }; \
        ui->max_callback = [this](float val) { if (auto v = entity.getComponent<COMPONENT>()) v->MAX_VALUE = static_cast<std::remove_reference_t<decltype(v->MAX_VALUE)>>(val); }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string val_text = ui->val_input->getText(); \
            string max_text = ui->max_input->getText(); \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                if (!max_text.empty()) v->MAX_VALUE = static_cast<std::remove_reference_t<decltype(v->MAX_VALUE)>>(max_text.toFloat()); \
                if (!val_text.empty()) { float capped = std::min(val_text.toFloat(), static_cast<float>(v->MAX_VALUE)); v->VALUE = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(capped); } \
            } \
        }); \
    } while(0)
// Add field a field to tweak the integer value of the given missile type array
// index for the given component.
#define ADD_VALUE_MAX_INT_TWEAK(LABEL, COMPONENT, VALUE, MAX_VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiValueMaxTweak(row); \
        ui->setDisplayPrecision(0); \
        ui->val_update_func = [this, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); if (v) return float(v->VALUE); return ui->val_input->getText().toFloat(); }; \
        ui->max_update_func = [this, ui]() -> float { auto v = entity.getComponent<COMPONENT>(); if (v) return float(v->MAX_VALUE); return ui->max_input->getText().toFloat(); }; \
        ui->val_callback = [this](float val) { auto v = entity.getComponent<COMPONENT>(); if (v) v->VALUE = static_cast<std::remove_reference_t<decltype(v->VALUE)>>(val); }; \
        ui->max_callback = [this](float val) { auto v = entity.getComponent<COMPONENT>(); if (v) v->MAX_VALUE = static_cast<std::remove_reference_t<decltype(v->MAX_VALUE)>>(val); }; \
    } while(0)
#define ADD_MISSILE_ARRAY_TWEAK(LABEL, COMPONENT, ARRAY, INDEX) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(static_cast<float>(v->ARRAY[INDEX])); return ""; }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->ARRAY[INDEX] = text.toInt(); }); \
    } while(0)
// Add fields to tweak an integer X/Y-coordinate value for the given component.
#define ADD_IVEC2_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiVec2Tweak(row); \
        ui->update_func = [this, ui]() -> glm::vec2 { \
            if (auto v = entity.getComponent<COMPONENT>()) return glm::vec2(v->VALUE); \
            return glm::vec2(ui->x_input->getText().toFloat(), ui->y_input->getText().toFloat()); \
        }; \
        ui->callback = [this](glm::vec2 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::ivec2(val); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            string x_text = ui->x_input->getText(); \
            string y_text = ui->y_input->getText(); \
            if (!x_text.empty() || !y_text.empty()) { \
                if (auto v = entity.getComponent<COMPONENT>()) { \
                    glm::ivec2 val = v->VALUE; \
                    if (!x_text.empty()) val.x = static_cast<int>(x_text.toFloat()); \
                    if (!y_text.empty()) val.y = static_cast<int>(y_text.toFloat()); \
                    v->VALUE = val; \
                } \
            } \
        }); \
    } while(0)
// Add sliders and text fields to tweak an RGBA color value for a component.
#define ADD_COLOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 150.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiColorPicker(row); \
        ui->update_func = [this, ui]() -> glm::u8vec4 { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return glm::u8vec4( \
                static_cast<uint8_t>(ui->r_slider->getValue()), \
                static_cast<uint8_t>(ui->g_slider->getValue()), \
                static_cast<uint8_t>(ui->b_slider->getValue()), \
                static_cast<uint8_t>(ui->a_slider->getValue())); \
        }; \
        ui->callback = [this](glm::u8vec4 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = val; \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::u8vec4( \
                static_cast<uint8_t>(ui->r_slider->getValue()), \
                static_cast<uint8_t>(ui->g_slider->getValue()), \
                static_cast<uint8_t>(ui->b_slider->getValue()), \
                static_cast<uint8_t>(ui->a_slider->getValue())); \
        }); \
    } while(0)
// Add sliders and text fields to tweak an RGB (no alpha) color value for a
// component.
#define ADD_VEC3_COLOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 120.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiColorPicker(row, false); \
        ui->update_func = [this, ui]() -> glm::u8vec4 { \
            auto v = entity.getComponent<COMPONENT>(); \
            glm::vec3 color = v ? v->VALUE : glm::vec3(ui->r_slider->getValue() / 255.0f, ui->g_slider->getValue() / 255.0f, ui->b_slider->getValue() / 255.0f); \
            return glm::u8vec4(static_cast<uint8_t>(color.r * 255.0f), static_cast<uint8_t>(color.g * 255.0f), static_cast<uint8_t>(color.b * 255.0f), 255); \
        }; \
        ui->callback = [this](glm::u8vec4 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::vec3(val.r / 255.0f, val.g / 255.0f, val.b / 255.0f); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::vec3(ui->r_slider->getValue() / 255.0f, ui->g_slider->getValue() / 255.0f, ui->b_slider->getValue() / 255.0f); \
        }); \
    } while(0)
// Add a multiline text field to tweak a multiline string value for the given
// component.
#define ADD_TEXT_MULTILINE_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->getLayout().fill_width = true; \
        row->getLayout().match_content_x = false; \
        row->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::TopRight)->setSize(GuiElement::GuiSizeMax, 30.0f); \
        auto ui = new GuiMultilineTextTweak(row); \
        ui->update_func = [this, ui]() -> string { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return ui->getText(); \
        }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text; }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text; } \
        }); \
    } while(0)
// Add a selector to tweak a faction-related value for a component.
#define ADD_FACTION_SELECTOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiFactionSelectorTweak(row, "FACTION_SELECTOR", [this](int index, string value) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = value.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(value); \
        }); \
        ui->update_func = [this, ui]() -> sp::ecs::Entity { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            int idx = ui->getSelectionIndex(); \
            if (idx < 0) return sp::ecs::Entity(); \
            string val = ui->getEntryValue(idx); \
            return val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            int idx = ui->getSelectionIndex(); \
            if (idx >= 0) { \
                string val = ui->getEntryValue(idx); \
                if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = val.empty() ? sp::ecs::Entity() : sp::ecs::Entity::fromString(val); \
            } \
        }); \
    } while(0)
// Add a selector to tweak an enumerated value for a component.
#define ADD_ENUM_TWEAK(LABEL, COMPONENT, VALUE, MIN_VALUE, MAX_VALUE, STRING_CONVERT_FUNCTION) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiSelectorTweak(row, "ENUM_SELECTOR", [this](int index, string value) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<decltype(v->VALUE)>(index + MIN_VALUE); \
        }); \
        for (int enum_value = MIN_VALUE; enum_value <= MAX_VALUE; enum_value++) \
            ui->addEntry(STRING_CONVERT_FUNCTION(static_cast<decltype(COMPONENT{}.VALUE)>(enum_value)), string(enum_value)); \
        ui->update_func = [this, ui]() -> int { \
            if (auto v = entity.getComponent<COMPONENT>()) return static_cast<int>(v->VALUE) - static_cast<int>(MIN_VALUE); \
            return ui->getSelectionIndex(); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            int idx = ui->getSelectionIndex(); \
            if (idx >= 0) { \
                if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = static_cast<decltype(v->VALUE)>(idx + MIN_VALUE); \
            } \
        }); \
    } while(0)
// Add a selector to add or remove string values from an unordered set in a
// component.
#define ADD_STRING_SET_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 150.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiStringSetTweak(row); \
        ui->update_func = [this]() -> std::unordered_set<string> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const string& item) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.insert(item); \
                v->VALUE##_dirty = true; \
            } \
        }; \
        ui->on_remove = [this](const string& item) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.erase(item); \
                v->VALUE##_dirty = true; \
            } \
        }; \
    } while(0)
// Add a selector to add or remove string values from an unordered map in a
// component.
#define ADD_STRING_MAP_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 180.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiStringMapTweak(row); \
        ui->update_func = [this]() -> std::unordered_map<string, string> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const string& key, const string& value) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE[key] = value; \
            } \
        }; \
        ui->on_remove = [this](const string& key) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.erase(key); \
            } \
        }; \
    } while(0)
// Add fields to tweak a float X/Y-coordinate value of a vector for the given
// component.
#define ADD_VEC2_VECTOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 150.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiVec2VectorTweak(row); \
        ui->update_func = [this]() -> std::vector<glm::vec2> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const glm::vec2& point) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.push_back(point); \
                v->updateTriangles(); \
            } \
        }; \
        ui->on_remove = [this](int index) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && index >= 0 && index < static_cast<int>(v->VALUE.size())) { \
                v->VALUE.erase(v->VALUE.begin() + index); \
                v->updateTriangles(); \
            } \
        }; \
    } while(0)
// Add fields to add, remove, and tweak key/value fields in a Database entity.
#define ADD_DATABASE_KEYVALUE_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 180.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiDatabaseKeyValueTweak(row); \
        ui->update_func = [this]() -> std::vector<Database::KeyValue> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const string& key, const string& value) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.push_back({key, value}); \
                v->VALUE##_dirty = true; \
            } \
        }; \
        ui->on_remove = [this](int index) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && index >= 0 && index < static_cast<int>(v->VALUE.size())) { \
                v->VALUE.erase(v->VALUE.begin() + index); \
                v->VALUE##_dirty = true; \
            } \
        }; \
    } while(0)
// Add fields to add, remove, and tweak rooms in an InternalRooms entity.
#define ADD_ROOM_VECTOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 250.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiRoomVectorTweak(row); \
        ui->update_func = [this]() -> std::vector<InternalRooms::Room> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const InternalRooms::Room& room) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.push_back(room); \
                v->VALUE##_dirty = true; \
            } \
        }; \
        ui->on_remove = [this](int index) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && index >= 0 && index < static_cast<int>(v->VALUE.size())) { \
                v->VALUE.erase(v->VALUE.begin() + index); \
                v->VALUE##_dirty = true; \
            } \
        }; \
    } while(0)

// Add fields to add, remove, and tweak doors in an InternalRooms entity.
#define ADD_DOOR_VECTOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 250.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiDoorVectorTweak(row); \
        ui->update_func = [this]() -> std::vector<InternalRooms::Door> { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->VALUE; \
            return {}; \
        }; \
        ui->on_add = [this](const InternalRooms::Door& door) { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                v->VALUE.push_back(door); \
                v->VALUE##_dirty = true; \
            } \
        }; \
        ui->on_remove = [this](int index) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && index >= 0 && index < static_cast<int>(v->VALUE.size())) { \
                v->VALUE.erase(v->VALUE.begin() + index); \
                v->VALUE##_dirty = true; \
            } \
        }; \
    } while(0)
// Add a text field to tweak an integer value for the given component.
#define ADD_INT_TEXT_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, ui]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(v->VALUE, 0); return ui->getText(); }; \
        ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text.toInt(); }); \
        new_page->apply_functions.push_back([this, ui]() { \
            string text = ui->getText(); \
            if (!text.empty()) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = text.toInt(); } \
        }); \
    } while(0)
// Add a text field to tweak a string value in a vector of the given component.
#define ADD_VECTOR_TEXT_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiTextTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return ui->getText(); \
        }; \
        ui->callback([this, vector_selector, new_page](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = text; \
            if (new_page->mark_dirty) new_page->mark_dirty(); \
        }); \
    } while(0)
// Add a multiline text field to tweak a multiline string value in a vector of
// the given component.
#define ADD_VECTOR_TEXT_MULTILINE_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->getLayout().fill_width = true; \
        row->getLayout().match_content_x = false; \
        row->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::TopRight)->setSize(GuiElement::GuiSizeMax, 30.0f); \
        auto ui = new GuiMultilineTextTweak(row); \
        ui->update_func = [this, vector_selector, ui]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return ui->getText(); \
        }; \
        ui->callback([this, vector_selector](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = text; \
        }); \
    } while(0)
// Add sliders and text fields to tweak an RGBA color value in a vector of the
// given component.
#define ADD_VECTOR_COLOR_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 150.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiColorPicker(row); \
        ui->update_func = [this, vector_selector, ui]() -> glm::u8vec4 { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return glm::u8vec4( \
                static_cast<uint8_t>(ui->r_slider->getValue()), \
                static_cast<uint8_t>(ui->g_slider->getValue()), \
                static_cast<uint8_t>(ui->b_slider->getValue()), \
                static_cast<uint8_t>(ui->a_slider->getValue())); \
        }; \
        ui->callback = [this, vector_selector](glm::u8vec4 val) { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE = val; \
        }; \
    } while(0)
// Add text fields to tweak a glm::vec3 value for the given component.
#define ADD_VEC3_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto x_ui = new GuiTextTweak(row); \
        x_ui->update_func = [this]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(v->VALUE.x, 3); return ""; }; \
        x_ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE.x = text.toFloat(); }); \
        auto y_ui = new GuiTextTweak(row); \
        y_ui->update_func = [this]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(v->VALUE.y, 3); return ""; }; \
        y_ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE.y = text.toFloat(); }); \
        auto z_ui = new GuiTextTweak(row); \
        z_ui->update_func = [this]() -> string { if (auto v = entity.getComponent<COMPONENT>()) return string(v->VALUE.z, 3); return ""; }; \
        z_ui->callback([this](string text) { if (auto v = entity.getComponent<COMPONENT>()) v->VALUE.z = text.toFloat(); }); \
        new_page->apply_functions.push_back([this, x_ui, y_ui, z_ui]() { \
            if (auto v = entity.getComponent<COMPONENT>()) { \
                string x_text = x_ui->getText(); \
                string y_text = y_ui->getText(); \
                string z_text = z_ui->getText(); \
                if (!x_text.empty()) v->VALUE.x = x_text.toFloat(); \
                if (!y_text.empty()) v->VALUE.y = y_text.toFloat(); \
                if (!z_text.empty()) v->VALUE.z = z_text.toFloat(); \
            } \
        }); \
    } while(0)
// Add text fields to tweak a glm::vec3 value in a vector of the given
// component.
#define ADD_VECTOR_VEC3_TWEAK(LABEL, COMPONENT, VECTOR, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto x_ui = new GuiTextTweak(row); \
        x_ui->update_func = [this, vector_selector]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.x, 3); \
            return ""; }; \
        x_ui->callback([this, vector_selector](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.x = text.toFloat(); }); \
        auto y_ui = new GuiTextTweak(row); \
        y_ui->update_func = [this, vector_selector]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.y, 3); \
            return ""; }; \
        y_ui->callback([this, vector_selector](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.y = text.toFloat(); }); \
        auto z_ui = new GuiTextTweak(row); \
        z_ui->update_func = [this, vector_selector]() -> string { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return string(v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.z, 3); \
            return ""; }; \
        z_ui->callback([this, vector_selector](string text) { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.z = text.toFloat(); }); \
        new_page->apply_functions.push_back([this, vector_selector, x_ui, y_ui, z_ui]() { \
            auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) { \
                string x_text = x_ui->getText(); \
                string y_text = y_ui->getText(); \
                string z_text = z_ui->getText(); \
                if (!x_text.empty()) v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.x = x_text.toFloat(); \
                if (!y_text.empty()) v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.y = y_text.toFloat(); \
                if (!z_text.empty()) v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE.z = z_text.toFloat(); \
            } \
        }); \
    } while(0)
// Add sliders and text fields to tweak an RGBA color value stored as
// glm::vec4 for the given component.
#define ADD_VEC4_COLOR_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 150.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiColorPicker(row); \
        ui->update_func = [this, ui]() -> glm::u8vec4 { \
            if (auto v = entity.getComponent<COMPONENT>()) return glm::u8vec4(v->VALUE.r * 255.0f, v->VALUE.g * 255.0f, v->VALUE.b * 255.0f, v->VALUE.a * 255.0f); \
            return glm::u8vec4( \
                static_cast<uint8_t>(ui->r_slider->getValue()), \
                static_cast<uint8_t>(ui->g_slider->getValue()), \
                static_cast<uint8_t>(ui->b_slider->getValue()), \
                static_cast<uint8_t>(ui->a_slider->getValue())); \
        }; \
        ui->callback = [this](glm::u8vec4 val) { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::vec4(val.r / 255.0f, val.g / 255.0f, val.b / 255.0f, val.a / 255.0f); \
        }; \
        new_page->apply_functions.push_back([this, ui]() { \
            if (auto v = entity.getComponent<COMPONENT>()) v->VALUE = glm::vec4(ui->r_slider->getValue() / 255.0f, ui->g_slider->getValue() / 255.0f, ui->b_slider->getValue() / 255.0f, ui->a_slider->getValue() / 255.0f); \
        }); \
    } while(0)
// Add a read-only progress bar to display a float runtime value for the given
// component.
#define ADD_READONLY_LABEL_TWEAK(LABEL, COMPONENT, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row \
            ->setSize(GuiElement::GuiSizeMax, 30.0f) \
            ->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiReadOnlyLabel(row); \
        ui->update_func = [this]() -> string { auto v = entity.getComponent<COMPONENT>(); if (v) return string(v->VALUE, 3); return ""; }; \
    } while(0)
#define ADD_NUM_BAR_TWEAK(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiProgressbarTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f); \
        ui->update_func = [this]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) \
                return v->VALUE; \
            return 0.0f; \
        }; \
    } while(0)
// Use a getter function for a read-only progress bar displaying a float value.
#define ADD_NUM_BAR_TWEAK_GS(LABEL, COMPONENT, MIN_VALUE, MAX_VALUE, GET) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiProgressbarTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f); \
        ui->update_func = [this]() -> float { \
            if (auto v = entity.getComponent<COMPONENT>()) return v->GET(); \
            return 0.0f; \
        }; \
    } while(0)
// Add a read-only progress bar to display a float runtime value in a vector of
// the given component.
#define ADD_VECTOR_NUM_BAR_TWEAK(LABEL, COMPONENT, VECTOR, MIN_VALUE, MAX_VALUE, VALUE) do { \
        auto row = new GuiElement(new_page->tweaks, ""); \
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal"); \
        (new GuiLabel(row, "", LABEL, 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax); \
        auto ui = new GuiProgressbarTweak(row, "", MIN_VALUE, MAX_VALUE, 0.0f); \
        ui->update_func = [this, vector_selector]() -> float { auto v = entity.getComponent<COMPONENT>(); \
            if (v && vector_selector->getSelectedVectorIndex() >= 0 && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->VECTOR.size())) \
                return v->VECTOR[vector_selector->getSelectedVectorIndex()].VALUE; \
            return 0.0f; \
        }; \
    } while(0)

// END macros for GM tweak UI elements

// Add a tweak preview to the page for a given entity.
static void addEntityTweakPreview(GuiTweakPage* page, std::function<sp::ecs::Entity()> get_entity, GuiEntityTweakPreview::ShowDetails show_options)
{
    auto preview = new GuiEntityTweakPreview(page);
    preview
        ->setPosition(0.0f, 0.0f, sp::Alignment::BottomLeft)
        ->setSize(250.0f, 250.0f);
    preview->getEntity = get_entity;
    preview->show_options = show_options;
}

GuiEntityTweak::GuiEntityTweak(GuiContainer* owner)
: GuiPanel(owner, "GM_TWEAK_DIALOG")
{
    setPosition(0.0f, -100.0f, sp::Alignment::BottomCenter);
    setSize(GuiElement::GuiSizeMax, 700.0f);
    setAttribute("margin", "50, 0");
    setAttribute("layout", "vertical");

    title_bar = new GuiElement(this, "GM_TWEAK_DIALOG_TITLE");
    title_bar
        ->setSize(GuiElement::GuiSizeMax, 50.0f)
        ->setAttribute("layout", "horizontal");

    title = new GuiLabel(title_bar, "", tr("tweak-title", "Tweak entity:"), 30.0f);
    title
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, 50.0f);

    (new GuiButton(title_bar, "SHOW_BUTTON", tr("button", "Show"),
        [this]()
        {
            auto transform = entity.getComponent<sp::Transform>();
            // Access the GM screen that should own this dialog.
            auto gm_screen = dynamic_cast<GameMasterScreen*>(getOwner());
            if (!transform || !gm_screen) return;

            // Center the entity in the map area above the tweak dialog.
            const auto screen_rect = getOwner()->getRect();
            const auto dialog_rect = getRect();
            const glm::vec2 visible_center(screen_rect.center().x, dialog_rect.position.y * 0.5f);
            gm_screen->moveMapTo(transform->getPosition(), visible_center - screen_rect.center());
        }
    ))
        ->setTextSize(30.0f)
        ->setSize(100.0f, 50.0f);

    description_toggle = new GuiButton(title_bar, "DESCRIPTION_TOGGLE", tr("button-help", "?"),
        [this]() { setDescriptionVisible(!description_visible); }
    );
    description_toggle
        ->setTextSize(30.0f)
        ->setSize(50.0f, 50.0f);

    (new GuiButton(title_bar, "CLOSE_BUTTON", tr("button-close", "X"),
        [this]() { hide(); }
    ))
        ->setTextSize(30.0f)
        ->setSize(50.0f, 50.0f);

    content = new GuiElement(this, "GM_TWEAK_DIALOG_CONTENT");
    content
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "horizontal");
    content
        ->setAttribute("padding", "20");

    auto left_panel = new GuiElement(content, "");
    left_panel
        ->setSize(300.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");

    search_filter = new GuiTextEntry(left_panel, "COMPONENT_SEARCH", "");
    search_filter
        ->callback(
            [this](string value)
            {
                if (value.empty())
                {
                    in_search_view = false;
                    showGroups();
                }
                else showSearchResults(value);
            }
        )
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    show_existing_toggle = new GuiButton(
        left_panel,
        "SHOW_EXISTING_TOGGLE",
        tr("tweak", "Show only existing components"),
        [this]()
        {
            show_only_existing = !show_only_existing;
            show_existing_toggle->setStyle(
                show_only_existing
                    ? "button.toggle.on"
                    : "button.toggle.off"
            );

            if (in_search_view)
                showSearchResults(search_filter->getText());
            else if (current_group_index >= 0)
                showGroupComponents(current_group_index);
            else showGroups();
        }
    );
    show_existing_toggle
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    component_list = new GuiListbox(
        left_panel,
        "",
        [this](int index, string value)
        {
            if (in_search_view)
            {
                if (index >= 0 && index < static_cast<int>(search_result_indices.size()))
                {
                    const int pi = search_result_indices[index];

                    for (auto page : pages) page->hide();

                    pages[pi]->show();
                    showPageDescription(pi);
                }
            }
            else if (
                in_group_view
                && index >= 0
                && index < static_cast<int>(filtered_group_indices.size())
            )
                showGroupComponents(filtered_group_indices[index]);
            else if (index == 0) showGroups();
            else
            {
                const int pi = filtered_indices[index - 1];
                for (auto page : pages) page->hide();
                pages[pi]->show();
                showPageDescription(pi);
            }
        }
    );
    component_list->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    GuiTweakPage* new_page;
    GuiVectorTweak* vector_selector;

    const string identity_group = tr("tweak-group", "Identity");
    const string position_movement_group = {tr("tweak-group", "Position & movement")};
    const string ai_pathfinding_group = {tr("tweak-group", "AI & pathfinding")};
    const string combat_group = {tr("tweak-group", "Combat")};
    const string projectiles_group = {tr("tweak-group", "Projectiles")};
    const string ship_systems_group = {tr("tweak-group", "Ship systems")};
    const string player_group = {tr("tweak-group", "Player")};
    const string sensors_group = {tr("tweak-group", "Sensors")};
    const string drones_group = {tr("tweak-group", "Drones")};
    const string comms_docking_group = {tr("tweak-group", "Comms & docking")};
    const string countermeasures_group = {tr("tweak-group", "Countermeasures")};
    const string world_group = {tr("tweak-group", "World")};
    const string rendering_group = {tr("tweak-group", "Rendering")};
    const string scripting_group = {tr("tweak-group", "Scripting")};

    // Define navigation groups by tweak page indices.
    component_groups = {
        {identity_group, {}},
        {position_movement_group, {}},
        {ai_pathfinding_group, {}},
        {combat_group, {}},
        {projectiles_group, {}},
        {ship_systems_group, {}},
        {player_group, {}},
        {sensors_group, {}},
        {drones_group, {}},
        {comms_docking_group, {}},
        {countermeasures_group, {}},
        {world_group, {}},
        {rendering_group, {}},
        {scripting_group, {}}
    };

    auto addPageToGroup = [&](const string& group_name)
    {
        for (auto& g : component_groups)
        {
            if (g.name == group_name)
            {
                g.page_indices.push_back(static_cast<int>(pages.size()) - 1);
                return;
            }
        }
    };

    auto addMissileTypeAllowedTweak = [this](GuiTweakPage* page, GuiVectorTweak* selector)
    {
        auto list = new GuiMissileTypeListTweak(page->tweaks);
        list->add_row = [this, selector](GuiContainer* owner, int mwi, const string& type_name) -> GuiElement*
        {
            auto row = new GuiElement(owner, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            auto ui = new GuiToggleTweak(
                row,
                tr("tweak-text", "Allow {type} in this tube").replace("{type}", type_name),
                [this, selector, mwi](bool value)
                {
                    auto v = entity.getComponent<Mounts>();
                    int mount_index = selector->getSelectedVectorIndex();

                    if (
                        v
                        && mount_index >= 0
                        && mount_index < static_cast<int>(v->mounts.size())
                    )
                    {
                        uint32_t mask = 1U << mwi;
                        if (value)
                            v->mounts[mount_index].type_allowed_mask |= mask;
                        else
                            v->mounts[mount_index].type_allowed_mask &= ~mask;
                    }
                }
            );
            ui->update_func = [this, selector, ui, mwi]() -> bool
            {
                auto v = entity.getComponent<Mounts>();
                int mount_index = selector->getSelectedVectorIndex();

                if (
                    v
                    && mount_index >= 0
                    && mount_index < static_cast<int>(v->mounts.size())
                )
                    return v->mounts[mount_index].type_allowed_mask & (1U << mwi);

                return ui->getValue();
            };
            return row;
        };
    };

    auto addMissileTypeLoadedTweak = [this](GuiTweakPage* page, GuiVectorTweak* selector)
    {
        auto row = new GuiElement(page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Type loaded:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiMissileTypeSelectorTweak(row);
        ui->type_getter = [this, selector]() -> int
        {
            auto v = entity.getComponent<Mounts>();
            int mount_index = selector->getSelectedVectorIndex();

            if (
                v
                && mount_index >= 0
                && mount_index < static_cast<int>(v->mounts.size())
            )
                return v->mounts[mount_index].type_loaded;

            return MW_None;
        };
        ui->type_setter = [this, selector](int type_index)
        {
            auto v = entity.getComponent<Mounts>();
            int mount_index = selector->getSelectedVectorIndex();

            if (
                v
                && mount_index >= 0
                && mount_index < static_cast<int>(v->mounts.size())
            )
                v->mounts[mount_index].type_loaded = type_index;
        };
    };

    // Transform component, custom implementation since it uses functions
    // instead of direct access to members.
    ADD_PAGE(tr("tweak-tab", "Transform"), sp::Transform);
    new_page->description = tr("tweak-transform", "Sets the entity's position (X, Y) and rotation angle. Position is in game units (1000 = 1U), heading in degrees (0 = up/north-facing/rotation 270).");
    addEntityTweakPreview(new_page, [this]() { return entity; }, GuiEntityTweakPreview::ShowDetails::None);
    ADD_VEC2_TWEAK_GS(tr("tweak-tab", "Position:"), sp::Transform, getPosition, setPosition);
    ADD_ROTATION_TWEAK_GS(tr("tweak-text", "Heading:"), sp::Transform, getHeading, setHeading);
    addPageToGroup(position_movement_group);

    // Physics component
    ADD_PAGE(tr("tweak-tab", "Physics"), sp::Physics);
    new_page->description = tr("tweak-physics", "If present, this component subjects this entity to physics interactions. Sets the physics body type (Sensor, Dynamic, Static), shape (Circle or Rectangle), size, velocity, and angular velocity.");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Type:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSelectorTweak(row, "PHYSICS_TYPE",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<sp::Physics>())
                    v->setType(static_cast<sp::Physics::Type>(index));
            }
        );

        for (int i = 0; i <= 2; i++)
        {
            ui->addEntry(
                physicsTypeToString(static_cast<sp::Physics::Type>(i)),
                string(i)
            );
        }

        ui->update_func = [this]() -> int
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return static_cast<int>(v->getType());

            return 0;
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Shape:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSelectorTweak(row, "PHYSICS_SHAPE",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<sp::Physics>())
                {
                    auto type = v->getType();
                    auto size = v->getSize();

                    if (index == 0) v->setCircle(type, size.x);
                    else v->setRectangle(type, size);
                }
            }
        );

        for (int i = 0; i <= 1; i++)
        {
            ui->addEntry(
                physicsShapeToString(static_cast<sp::Physics::Shape>(i)),
                string(i)
            );
        }

        ui->update_func = [this]() -> int
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return static_cast<int>(v->getShape());

            return 0;
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Radius:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return string(v->getLargestDimension(), 3);

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<sp::Physics>())
                    v->setCircle(v->getType(), text.toFloat());
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto btn = new GuiButtonTweak(row, tr("tweak-button", "Sync radar trace radius to physics radius"),
            [this]()
            {
                if (auto phys = entity.getComponent<sp::Physics>())
                {
                    if (auto trace = entity.getComponent<RadarTrace>())
                        trace->radius = phys->getLargestDimension();
                }
            }
        );

        btn
            ->setTextSize(20.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        btn->enable_update_func = [this]() -> bool
        {
            return entity.hasComponent<RadarTrace>();
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Size (W x H):"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto w_ui = new GuiTextTweak(row);
        w_ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return string(v->getSize().x, 3);

            return "";
        };
        w_ui->callback([this](string text) {
            if (auto v = entity.getComponent<sp::Physics>())
            {
                auto size = v->getSize();
                size.x = text.toFloat();
                v->setRectangle(v->getType(), size);
            }
        });

        auto h_ui = new GuiTextTweak(row);
        h_ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return string(v->getSize().y, 3);

            return "";
        };
        h_ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<sp::Physics>())
                {
                    auto size = v->getSize();
                    size.y = text.toFloat();
                    v->setRectangle(v->getType(), size);
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Velocity:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiVec2Tweak(row);
        ui->update_func = [this]() -> glm::vec2
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return v->getVelocity();

            return glm::vec2(0.0f, 0.0f);
        };
        ui->callback = [this](glm::vec2 val)
        {
            if (auto v = entity.getComponent<sp::Physics>())
                v->setVelocity(val);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Angular velocity:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<sp::Physics>())
                return string(v->getAngularVelocity(), 3);

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<sp::Physics>())
                    v->setAngularVelocity(text.toFloat());
            }
        );
    }

    addPageToGroup(position_movement_group);

    ADD_PAGE(tr("tweak-tab", "Callsign"), CallSign);
    new_page->description = tr("tweak-callsign", "The callsign displayed on radar views and in communications.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Callsign:"), CallSign, callsign);
    addPageToGroup(identity_group);

    ADD_PAGE(tr("tweak-tab", "Type name"), TypeName);
    new_page->description = tr("tweak-typename", "The ship type name used internally by EmptyEpsilon, such as 'Atlantis', and its localized display string for the current locale, which appears in the science database.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Type name:"), TypeName, type_name);
    ADD_TEXT_TWEAK(tr("tweak-text", "Localized type name:"), TypeName, localized);
    addPageToGroup(identity_group);

    ADD_PAGE(tr("tweak-tab", "Coolant"), Coolant);
    new_page->description = tr("tweak-coolant", "Adds heat accumulation to ship systems possessed by this entity, and a coolant resource to manage it. If this component is absent, this entity's ship systems don't generate heat.\n\nCapacity is the total coolant shared by all systems, on the same scale as a single system's allocation, where 10 is 100% for one system. The default capacity of 10 therefore provides enough coolant for one system at 100%; 20 provides enough for two systems at 100%, and 5 provides half of one system at 100%. Engineering displays capacity in these terms, as a percentage of one system, so a capacity of 20 displays as 200%. Normal values are around 10. The maximum per system is fixed at 10 and cannot be changed; increase capacity to supply more systems at once.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Capacity:"), Coolant, max);
    ADD_BOOL_TWEAK(tr("tweak-text", "Automatic coolant distribution"), Coolant, auto_levels);
    addPageToGroup(ship_systems_group);

    ADD_PAGE(tr("tweak-tab", "Hull"), Hull);
    new_page->description = tr("tweak-hull", "Structural hit points. If an entity with a hull has zero hull points, its Allow destruction property is enabled, and it takes damage, the entity can be destroyed. Docking to certain entities can restore hull points.\n\nCallback members on_destruction and on_taking_damage can't be tweaked via this dialog.");
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Hull:"), Hull, current, max);
    ADD_BOOL_TWEAK(tr("tweak-text", "Entity can be destroyed"), Hull, allow_destruction);
    ADD_BOOL_TWEAK(tr("tweak-text", "Targetable by weapons"), Hull, targetable);
    ADD_NUM_BAR_TWEAK(tr("tweak-text", "Damage indicator:"), Hull, 0.0f, 1.5f, damage_indicator);
    ADD_LABEL("Damage types that can damage this hull");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Energy damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<Hull>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::Energy));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::Energy));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<Hull>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::Energy)));
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Kinetic damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<Hull>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::Kinetic));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::Kinetic));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<Hull>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::Kinetic)));
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "EMP damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<Hull>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::EMP));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::EMP));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<Hull>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::EMP)));
        };
    }
    addPageToGroup(ship_systems_group);
    addPageToGroup(combat_group);

    // Custom impulse command control.
    ADD_PAGE(tr("tweak-tab", "Impulse engine"), ImpulseEngine);
    new_page->description = tr("tweak-impulse", "Ship system for impulse propulsion. Controls forward/reverse max speeds and acceleration rates.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Sound:"), ImpulseEngine, sound);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Speed forward:"), ImpulseEngine, max_speed_forward);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Speed reverse:"), ImpulseEngine, max_speed_reverse);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Acceleration forward:"), ImpulseEngine, acceleration_forward);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Acceleration reverse:"), ImpulseEngine, acceleration_reverse);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Actual speed:"), ImpulseEngine, actual);
    ADD_LABEL(tr("tweak-text", "Impulse command"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Impulse speed:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSliderTweak(row, "", -1.0f, 1.0f, 0.0f,
            [this](float value)
            {
                if (auto v = entity.getComponent<ImpulseEngine>())
                    v->request = value;
            }
        );
        ui
            ->addSnapValue(-1.0f, 0.1f)
            ->addSnapValue(-0.5f, 0.1f)
            ->addSnapValue(0.0f, 0.1f)
            ->addSnapValue(0.5f, 0.1f)
            ->addSnapValue(1.0f, 0.1f);
        ui->update_func = [this, ui]() -> float
        {
            if (auto v = entity.getComponent<ImpulseEngine>())
                return v->request;

            return ui->value_entry->getText().toFloat();
        };
    }
    ADD_LABEL(tr("tweak-text", "Speed/acceleration of 1 = 0.06U/min, 20 = 1.2U/min"));
    ADD_LABEL(tr("tweak-text", "Impulse engine system"));
    ADD_SHIP_SYSTEM_TWEAK(ImpulseEngine);
    addPageToGroup(position_movement_group);

    // Custom heading command control, which is distinct from Transform rotation
    // setting.
    ADD_PAGE(tr("tweak-tab", "Maneuvering thrusters"), ManeuveringThrusters);
    new_page->description =  tr("tweak-maneuvering", "Ship system providing rotational thrusters for the ship.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Rotational speed (deg/sec):"), ManeuveringThrusters, speed);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Rotation request:"), ManeuveringThrusters, -1.0f, 1.0f, rotation_request);
    ADD_LABEL(tr("tweak-text", "Heading command"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 60.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Target heading:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiRotationDialTweak(row);
        // Convert player heading (0 = north) to/from internal rotation
        // (0 = east).
        ui->callback = [this](float player_heading)
        {
            if (auto v = entity.getComponent<ManeuveringThrusters>())
                v->target = fmodf(player_heading - 90.0f + 360.0f, 360.0f);
        };
        ui->update_func = [this, ui]() -> float
        {
            auto v = entity.getComponent<ManeuveringThrusters>();
            if (v && v->target != std::numeric_limits<float>::min())
                return fmodf(v->target + 90.0f, 360.0f);

            return ui->value_entry->getText().toFloat();
        };
    }
    ADD_LABEL(tr("tweak-text", "Maneuvering thrusters system"));
    ADD_SHIP_SYSTEM_TWEAK(ManeuveringThrusters);
    addPageToGroup(position_movement_group);

    ADD_PAGE(tr("tweak-tab", "Combat thrusters"), CombatManeuveringThrusters);
    new_page->description =  tr("tweak-combatmaneuvering", "Boost and strafe capability. Charge is consumed on use and recharges over charge_time seconds to full).\n\nIf this entity has the Coolant component, strafing generates heat in the Maneuvering thrusters system and boosting generates heat in the Impulse engine system.");
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Charge available:"), CombatManeuveringThrusters, 0.0f, 1.0f, charge);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Recharge from 0 in sec.:"), CombatManeuveringThrusters, charge_time);
    ADD_LABEL(tr("tweak-text", "Boost"));
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Boost request:"), CombatManeuveringThrusters, 0.0f, 1.0f, boost.request);
    ADD_NUM_BAR_TWEAK(tr("tweak-text", "Boost active:"), CombatManeuveringThrusters, 0.0f, 1.0f, boost.active);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Boost speed:"), CombatManeuveringThrusters, 0.0f, 1000.0f, boost.speed);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Boost max time:"), CombatManeuveringThrusters, boost.max_time);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Boost heat/sec:"), CombatManeuveringThrusters, boost.heat_per_second);
    ADD_LABEL(tr("tweak-text", "Strafe"));
    ADD_NUM_SLIDER_TWEAK_DETENT(tr("tweak-text", "Strafe request:"), CombatManeuveringThrusters, -1.0f, 1.0f, strafe.request, 0.0f, 0.1f);
    ADD_NUM_BAR_TWEAK(tr("tweak-text", "Strafe active:"), CombatManeuveringThrusters, -1.0f, 1.0f, strafe.active);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Strafe speed:"), CombatManeuveringThrusters, 0.0f, 1000.0f, strafe.speed);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Strafe max time:"), CombatManeuveringThrusters, strafe.max_time);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Strafe heat/sec:"), CombatManeuveringThrusters, strafe.heat_per_second);
    addPageToGroup(position_movement_group);

    // Add a mount selector that lists only mounts of the given type. Selector
    // entries map to the entity's matching mounts, so type-specific tweaks
    // display only for mounts of the same type.
    auto addMountSelector = [&](MountType type)
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeLabel)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-vector", "Mount"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        vector_selector = new GuiVectorTweak(row, "VECTOR_SELECTOR");
        vector_selector->update_func = [this, type]() -> size_t
        {
            if (auto v = entity.getComponent<Mounts>())
            {
                size_t count = 0;

                for (const auto& mount : v->mounts)
                    if (mount.type == type) count++;

                return count;
            }

            return 0;
        };
        vector_selector->index_map = [this, type](int selector_index) -> int
        {
            if (auto v = entity.getComponent<Mounts>())
            {
                int seen = 0;
                for (int i = 0; i < static_cast<int>(v->mounts.size()); i++)
                {
                    if (v->mounts[i].type == type)
                    {
                        if (seen == selector_index) return i;
                        seen++;
                    }
                }
            }

            return -1;
        };

        auto add = new GuiButton(row, "", tr("tweak-button", "Add"),
            [this, type, vector_selector]()
            {
                if (auto v = entity.getComponent<Mounts>())
                {
                    v->mounts.emplace_back();
                    v->mounts.back().type = type;
                    size_t count = 0;

                    for (const auto& mount : v->mounts)
                        if (mount.type == type) count++;

                    vector_selector->setSelectionIndex(static_cast<int>(count) - 1);
                }
            }
        );
        add
            ->setTextSize(20.0f)
            ->setSize(50.0f, GuiElement::GuiSizeMax);

        auto del = new GuiButton(row, "", tr("tweak-button", "Del"),
            [this, vector_selector]()
            {
                auto v = entity.getComponent<Mounts>();
                int mount_index = vector_selector->getSelectedVectorIndex();

                if (v && mount_index >= 0 && mount_index < static_cast<int>(v->mounts.size()))
                {
                    v->mounts.erase(v->mounts.begin() + mount_index);
                    vector_selector->setSelectionIndex(0);
                }
            }
        );
        del
            ->setTextSize(20.0f)
            ->setSize(50.0f, GuiElement::GuiSizeMax);
    };

    ADD_PAGE(tr("tweak-tab", "Beam system"), BeamWeaponSys);
    new_page->description =  tr("tweak-beam-system", "Ship system providing beam weapon configuration. Beam frequency affects damage against shields.\n\nEach beam weapon has a mount that defines its firing arc, the direction the arc points in, and its range, damage, and cycle time. It also optionally supports functioning as a rotating turret with a defined speed in tracking targets. If a turret arc is defined, the beam direction rotates the beam arc within the larger turret arc and direction. Beam and turret performance are affected by the Beam weapon system, and firing generates additional heat into the system.");
    addEntityTweakPreview(new_page, [this]() { return entity; }, GuiEntityTweakPreview::ShowDetails::BeamArcs);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Frequency:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSelectorTweak(row, "BEAM_FREQUENCY",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<BeamWeaponSys>()) v->setFrequency(index);
            }
        );

        for (int n = 0; n <= BeamWeaponSys::max_frequency; n++)
            ui->addEntry(frequencyToString(n), string(n));

        ui->update_func = [this]() -> int
        {
            auto v = entity.getComponent<BeamWeaponSys>();
            return v ? v->frequency : 0;
        };
    }
    ADD_ENUM_TWEAK(tr("tweak-text", "System target:"), BeamWeaponSys, system_target, -1, static_cast<int>(ShipSystem::Type::COUNT) - 1, getLocaleSystemName);

    ADD_LABEL(tr("tweak-text", "Beam mounts"));
    addMountSelector(MountType::BeamWeapon);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Mount type:"), Mounts, mounts, type, static_cast<int>(MountType::BeamWeapon), static_cast<int>(MountType::UtilityBeam), mountTypeToString);
    ADD_VECTOR_VEC3_TWEAK(tr("tweak-text", "Position:"), Mounts, mounts, position);
    ADD_VECTOR_ANGLE_SLIDER_TWEAK_GS(tr("tweak-text", "Beam arc:"), Mounts, mounts, getArc, setArc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Beam direction:"), Mounts, mounts, getDirection, setDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Range:"), Mounts, mounts, range);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Cycle time:"), Mounts, mounts, cycle_time);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Damage:"), Mounts, mounts, damage);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Energy per fire:"), Mounts, mounts, energy_per_beam_fire);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per fire:"), Mounts, mounts, heat_per_beam_fire);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color:"), Mounts, mounts, arc_color);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color fire:"), Mounts, mounts, arc_color_fire);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Damage type:"), Mounts, mounts, damage_type, static_cast<int>(DamageType::Energy), static_cast<int>(DamageType::EMP), damageTypeToString);
    ADD_VECTOR_NUM_BAR_TWEAK(tr("tweak-text", "Cooldown:"), Mounts, mounts, 0.0f, 10.0f, cooldown);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Texture:"), Mounts, mounts, texture);
    ADD_VECTOR_ANGLE_SLIDER_TWEAK(tr("tweak-text", "Turret arc:"), Mounts, mounts, turret_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Turret direction:"), Mounts, mounts, getTurretDirection, setTurretDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Turret rotation rate:"), Mounts, mounts, turret_rotation_rate);
    ADD_LABEL(tr("tweak-text", "Rotation rate of 0.1 = 6 deg./sec., 1.0 = 60 deg./sec."));

    ADD_LABEL(tr("tweak-text", "Beam weapons system"));
    ADD_SHIP_SYSTEM_TWEAK(BeamWeaponSys);
    addPageToGroup(combat_group);

    ADD_PAGE(tr("tweak-tab", "Utility beam system"), UtilityBeam);
    new_page->description = tr("tweak-utility-beam", "Ship system providing a configurable utility beam.\n\nCallback members inside custom_beam_modes can't be tweaked via this dialog.");
    addEntityTweakPreview(new_page, [this]() { return entity; }, GuiEntityTweakPreview::ShowDetails::BeamArcs);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Effect target entity:"), UtilityBeam, effect_target_entity);
    ADD_BOOL_TWEAK(tr("tweak-text", "Was active:"), UtilityBeam, was_active);
    ADD_VEC2_TWEAK(tr("tweak-text", "Target coordinates:"), UtilityBeam, utility_target_coordinates);

    ADD_LABEL(tr("tweak-text", "Utility beam mount"));
    addMountSelector(MountType::UtilityBeam);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Mount type:"), Mounts, mounts, type, static_cast<int>(MountType::BeamWeapon), static_cast<int>(MountType::UtilityBeam), mountTypeToString);
    ADD_VECTOR_VEC3_TWEAK(tr("tweak-text", "Position:"), Mounts, mounts, position);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Active:"), Mounts, mounts, active);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Is firing:"), Mounts, mounts, is_firing);
    ADD_VECTOR_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Arc:"), Mounts, mounts, getArc, setArc);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Max arc:"), Mounts, mounts, max_arc);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Fixed arc:"), Mounts, mounts, fixed_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Beam direction:"), Mounts, mounts, getDirection, setDirection);
    ADD_VECTOR_ANGLE_SLIDER_TWEAK(tr("tweak-text", "Turret arc:"), Mounts, mounts, turret_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Turret direction:"), Mounts, mounts, getTurretDirection, setTurretDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Turret rotation rate:"), Mounts, mounts, turret_rotation_rate);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Turret locked:"), Mounts, mounts, turret_locked);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Range:"), Mounts, mounts, range);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Max range:"), Mounts, mounts, max_range);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Fixed range:"), Mounts, mounts, fixed_range);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Cycle time:"), Mounts, mounts, cycle_time);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Strength:"), Mounts, mounts, strength);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Energy use per sec.:"), Mounts, mounts, energy_use_per_second);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per sec.:"), Mounts, mounts, heat_per_second);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color:"), Mounts, mounts, arc_color);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color fire:"), Mounts, mounts, arc_color_fire);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Texture:"), Mounts, mounts, texture);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Cooldown:"), Mounts, mounts, cooldown);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Custom beam mode:"), Mounts, mounts, custom_beam_mode);
    ADD_LABEL(tr("tweak-text", "Allowed crew positions"));
    for (int i = 0; i < static_cast<int>(CrewPosition::MAX); i++)
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, crewPositionToString(CrewPosition(i)),
            [this, i, vector_selector](bool value)
            {
                auto v = entity.getComponent<Mounts>();
                int mount_index = vector_selector->getSelectedVectorIndex();

                if (v && mount_index >= 0 && mount_index < static_cast<int>(v->mounts.size()))
                {
                    auto& mount = v->mounts[mount_index];
                    if (value) mount.crew_positions.add(CrewPosition(i));
                    else mount.crew_positions.remove(CrewPosition(i));
                }
            }
        );
        ui->update_func = [this, i, vector_selector]() -> bool
        {
            auto v = entity.getComponent<Mounts>();
            return v
                && vector_selector->getSelectedVectorIndex() >= 0
                && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->mounts.size())
                && v->mounts[vector_selector->getSelectedVectorIndex()].crew_positions.has(CrewPosition(i));
        };
    }
    ADD_LABEL(tr("tweak-text", "Utility beam system"));
    ADD_SHIP_SYSTEM_TWEAK(UtilityBeam);

    ADD_PAGE(tr("tweak-tab", "Missile system"), MissileTubes);
    new_page->description =  tr("tweak-missile-system", "Ship system and storage for missiles and mines. Defines current stock and maximum capacity for each type.\n\nEach missile launch tube has a mount that defines its fire direction, load time, size class, and allowed ammunition types. Performance is affected by, and firing generates heat into, the Missile weapon system.");
    addEntityTweakPreview(new_page, [this]() { return entity; }, GuiEntityTweakPreview::ShowDetails::MissileTubes);
    ADD_LABEL(tr("tweak-text", "Weapon stocks"));
    {
        auto ui = new GuiMissileTypeListTweak(new_page->tweaks);
        ui->add_row = [this](GuiContainer* owner, int mwi, const string& type_name) -> GuiElement*
        {
            auto row = new GuiElement(owner, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", type_name + ":", 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto value_max = new GuiValueMaxTweak(row);
            value_max->setDisplayPrecision(0);
            value_max->val_update_func = [this, value_max, mwi]() -> float
            {
                if (auto v = entity.getComponent<MissileTubes>())
                    return static_cast<float>(v->storage[mwi]);

                return value_max->val_input->getText().toFloat();
            };
            value_max->max_update_func = [this, value_max, mwi]() -> float
            {
                if (auto v = entity.getComponent<MissileTubes>())
                    return static_cast<float>(v->storage_max[mwi]);

                return value_max->max_input->getText().toFloat();
            };
            value_max->val_callback = [this, mwi](float value)
            {
                if (auto v = entity.getComponent<MissileTubes>())
                {
                    value = std::min(value, static_cast<float>(v->storage_max[mwi]));
                    v->storage[mwi] = static_cast<int>(value);
                }
            };
            value_max->max_callback = [this, mwi](float value)
            {
                if (auto v = entity.getComponent<MissileTubes>())
                    v->storage_max[mwi] = static_cast<int>(value);
            };

            return row;
        };
    }
    ADD_LABEL(tr("tweak-text", "Weapon tube mounts"));
    addMountSelector(MountType::MissileWeapon);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Mount type:"), Mounts, mounts, type, static_cast<int>(MountType::BeamWeapon), static_cast<int>(MountType::UtilityBeam), mountTypeToString);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Direction:"), Mounts, mounts, getDirection, setDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Load time:"), Mounts, mounts, load_time);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Size:"), Mounts, mounts, missile_size, MS_Small, MS_Large, getMissileSizeString);
    addMissileTypeAllowedTweak(new_page, vector_selector);
    ADD_VECTOR_VEC3_TWEAK(tr("tweak-text", "Position:"), Mounts, mounts, position);
    addMissileTypeLoadedTweak(new_page, vector_selector);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "State:"), Mounts, mounts, state, static_cast<int>(MountState::Empty), static_cast<int>(MountState::Firing), getMountPointStateString);
    ADD_VECTOR_NUM_BAR_TWEAK_DYNAMIC(tr("tweak-text", "Time to completion (sec.)"), Mounts, mounts, 0.0f, load_time, delay);
    ADD_VECTOR_READONLY_INT_TWEAK(tr("tweak-text", "Barrage count remaining:"), Mounts, mounts, fire_count);
    ADD_LABEL(tr("tweak-text", "Missile weapons system"));
    ADD_SHIP_SYSTEM_TWEAK(MissileTubes);
    addPageToGroup(combat_group);

    // Mounts component. This standalone page combines the mount editors used by
    // the beam, utility beam, and missile system pages so all mounts on the
    // entity can be managed here regardless of mount type. The mount type
    // determines which type-specific fields apply.
    ADD_PAGE(tr("tweak-tab", "Mounts"), Mounts);
    new_page->description = tr("tweak-mounts", "Defines beam weapon, missile weapon, and utility beam mounts on this entity.\n\nEach mount has a type that determines which fields apply. Beam weapons fire within an arc in a direction, and optionally function as rotating turrets. Missile weapons load and fire ammunition types allowed by their mask. Utility beams project effects toward targets.\n\nThe Mount type selector changes which type-specific fields are used. Callback members inside custom_beam_modes can't be tweaked via this dialog.");
    addEntityTweakPreview(new_page, [this]() { return entity; }, GuiEntityTweakPreview::ShowDetails::BeamArcs | GuiEntityTweakPreview::ShowDetails::MissileTubes);
    ADD_VECTOR(tr("tweak-vector", "Mount"), Mounts, mounts);
    ADD_LABEL(tr("tweak-text", "Common"));
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Mount type:"), Mounts, mounts, type, static_cast<int>(MountType::BeamWeapon), static_cast<int>(MountType::UtilityBeam), mountTypeToString);
    ADD_VECTOR_VEC3_TWEAK(tr("tweak-text", "Position:"), Mounts, mounts, position);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Direction:"), Mounts, mounts, getDirection, setDirection);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color:"), Mounts, mounts, arc_color);
    ADD_VECTOR_COLOR_TWEAK(tr("tweak-text", "Arc color fire:"), Mounts, mounts, arc_color_fire);
    ADD_VECTOR_ANGLE_SLIDER_TWEAK(tr("tweak-text", "Turret arc:"), Mounts, mounts, turret_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Turret direction:"), Mounts, mounts, getTurretDirection, setTurretDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Turret rotation rate:"), Mounts, mounts, turret_rotation_rate);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Cycle time:"), Mounts, mounts, cycle_time);

    // Conditions for showing or hiding type-specific mount properties based on
    // the selected mount's type.
    auto mountTypeCondition = [this, vector_selector](MountType type) -> std::function<bool()>
    {
        return [this, vector_selector, type]() -> bool
        {
            auto v = entity.getComponent<Mounts>();
            return v
                && vector_selector->getSelectedVectorIndex() >= 0
                && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->mounts.size())
                && v->mounts[vector_selector->getSelectedVectorIndex()].type == type;
        };
    };

    // Beam weapon-specific properties.
    size_t beam_begin = new_page->tweaks->getChildCount();
    ADD_LABEL(tr("tweak-text", "Beam weapon"));
    ADD_VECTOR_ANGLE_SLIDER_TWEAK_GS(tr("tweak-text", "Beam arc:"), Mounts, mounts, getArc, setArc);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Range:"), Mounts, mounts, range);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Damage:"), Mounts, mounts, damage);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Energy per fire:"), Mounts, mounts, energy_per_beam_fire);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per fire:"), Mounts, mounts, heat_per_beam_fire);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Damage type:"), Mounts, mounts, damage_type, static_cast<int>(DamageType::Energy), static_cast<int>(DamageType::EMP), damageTypeToString);
    ADD_VECTOR_NUM_BAR_TWEAK(tr("tweak-text", "Cooldown:"), Mounts, mounts, 0.0f, 10.0f, cooldown);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Texture:"), Mounts, mounts, texture);
    size_t beam_end = new_page->tweaks->getChildCount();
    new_page->conditional_tweaks.push_back({beam_begin, beam_end, mountTypeCondition(MountType::BeamWeapon)});

    // Missile weapon-specific properties.
    size_t missile_begin = new_page->tweaks->getChildCount();
    ADD_LABEL(tr("tweak-text", "Missile weapon"));
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Load time:"), Mounts, mounts, load_time);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Size:"), Mounts, mounts, missile_size, MS_Small, MS_Large, getMissileSizeString);
    addMissileTypeAllowedTweak(new_page, vector_selector);
    addMissileTypeLoadedTweak(new_page, vector_selector);
    ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "State:"), Mounts, mounts, state, static_cast<int>(MountState::Empty), static_cast<int>(MountState::Firing), getMountPointStateString);
    ADD_VECTOR_NUM_BAR_TWEAK_DYNAMIC(tr("tweak-text", "Time to completion (sec.)"), Mounts, mounts, 0.0f, load_time, delay);
    ADD_VECTOR_READONLY_INT_TWEAK(tr("tweak-text", "Barrage count remaining:"), Mounts, mounts, fire_count);
    size_t missile_end = new_page->tweaks->getChildCount();
    new_page->conditional_tweaks.push_back({missile_begin, missile_end, mountTypeCondition(MountType::MissileWeapon)});

    // Utility beam-specific properties.
    size_t utility_begin = new_page->tweaks->getChildCount();
    ADD_LABEL(tr("tweak-text", "Utility beam"));
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Active:"), Mounts, mounts, active);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Is firing:"), Mounts, mounts, is_firing);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Max arc:"), Mounts, mounts, max_arc);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Fixed arc:"), Mounts, mounts, fixed_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Beam direction:"), Mounts, mounts, getDirection, setDirection);
    ADD_VECTOR_ANGLE_SLIDER_TWEAK(tr("tweak-text", "Turret arc:"), Mounts, mounts, turret_arc);
    ADD_VECTOR_ROTATION_TWEAK_GS(tr("tweak-text", "Turret direction:"), Mounts, mounts, getTurretDirection, setTurretDirection);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Turret rotation rate:"), Mounts, mounts, turret_rotation_rate);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Turret locked:"), Mounts, mounts, turret_locked);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Max range:"), Mounts, mounts, max_range);
    ADD_VECTOR_BOOL_TWEAK(tr("tweak-text", "Fixed range:"), Mounts, mounts, fixed_range);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Strength:"), Mounts, mounts, strength);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Energy use per sec.:"), Mounts, mounts, energy_use_per_second);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per sec.:"), Mounts, mounts, heat_per_second);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Custom beam mode:"), Mounts, mounts, custom_beam_mode);
    ADD_LABEL(tr("tweak-text", "Allowed crew positions"));
    for (int i = 0; i < static_cast<int>(CrewPosition::MAX); i++)
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, crewPositionToString(CrewPosition(i)),
            [this, i, vector_selector](bool value)
            {
                auto v = entity.getComponent<Mounts>();
                int mount_index = vector_selector->getSelectedVectorIndex();

                if (v && mount_index >= 0 && mount_index < static_cast<int>(v->mounts.size()))
                {
                    auto& mount = v->mounts[mount_index];
                    if (value) mount.crew_positions.add(CrewPosition(i));
                    else mount.crew_positions.remove(CrewPosition(i));
                }
            }
        );
        ui->update_func = [this, i, vector_selector]() -> bool
        {
            auto v = entity.getComponent<Mounts>();
            return v
                && vector_selector->getSelectedVectorIndex() >= 0
                && vector_selector->getSelectedVectorIndex() < static_cast<int>(v->mounts.size())
                && v->mounts[vector_selector->getSelectedVectorIndex()].crew_positions.has(CrewPosition(i));
        };
    }
    size_t utility_end = new_page->tweaks->getChildCount();
    new_page->conditional_tweaks.push_back({utility_begin, utility_end, mountTypeCondition(MountType::UtilityBeam)});
    addPageToGroup(combat_group);

    ADD_PAGE(tr("tweak-tab", "Shields"), Shields);
    new_page->description = tr("tweak-shields", "Shield generators, including active state, frequency, calibration time, and additional energy cost beyond ship system usage while activated. Ships can have a variable number of segments with equal arcs, and ships with 2 or more segments have separate front and rear shield ship systems.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Shields activated"), Shields, active);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Sec. to recalibrate:"), Shields, calibration_time);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Frequency:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSelectorTweak(row, "SHIELD_FREQUENCY",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<Shields>()) v->frequency = index == 0 ? -1 : index - 1;
            }
        );
        ui->addEntry(tr("tweak-text", "None"), "-1");

        for (int n = 0; n <= BeamWeaponSys::max_frequency; n++)
            ui->addEntry(frequencyToString(n), string(n));

        ui->update_func = [this]() -> int
        {
            auto v = entity.getComponent<Shields>();
            return v && v->frequency >= 0 ? v->frequency + 1 : 0;
        };
    }
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy use/sec:"), Shields, energy_use_per_second);
    ADD_VECTOR(tr("tweak-vector", "Shield segments"), Shields, entries);
    ADD_VECTOR_VALUE_MAX_TWEAK(tr("tweak-text", "Level current/max:"), Shields, entries, level, max);
    ADD_LABEL(tr("tweak-text", "Front shield system"));
    ADD_SHIP_SYSTEM_TWEAK_MEMBER(Shields, front_system);
    ADD_LABEL(tr("tweak-text", "Rear shield system (2+ segments only)"));
    ADD_SHIP_SYSTEM_TWEAK_MEMBER(Shields, rear_system);
    addPageToGroup(combat_group);

    // Custom controls for warp drive tweaks.
    ADD_PAGE(tr("tweak-tab", "Warp drive"), WarpDrive);
    new_page->description = tr("tweak-warp", "Ship system for the warp propulsion drive. Maximum level sets the highest available warp factor; all other factors are integers between 0 (inactive) and this maximum. Active warp usage consumes energy and generates heat while warp is active, in addition to normal ship system energy consumption and heat generation.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Charge time:"), WarpDrive, charge_time);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Discharge time:"), WarpDrive, decharge_time);
    ADD_INT_TEXT_TWEAK(tr("tweak-text", "Maximum level:"), WarpDrive, max_level);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Speed per warp factor:"), WarpDrive, speed_per_level);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per warp factor:"), WarpDrive, heat_per_warp);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy/factor per sec.:"), WarpDrive, energy_warp_per_second);
    ADD_LABEL(tr("tweak-text", "Warp commands"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Warp factor:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSliderTweak(row, "", 0, 4, 0,
            [this](float value)
            {
                if (auto v = entity.getComponent<WarpDrive>())
                    v->request = static_cast<int>(value);
            }
        );

        for (int i = 0; i <= 4; i++)
            ui->addSnapValue(static_cast<float>(i), 0.5f);

        ui->addOverlay(0u, 20.0f);
        ui->update_func = [this, ui]() -> float
        {
            if (auto v = entity.getComponent<WarpDrive>())
                return static_cast<float>(v->request);

            return ui->value_entry->getText().toFloat();
        };
    }
    ADD_NUM_BAR_TWEAK(tr("tweak-text", "Current warp factor:"), WarpDrive, 0.0f, 4.0f, current);
    ADD_LABEL(tr("tweak-text", "Warp drive system"));
    ADD_SHIP_SYSTEM_TWEAK(WarpDrive);
    addPageToGroup(position_movement_group);

    // Custom controls for jump drive tweaks.
    ADD_PAGE(tr("tweak-tab", "Jump drive"), JumpDrive);
    new_page->description = tr("tweak-jump", "Ship system for the jump propulsion drive. Minimum and maximum distance values define the available range in the jump drive controls. Completing or aborting a jump in progress reduces jump charge and increases ship system heat.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Recharge 0 to full (sec.):"), JumpDrive, charge_time);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy per U:"), JumpDrive, energy_per_km_charge);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Heat per jump:"), JumpDrive, heat_per_jump);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Default jump period (sec.):"), JumpDrive, activation_delay);
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Distance min/max:"), JumpDrive, min_distance, max_distance);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Charge:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSliderTweak(row, "", 5000.0f, 50000.0f, 0.0f,
            [this](float value)
            {
                if (auto v = entity.getComponent<JumpDrive>())
                    v->charge = value;
            }
        );
        ui->addOverlay(0u, 20.0f);
        ui->update_func = [this, ui]() -> float
        {
            // Update slider range based on component's min/max distance
            if (auto v = entity.getComponent<JumpDrive>())
            {
                ui->slider->setRange(0.0f, v->max_distance);
                return v->charge;
            }

            return ui->value_entry->getText().toFloat();
        };
        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string text = ui->value_entry->getText();
                if (!text.empty())
                {
                    if (auto v = entity.getComponent<JumpDrive>())
                        v->charge = text.toFloat();
                }
            }
        );
    }
    ADD_LABEL(tr("tweak-text", "Jump commands"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Jump distance:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiSliderTweak(row, "", 5000.0f, 50000.0f, 0.0f,
            [this](float value)
            {
                if (auto v = entity.getComponent<JumpDrive>())
                    v->distance = value;
            }
        );
        ui->addOverlay(0u, 20.0f);
        ui->update_func = [this, ui]() -> float
        {
            // Update slider range based on component's min/max distance
            if (auto v = entity.getComponent<JumpDrive>())
            {
                ui->slider->setRange(v->min_distance, v->max_distance);
                return v->distance;
            }

            return ui->value_entry->getText().toFloat();
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Seconds to jump:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        new GuiJumpCountdownDisplay(row, entity);
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Initiate jump"), [this]()
        {
            if (auto v = entity.getComponent<JumpDrive>())
                v->delay = v->activation_delay;
        }))
            ->setTextSize(20.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        (new GuiButton(row, "", tr("tweak-button", "Abort jump"), [this]()
        {
            if (auto v = entity.getComponent<JumpDrive>()) v->delay = 0.0f;
        }))
            ->setTextSize(20.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }
    ADD_READONLY_LABEL_TWEAK(tr("tweak-text", "Delay:"), JumpDrive, delay);
    ADD_NUM_BAR_TWEAK(tr("tweak-text", "Just jumped:"), JumpDrive, 0.0f, 10.0f, just_jumped);
    ADD_LABEL(tr("tweak-text", "Jump drive system"));
    ADD_SHIP_SYSTEM_TWEAK(JumpDrive);
    addPageToGroup(position_movement_group);

    // AI Controller component removal is disabled due to unique_ptr<ShipAI>
    // destruction issues that cause compilation issues due to incomplete type.
    // Use scripts to remove AI component.
    // TODO: Surface this better in the UI.
    new_page = new GuiTweakPage(content);
    new_page->has_component = [](sp::ecs::Entity e) { return e.hasComponent<AIController>(); };
    new_page->add_component = [](sp::ecs::Entity e) { e.addComponent<AIController>(); };
    new_page->remove_component = [](sp::ecs::Entity e)
    {
        LOG(Warning, "[gmtweak] AIController component removal not supported via Tweaks dialog.");
    };
    pages.push_back(new_page);
    page_labels.push_back(tr("tweak-tab", "AI controller"));
    new_page->description = tr("tweak-ai", "Autonomous ship behavior. Set orders (attack, defend, dock, etc.), target entity, and target location for AI control.\n\nTo issue movement, attack entity, dock with entity, or defend entity orders, right-click on the target coordinates or entity while this entity is selected. To issue other orders, select it from the Orders menu at the bottom-right of the GM screen.\n\nThis component can't be removed from an entity using the tweaks menu.");

    ADD_ENUM_TWEAK(tr("tweak-text", "Orders:"), AIController, orders,
        static_cast<int>(AIOrder::Idle), static_cast<int>(AIOrder::Attack), AIController::getAIOrderString);
    ADD_VEC2_TWEAK(tr("tweak-text", "Order target location:"), AIController, order_target_location);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Order target:"), AIController, order_target);
    // ADD_TEXT_TWEAK(tr("tweak-text", "AI name:"), AIController, new_name);
    addPageToGroup(ai_pathfinding_group);

    // Orbit component overrides position/propulsion controls.
    ADD_PAGE(tr("tweak-tab", "Orbit"), Orbit);
    new_page->description = tr("tweak-orbit", "Defines simple orbital movement by this entity around another entity (orbit target) or specified coordinates (orbit coordinates) at a defined distance and period.\n\nCombine with Spin and Planet renderer to roughly simulate planetary rotation.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Orbit center target:"), Orbit, target);
    ADD_VEC2_TWEAK(tr("tweak-text", "Orbit center coordinates:"), Orbit, center);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Orbit distance:"), Orbit, distance);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Orbit period (seconds):"), Orbit, time);
    addPageToGroup(world_group);

    // Redundant with GM screen faction selector, but this allows addition/removal
    // of the component itself.
    ADD_PAGE(tr("tweak-tab", "Faction"), Faction);
    new_page->description = tr("tweak-faction", "The faction to which this entity belongs. An entity's faction determines which entities are friendly, neutral, or hostile to this entity in combat and interactions. This can also be set using the faction selector at the top left of the GM screen.");
    ADD_FACTION_SELECTOR_TWEAK(tr("tweak-text", "Faction:"), Faction, entity);
    addPageToGroup(identity_group);

    // FactionInfo defines a faction entity's presentation and relationships.
    // Open this page from the Factions button on the GM screen.
    ADD_PAGE(tr("tweak-tab", "Faction info"), FactionInfo);
    new_page->description = tr("tweak-faction-info", "Edits a faction entity's GM color, names, description, and its friendly, neutral, or hostile relationships with other factions. Factions are normally defined by scripts/factionInfo.lua and can be opened from the Factions button on the GM screen, or created with its New button.\n\nChanging the internal name does not update the Lua __faction_info lookup table created when the scenario started, and may break scenario references to the old name.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Internal name:"), FactionInfo, name);
    ADD_TEXT_TWEAK(tr("tweak-text", "Display name:"), FactionInfo, locale_name);
    ADD_COLOR_TWEAK(tr("tweak-text", "GM color:"), FactionInfo, gm_color);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Description:"), FactionInfo, description);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Reputation points:"), FactionInfo, reputation_points);
    ADD_LABEL(tr("tweak-text", "Relationships"));
    {
        auto ui = new GuiFactionRelationListTweak(new_page->tweaks);
        ui->faction_getter = [this]() { return entity; };
    }
    addPageToGroup(identity_group);

    // Spin component overrides other rotation controls.
    ADD_PAGE(tr("tweak-tab", "Spin"), Spin);
    new_page->description = tr("tweak-spin", "Makes the entity rotate continuously at the given rate in degrees per second. Useful for terrain and decorative objects, such as asteroids and debris. Combine with Planet renderer to roughly simulate planetary rotation, particularly with other entities using Orbit.\n\nShips should instead use the Manuvering thrusters component to control their own rotation.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Rotation rate (deg/sec):"), Spin, rate);
    addPageToGroup(position_movement_group);

    ADD_PAGE(tr("tweak-tab", "Life time"), LifeTime);
    new_page->description = tr("tweak-lifetime", "Defines a time-limited existence for this entity, and automatically destroys this entity when the elapsed lifetime in seconds reaches the maximum lifetime. Typically used to expire probes.\n\nBE CAREFUL WHEN ADDING THIS COMPONENT TO AN ENTITY. If added to an entity while the game is running, the countdown begins immediately. Once destroyed, the entity can't be restored.\n\nCallback member on_expire can't be tweaked via this dialog.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Maximum lifetime (seconds):"), LifeTime, maximum);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Elapsed lifetime (seconds):"), LifeTime, alive_for);
    addPageToGroup(scripting_group);

    ADD_PAGE(tr("tweak-tab", "Warp jammer"), WarpJammer);
    new_page->description = tr("tweak-warp-jammer", "Creates an area in which where warp and jump drives can't be activated. Useful for trapping or containing ships.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Jamming range:"), WarpJammer, range);
    addPageToGroup(countermeasures_group);

    // TODO: Add a custom interface to draw zones on the map.
    ADD_PAGE(tr("tweak-tab", "Zone"), Zone);
    new_page->description = tr("tweak-zone", "A named region, typically visible on radar as a colored region with a label, defined by a list of coordinates connected in order. Scripts can determine whether an entity is within a Zone's bounds. Used for mission areas, hazard zones, map regions, and special effects.\n\nA Zone can optionally change the skybox texture while within the zone, with an optional transitional border to crossfade the skybox textures.\n\nIf this entity also has a NebulaRenderer component and the Zone has at least three outline points, the Zone distributes the generated clouds across its outline instead of within the NebulaRenderer's radius. If this entity also has a RadarBlock component, the Zone's outline defines the radar obstruction shape instead of the RadarBlock's radius.");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 150.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Zone outline color:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiColorPicker(row);
        ui->update_func = [this, ui]() -> glm::u8vec4
        {
            if (auto v = entity.getComponent<Zone>()) return v->color;

            return glm::u8vec4(
                static_cast<uint8_t>(ui->r_slider->getValue()),
                static_cast<uint8_t>(ui->g_slider->getValue()),
                static_cast<uint8_t>(ui->b_slider->getValue()),
                static_cast<uint8_t>(ui->a_slider->getValue())
            );
        };
        ui->callback = [this](glm::u8vec4 val)
        {
            if (auto v = entity.getComponent<Zone>())
            {
                v->color = val;
                v->zone_dirty = true;
            }
        };

        new_page->apply_functions.push_back(
            [this, ui]()
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->color = glm::u8vec4(
                        static_cast<uint8_t>(ui->r_slider->getValue()),
                        static_cast<uint8_t>(ui->g_slider->getValue()),
                        static_cast<uint8_t>(ui->b_slider->getValue()),
                        static_cast<uint8_t>(ui->a_slider->getValue())
                    );
                    v->zone_dirty = true;
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 150.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Zone fill color:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiColorPicker(row);
        ui->update_func = [this, ui]() -> glm::u8vec4
        {
            if (auto v = entity.getComponent<Zone>()) return v->fill_color;

            return glm::u8vec4(
                static_cast<uint8_t>(ui->r_slider->getValue()),
                static_cast<uint8_t>(ui->g_slider->getValue()),
                static_cast<uint8_t>(ui->b_slider->getValue()),
                static_cast<uint8_t>(ui->a_slider->getValue())
            );
        };
        ui->callback = [this](glm::u8vec4 val) {
            if (auto v = entity.getComponent<Zone>())
            {
                v->fill_color = val;
                v->zone_dirty = true;
            }
        };
        new_page->apply_functions.push_back(
            [this, ui]()
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->fill_color = glm::u8vec4(
                        static_cast<uint8_t>(ui->r_slider->getValue()),
                        static_cast<uint8_t>(ui->g_slider->getValue()),
                        static_cast<uint8_t>(ui->b_slider->getValue()),
                        static_cast<uint8_t>(ui->a_slider->getValue())
                    );
                    v->zone_dirty = true;
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Label:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this, ui]() -> string
        {
            if (auto v = entity.getComponent<Zone>()) return v->label;

            return ui->getText();
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->label = text;
                    v->zone_dirty = true;
                }
            }
        );
        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string text = ui->getText();
                if (!text.empty())
                {
                    if (auto v = entity.getComponent<Zone>())
                    {
                        v->label = text;
                        v->zone_dirty = true;
                    }
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Label offset:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiVec2Tweak(row);
        ui->map_pick_transform = [this](glm::vec2 value) -> glm::vec2
        {
            if (auto t = entity.getComponent<sp::Transform>())
                return value - t->getPosition();

            return value;
        };
        ui->update_func = [this, ui]() -> glm::vec2
        {
            if (auto v = entity.getComponent<Zone>()) return v->label_offset;

            return glm::vec2(ui->x_input->getText().toFloat(), ui->y_input->getText().toFloat());
        };
        ui->callback = [this](glm::vec2 val)
        {
            if (auto v = entity.getComponent<Zone>())
            {
                v->label_offset = val;
                v->zone_dirty = true;
            }
        };

        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string x_text = ui->x_input->getText();
                string y_text = ui->y_input->getText();
                if (!x_text.empty() || !y_text.empty())
                {
                    if (auto v = entity.getComponent<Zone>())
                    {
                        glm::vec2 val = v->label_offset;

                        if (!x_text.empty()) val.x = x_text.toFloat();
                        if (!y_text.empty()) val.y = y_text.toFloat();

                        v->label_offset = val;
                        v->zone_dirty = true;
                    }
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Skybox:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this, ui]() -> string
        {
            if (auto v = entity.getComponent<Zone>()) return v->skybox;

            return ui->getText();
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->skybox = text;
                    v->zone_dirty = true;
                }
            }
        );

        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string text = ui->getText();
                if (!text.empty())
                {
                    if (auto v = entity.getComponent<Zone>())
                    {
                        v->skybox = text;
                        v->zone_dirty = true;
                    }
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Skybox fade distance:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this, ui]() -> string
        {
            if (auto v = entity.getComponent<Zone>())
                return string(v->skybox_fade_distance, 3);

            return ui->getText();
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->skybox_fade_distance = text.toFloat();
                    v->zone_dirty = true;
                }
            }
        );

        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string text = ui->getText();
                if (!text.empty())
                {
                    if (auto v = entity.getComponent<Zone>())
                    {
                        v->skybox_fade_distance = text.toFloat();
                        v->zone_dirty = true;
                    }
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Radius:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this, ui]() -> string
        {
            if (auto v = entity.getComponent<Zone>())
                return string(v->radius, 3);

            return ui->getText();
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<Zone>())
                {
                    v->radius = text.toFloat();
                    v->zone_dirty = true;
                }
            }
        );

        new_page->apply_functions.push_back(
            [this, ui]()
            {
                string text = ui->getText();
                if (!text.empty())
                {
                    if (auto v = entity.getComponent<Zone>())
                    {
                        v->radius = text.toFloat();
                        v->zone_dirty = true;
                    }
                }
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 150.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Outline points:\nCoordinates relative to Zone center"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiVec2VectorTweak(row);
        ui->map_pick_transform = [this](glm::vec2 value) -> glm::vec2
        {
            if (auto t = entity.getComponent<sp::Transform>())
                return value - t->getPosition();

            return value;
        };
        ui->update_func = [this]() -> std::vector<glm::vec2>
        {
            if (auto v = entity.getComponent<Zone>()) return v->outline;

            return {};
        };

        // When adding or removing points, reset Transform position to the
        // outline's centroid and make all points to relative to the new
        // Transform position. This aligns with Lua setPoints() behavior.
        ui->on_add = [this](const glm::vec2& point)
        {
            if (auto v = entity.getComponent<Zone>())
            {
                if (auto t = entity.getComponent<sp::Transform>())
                {
                    v->outline.push_back(point);
                    glm::vec2 new_center{0.0f, 0.0f};

                    for (auto& p : v->outline) new_center += p;

                    new_center /= static_cast<float>(v->outline.size());
                    t->setPosition(t->getPosition() + new_center);

                    for (auto& p : v->outline) p -= new_center;

                    v->updateTriangles();
                    v->zone_dirty = true;
                }
            }
        };
        ui->on_remove = [this](int index)
        {
            auto v = entity.getComponent<Zone>();
            if (v && index >= 0 && index < static_cast<int>(v->outline.size()))
            {
                if (auto t = entity.getComponent<sp::Transform>())
                {
                    v->outline.erase(v->outline.begin() + index);
                    if (!v->outline.empty())
                    {
                        glm::vec2 new_center{0.0f, 0.0f};

                        for (auto& p : v->outline) new_center += p;

                        new_center /= static_cast<float>(v->outline.size());
                        t->setPosition(t->getPosition() + new_center);

                        for (auto& p : v->outline) p -= new_center;
                    }
                    v->updateTriangles();
                    v->zone_dirty = true;
                }
            }
        };
    }
    addPageToGroup(world_group);

    // Database component adds entries to the science database. Designed for
    // entities that aren't selectable on the map, but can be applied to them.
    // See GuiDatabaseParentPicker for an interface to select these entities.
    ADD_PAGE(tr("tweak-tab", "Database"), Database);
    new_page->description = tr("tweak-database", "Adds a Science database entry for this entity. Defines the name, description, key-value data pairs, and image shown on the Science, Operations, and Database screens.\n\nTo modify the main entries of the Science database, which aren't selectable on the map, use the Database button on the GM screen, or its New button to create a blank entry.");
    ADD_DATABASE_PARENT_TWEAK(tr("tweak-text", "Parent entry:"), Database, parent);
    ADD_TEXT_TWEAK(tr("tweak-text", "Name:"), Database, name);
    ADD_DATABASE_KEYVALUE_TWEAK(tr("tweak-text", "Key-value pairs:"), Database, key_values);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Description:"), Database, description);
    ADD_TEXT_TWEAK(tr("tweak-text", "Image:"), Database, image);
    addPageToGroup(world_group);

    ADD_PAGE(tr("tweak-tab", "Move to"), MoveTo);
    new_page->description = tr("tweak-moveto", "Moves the entity to the target location in a straight line at a fixed rate of speed. Used by default for probes instead of propulsion, and doesn't apply AI avoidance behaviors.\n\nFor AI-controlled entities, generally use propulsion components such as Impulse engine and Maneuvering thrusters instead of Move to, then apply movement orders by selecting this entity and right-clicking on the map.\n\nTo effect orbital movement around a point or another entity, use the Orbit component.\n\nCallback member on_arrival can't be tweaked via this dialog.");
    ADD_NUM_SLIDER_TWEAK_SCALED(tr("tweak-text", "Speed (U/sec):"), MoveTo, 0.0f, 50000.0f, speed, 0.001f, 3);
    ADD_VEC2_TWEAK(tr("tweak-text", "Target position:"), MoveTo, target);
    addPageToGroup(position_movement_group);

    ADD_PAGE(tr("tweak-tab", "Avoid object"), AvoidObject);
    new_page->description = tr("tweak-avoid-object", "Marks this entity as an obstacle for AI pathfinding. AI-controlled entities will route this entity at the given avoidance range.");
    ADD_NUM_SLIDER_TWEAK_GS_SCALED(tr("tweak-text", "Avoidance range (U):"), AvoidObject, 0.0f, 50000.0f, getRange, setRange, 0.001f, 3);
    addPageToGroup(ai_pathfinding_group);

    ADD_PAGE(tr("tweak-tab", "Delayed avoid object"), DelayedAvoidObject);
    new_page->description = tr("tweak-delayed-avoid-object", "Marks this entity as an obstacle for AI pathfinding after an activation delay period. AI-controlled entities pass through this area until the activation delay countdown expires, then avoid it using the given range.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Activation delay (seconds):"), DelayedAvoidObject, delay);
    ADD_NUM_SLIDER_TWEAK_GS_SCALED(tr("tweak-text", "Avoidance range (U):"), DelayedAvoidObject, 0.0f, 50000.0f, getRange, setRange, 0.001f, 3);
    addPageToGroup(ai_pathfinding_group);

    ADD_PAGE(tr("tweak-tab", "Target"), Target);
    new_page->description = tr("tweak-target", "The entity targeted by this entity's weapons (beam/missile) or AI orders.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Target entity:"), Target, entity);
    addPageToGroup(combat_group);

    /* Sfx component, plays a sound effect once
       Unclear how to get this to work, since the sound plays immediately after
       being added and toggling the played property doesn't seem to replay it.
    ADD_PAGE(tr("tweak-tab", "Sound effect"), Sfx);
    ADD_TEXT_TWEAK(tr("tweak-text", "Sound file:"), Sfx, sound);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Volume:"), Sfx, volume);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Pitch:"), Sfx, pitch);
    ADD_BOOL_TWEAK(tr("tweak-text", "Played"), Sfx, played);
    addPageToGroup(world_group);
    */

    ADD_PAGE(tr("tweak-tab", "Internal rooms"), InternalRooms);
    new_page->description = tr("tweak-missile-internalrooms", "Defines the ship's interior room layout, assigned ship systems for repair, and door positions. Coordinates are from the top-left, and rooms are sized from the top-left point of the room, where 1 unit = the size of 1 repair crew.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Auto repair"), InternalRooms, auto_repair_enabled);
    ADD_ROOM_VECTOR_TWEAK(tr("tweak-text", "Rooms:"), InternalRooms, rooms);
    ADD_DOOR_VECTOR_TWEAK(tr("tweak-text", "Doors:"), InternalRooms, doors);
    addPageToGroup(ship_systems_group);

    ADD_PAGE(tr("tweak-tab", "Internal repair crew"), InternalRepairCrew);
    new_page->description = tr("tweak-internalrepaircrew", "Sets the repair and unhack rates for interior repair crew. Affects how quickly damage is repaired per second when a repair crew is in an Internal room for that system.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Damage repaired/sec:"), InternalRepairCrew, repair_per_second);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Hacking undone/sec:"), InternalRepairCrew, unhack_per_second);
    addPageToGroup(ship_systems_group);

    /* TODO: InternalCrew component disabled. Adding it via GM Tweaks destroys the entity.
       Needs a different approach before re-enabling.

    ADD_PAGE(tr("tweak-tab", "Internal crew"), InternalCrew);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Ship:"), InternalCrew, ship);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Move speed:"), InternalCrew, move_speed);
    ADD_VEC2_TWEAK(tr("tweak-text", "Position:"), InternalCrew, position);
    ADD_IVEC2_TWEAK(tr("tweak-text", "Target position:"), InternalCrew, target_position);
    */

    ADD_PAGE(tr("tweak-tab", "Pickup"), PickupCallback);
    new_page->description = tr("tweak-pickup", "If present, this component makes this entity collectible by other entities. Upon collision, this component grants energy, missiles, or other resources to the colliding entity, then immediately destroys itself. Can be set to be picked up only by player ships.\n\nCallback member callback can't be tweaked via this dialog.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Only players can pick up this entity"), PickupCallback, player);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Give energy:"), PickupCallback, give_energy);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Give probe:"), PickupCallback, give_probe);
    {
        auto ui = new GuiMissileTypeListTweak(new_page->tweaks);
        ui->add_row = [this](GuiContainer* owner, int mwi, const string& type_name) -> GuiElement*
        {
            auto row = new GuiElement(owner, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", tr("tweak-text", "Give {type}:").replace("{type}", type_name), 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto entry = new GuiTextTweak(row);
            entry->update_func = [this, mwi]() -> string
            {
                if (auto v = entity.getComponent<PickupCallback>())
                    return string(static_cast<float>(v->give_missile[mwi]));

                return "";
            };
            entry->callback([this, mwi](string text)
            {
                if (auto v = entity.getComponent<PickupCallback>())
                    v->give_missile[mwi] = text.toInt();
            });

            return row;
        };
    }
    addPageToGroup(scripting_group);

    ADD_PAGE(tr("tweak-tab", "Collision callback"), CollisionCallback);
    new_page->description = tr("tweak-collision-callback", "Triggers a Lua script callback when another entity touches this one. Callback must be set through Lua scripting. Optionally restricted to player-ship collisions only.\n\nCallback member callback can't be tweaked via this dialog.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Execute only if players collide"), CollisionCallback, player);
    addPageToGroup(scripting_group);

    ADD_PAGE(tr("tweak-tab", "Docking bay"), DockingBay);
    new_page->description = tr("tweak-docking-bay", "Allows Docking port entities of a dock class that matches one of its lists to dock with this entity. Configures dock classes and services (energy transfer, repair, shields, probe restocking, AI ship missile restocking). Docking occurs upon collision while the Docking port entity is in a docking state.\n\nIf the Docking port entity's dock class is in the External dock classes list, the Docking port entity becomes attached to this entity at the offset and moves with this entity. If this entity is destroyed, externally docked entities persist.\n\nIf the dock class is in the Internal list, the Docking port entity loses its Transform and player views change to track this entity. Once undocked, this entity respaws at this entity's position relative to the docking offset. If this entity is destroyed, any internally docked entities are also destroyed.");
    ADD_STRING_SET_TWEAK(tr("tweak-text", "External dock classes:"), DockingBay, external_dock_classes);
    ADD_STRING_SET_TWEAK(tr("tweak-text", "Internal dock classes:"), DockingBay, internal_dock_classes);
    ADD_LABEL(tr("tweak-text", "Docking bay services (overrides berths if defined)"));
    // DockingBay flags, custom toggle tweaks for bitwise field.
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Share energy with docked entity"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DockingBay>())
                {
                    if (value) v->flags |= DockingBay::ShareEnergy;
                    else v->flags &= ~DockingBay::ShareEnergy;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DockingBay>();
            return v && (v->flags & DockingBay::ShareEnergy);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Repair docked entity's hull"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DockingBay>())
                {
                    if (value) v->flags |= DockingBay::Repair;
                    else v->flags &= ~DockingBay::Repair;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DockingBay>();
            return v && (v->flags & DockingBay::Repair);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Charge docked entity's shields"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DockingBay>())
                {
                    if (value) v->flags |= DockingBay::ChargeShield;
                    else v->flags &= ~DockingBay::ChargeShield;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DockingBay>();
            return v && (v->flags & DockingBay::ChargeShield);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Restock docked entity's probes"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DockingBay>())
                {
                    if (value) v->flags |= DockingBay::RestockProbes;
                    else v->flags &= ~DockingBay::RestockProbes;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DockingBay>();
            return v && (v->flags & DockingBay::RestockProbes);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");
        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Restock docked AI-controlled entity's missiles"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DockingBay>())
                {
                    if (value) v->flags |= DockingBay::RestockMissiles;
                    else v->flags &= ~DockingBay::RestockMissiles;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DockingBay>();
            return v && (v->flags & DockingBay::RestockMissiles);
        };
    }
    ADD_LABEL("Berths");
    {
        auto ui = new GuiBerthVectorTweak(new_page->tweaks);
        ui->update_func = [this]() -> std::vector<DockingBay::Berth>
        {
            if (auto v = entity.getComponent<DockingBay>()) return v->berths;
            return {};
        };
        ui->on_update = [this](int index, const DockingBay::Berth& b)
        {
            auto v = entity.getComponent<DockingBay>();
            if (v && index >= 0 && index < static_cast<int>(v->berths.size()))
            {
                v->berths[index].type = b.type;
                v->berths[index].move_time = b.move_time;
                v->berths[index].transfer_rate = b.transfer_rate;
            }
        };
        ui->on_remove = [this](int index)
        {
            auto v = entity.getComponent<DockingBay>();
            if (v && index >= 0 && index < static_cast<int>(v->berths.size()))
                v->berths.erase(v->berths.begin() + index);
        };
    }
    addPageToGroup(comms_docking_group);

    ADD_PAGE(tr("tweak-tab", "Docking port"), DockingPort);
    new_page->description = tr("tweak-docking-port", "Allows this entity to dock with an entity that possesses a Docking bay component. This entity's Docking class and subclass strings must match the Docking bay entity's to enable docking.\n\nTracks docking state, target, and positional offset of its docking position, and allows toggling and configuration of optional missile auto-reloading while docked.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Dock class:"), DockingPort, dock_class);
    ADD_TEXT_TWEAK(tr("tweak-text", "Dock subclass:"), DockingPort, dock_subclass);
    ADD_ENUM_TWEAK(tr("tweak-text", "Docking state:"), DockingPort, state,
        static_cast<int>(DockingPort::State::NotDocking),
        static_cast<int>(DockingPort::State::Docked), getDockingStateString);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Dock target:"), DockingPort, target);
    ADD_VEC2_TWEAK(tr("tweak-text", "Docked offset:"), DockingPort, docked_offset);
    ADD_BOOL_TWEAK(tr("tweak-text", "Auto-reload missiles"), DockingPort, auto_reload_missiles);
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Reload timer:"), DockingPort, auto_reload_missile_delay, auto_reload_missile_time);
    addPageToGroup(comms_docking_group);

    ADD_PAGE(tr("tweak-tab", "Player controller"), PlayerControl);
    new_page->description = tr("tweak-player-controller", "If present, this component enables player control of this entity. Entities with this component are selectable on the ship selection screen. Sets available crew positions, control code, main screen display, and alert level.");
    ADD_UPPER_TEXT_TWEAK(tr("tweak-text", "Control code:"), PlayerControl, control_code);
    ADD_ENUM_TWEAK(tr("tweak-text", "Main screen:"), PlayerControl, main_screen_setting, 0, 7, mainScreenSettingToLocaleString);
    ADD_BOOL_TWEAK(tr("tweak-text", "First person (Bridge) view"), PlayerControl, main_screen_first_person);
    ADD_ENUM_TWEAK(tr("tweak-text", "Main screen overlay:"), PlayerControl, main_screen_overlay, 0, 1, mainScreenOverlayToLocaleString);
    ADD_ENUM_TWEAK(tr("tweak-text", "Alert level:"), PlayerControl, alert_level, 0, 2, alertLevelToLocaleString);
    ADD_LABEL(tr("tweak-text", "Allowed crew positions"));
    for (int i = 0; i < static_cast<int>(CrewPosition::MAX); i++)
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, crewPositionToString(CrewPosition(i)),
            [this, i](bool value)
            {
                if (auto v = entity.getComponent<PlayerControl>())
                {
                    if (value) v->allowed_positions.add(CrewPosition(i));
                    else v->allowed_positions.remove(CrewPosition(i));
                }
            }
        );
        ui->update_func = [this, i]() -> bool
        {
            auto v = entity.getComponent<PlayerControl>();
            return v && v->allowed_positions.has(CrewPosition(i));
        };
    }
    addPageToGroup(player_group);

    ADD_PAGE(tr("tweak-tab", "Reactor"), Reactor);
    new_page->description = tr("tweak-reactor", "Ship system that generates and stores energy. Sets energy capacity and current energy level. Reactor system health affects power output, and sufficiently negative health destroys the ship if Explode on overload is set. If this component is absent, ship systems on this ship don't require energy.");
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Energy:"), Reactor, energy, max_energy);
    ADD_BOOL_TWEAK(tr("tweak-text", "Explodes when fully overloaded"), Reactor, overload_explode);
    ADD_LABEL(tr("tweak-text", "Reactor system"));
    ADD_SHIP_SYSTEM_TWEAK(Reactor);
    addPageToGroup(ship_systems_group);

    ADD_PAGE(tr("tweak-tab", "Radar range"), LongRangeRadar);
    new_page->description = tr("tweak-radar", "Enables radar on player screens. Short-range radar is used on Helms, Weapons and Tactical screens to see or target nearby contacts, long-range radar on Science and Operations screens for identifying or scanning distant contacts.\n\nIf this entity has the Allow radar link or Share short-range radar components, the short-range radar range determines what it shares in Probe view and Relay/Stragetic Map, respectively.\n\nIf this entity has the AI controller component, the long-range radar range determines the range at which it detects other entities.\n\nFor the scanning minigame component that relies on radar, see Scanner. For the weapons targeting component, see Target.");
    ADD_NUM_SLIDER_TWEAK_SCALED(tr("tweak-text", "Short-range radar range (U):"), LongRangeRadar, 0.0f, 50000.0f, short_range, 0.001f, 3);
    ADD_NUM_SLIDER_TWEAK_SCALED(tr("tweak-text", "Long-range radar range (U):"), LongRangeRadar, 0.0f, 100000.0f, long_range, 0.001f, 3);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Scanner"), ScienceScanner);
    new_page->description = tr("tweak-scanner", "Science scanner for detailed entity analysis. Sets the delay and max delay required for a player to complete a scan when not using the scanning minigame.");
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Scan delay:"), ScienceScanner, delay, max_scanning_delay);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Target:"), ScienceScanner, target);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Source:"), ScienceScanner, source);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Comms receiver"), CommsReceiver);
    // TODO: Better documentation of CommsReceiver vs. CommsTransmitter
    new_page->description = tr("tweak-comms-receiver", "Allows this entity to communicate with other ships and stations.\n\nCallback member callback can't be tweaked via this dialog.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Script:"), CommsReceiver, script);
    addPageToGroup(comms_docking_group);

    ADD_PAGE(tr("tweak-tab", "Comms transmitter"), CommsTransmitter);
    // TODO: Better documentation of CommsReceiver vs. CommsTransmitter
    new_page->description = tr("tweak-comms-transmitter", "Allows this entity to communicate with other ships and stations.\n\nCallback members inside script_replies can't be tweaked via this dialog.");
    ADD_ENUM_TWEAK(tr("tweak-text", "State:"), CommsTransmitter, state, static_cast<int>(CommsTransmitter::State::Inactive), static_cast<int>(CommsTransmitter::State::ChannelClosed), getCommsTransmitterStateString);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Open delay:"), CommsTransmitter, open_delay);
    ADD_TEXT_TWEAK(tr("tweak-text", "Target name:"), CommsTransmitter, target_name);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Incoming message:"), CommsTransmitter, incomming_message);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Target:"), CommsTransmitter, target);
    addPageToGroup(comms_docking_group);

    ADD_PAGE(tr("tweak-tab", "Scan probe launcher"), ScanProbeLauncher);
    new_page->description = tr("tweak-scan-probe-launcher", "If present, this component allows this ship to launch sensor probes. Defines current and max probe stocks, and the recharge and charge time controlling restocking speed when docked.\n\nCallback member on_launch can't be tweaked via this dialog.");
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Probes:"), ScanProbeLauncher, stock, max);
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Restocking sec/probe:"), ScanProbeLauncher, recharge, charge_time);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Radar link"), RadarLink);
    new_page->description = tr("tweak-radar-link", "Determines whether this entity is capable of receiving a radar link from another entity, such as a probe, that has the Allow radar link component.\n\nCallback members on_link and on_unlink can't be tweaked via this dialog.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Linked entity:"), RadarLink, linked_entity);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Allow radar link"), AllowRadarLink);
    new_page->description = tr("tweak-radar-link", "Marks this entity as a radar-linked probe. Its owner entity can link the probe's radar to Probe Views on the Science and Operations crew screens.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Owner:"), AllowRadarLink, owner);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Share short-range radar"), ShareShortRangeRadar);
    new_page->description = tr("tweak-share-radar", "Shares this entity's short-range radar sensor data with friendly entities, as viewed on the Relay and Strategic Map screens. Ships and probes should typically have this component.");
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Hacking"), HackingDevice);
    new_page->description = tr("tweak-hacking", "If present, this component enables hacking minigames against neutral and hostile targets selected on the Relay player screen. The effectiveness defines how much a successful hacking attempt degrades the target ship system.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Effectiveness:"), HackingDevice, effectiveness);
    addPageToGroup(combat_group);

    ADD_PAGE(tr("tweak-tab", "Hacking target"), HackingTarget);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Difficulty:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, 30.0f);

        auto ui = new GuiSelectorTweak(row, "",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<HackingTarget>())
                    v->difficulty = index - 1;
            }
        );
        ui->addEntry(tr("hacking", "Global default"), "");
        ui->addEntry(tr("hacking", "Simple"), "");
        ui->addEntry(tr("hacking", "Normal"), "");
        ui->addEntry(tr("hacking", "Difficult"), "");
        ui->addEntry(tr("hacking", "Fiendish"), "");
        ui->update_func = [this]() -> int
        {
            if (auto v = entity.getComponent<HackingTarget>())
                return v->difficulty + 1;

            return 0;
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Game:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, 30.0f);

        auto ui = new GuiSelectorTweak(row, "",
            [this](int index, string value)
            {
                if (auto v = entity.getComponent<HackingTarget>())
                    v->games = index - 1;
            }
        );
        ui->addEntry(tr("hacking", "Global default"), "");
        ui->addEntry(tr("hacking", "Mine"), "");
        ui->addEntry(tr("hacking", "Lights"), "");
        ui->addEntry(tr("hacking", "All"), "");
        ui->update_func = [this]() -> int
        {
            if (auto v = entity.getComponent<HackingTarget>())
                return v->games + 1;

            return 0;
        };
    }

    ADD_PAGE(tr("tweak-tab", "Camera"), CinematicCamera);
    ADD_TEXT_TWEAK(tr("tweak-text", "Name:"), CinematicCamera, name);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Pitch:"), CinematicCamera, -90.0f, 90.0f, pitch);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Roll:"), CinematicCamera, -180.0f, 180.0f, roll);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Z position:"), CinematicCamera, -1000.0f, 1000.0f, z_position);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Field of view:"), CinematicCamera, 30.0f, 140.0f, field_of_view);

    ADD_PAGE(tr("tweak-tab", "Self-destruct"), SelfDestruct);
    new_page->description = tr("tweak-self-destruct", "If present, this component enables the self-destruct function on player screens. When present, activated, and confirmed by players, this starts a countdown in seconds and then triggers an explosion with the defined blast damage and radius.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Active"), SelfDestruct, active);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Countdown:"), SelfDestruct, countdown);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Blast radius:"), SelfDestruct, size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Blast damage:"), SelfDestruct, damage);
    {
        auto add_selfdestruct_code = [this, &new_page](const string& label, int index)
        {
            auto row = new GuiElement(new_page->tweaks, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", label, 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto ui = new GuiTextTweak(row);
            ui->update_func = [this, ui, index]() -> string
            {
                if (auto v = entity.getComponent<SelfDestruct>())
                    return string(static_cast<float>(v->code[index]), 0);

                return ui->getText();
            };
            ui->callback(
                [this, index](string text)
                {
                    if (auto v = entity.getComponent<SelfDestruct>())
                        v->code[index] = text.toInt();
                }
            );
            new_page->apply_functions.push_back(
                [this, ui, index]()
                {
                    string text = ui->getText();
                    if (!text.empty())
                    {
                        if (auto v = entity.getComponent<SelfDestruct>())
                            v->code[index] = text.toInt();
                    }
                }
            );
        };

        auto add_selfdestruct_bool = [this, &new_page](const string& label, int index)
        {
            auto row = new GuiElement(new_page->tweaks, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            auto ui = new GuiToggleTweak(row, label,
                [this, index](bool value)
                {
                    if (auto v = entity.getComponent<SelfDestruct>())
                        v->confirmed[index] = value;
                }
            );
            ui->update_func = [this, ui, index]() -> bool
            {
                if (auto v = entity.getComponent<SelfDestruct>())
                    return v->confirmed[index];

                return ui->getValue();
            };

            new_page->apply_functions.push_back(
                [this, ui, index]()
                {
                    if (auto v = entity.getComponent<SelfDestruct>())
                        v->confirmed[index] = ui->getValue();
                }
            );
        };

        auto add_selfdestruct_crew = [this, &new_page](const string& label, int index, bool entry)
        {
            auto row = new GuiElement(new_page->tweaks, "");
            row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(row, "", label, 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto ui = new GuiSelectorTweak(row, "ENUM_SELECTOR",
                [this, index, entry](int selection_index, string value)
                {
                    if (auto v = entity.getComponent<SelfDestruct>())
                    {
                        if (entry)
                            v->entry_position[index] = static_cast<CrewPosition>(selection_index);
                        else
                            v->show_position[index] = static_cast<CrewPosition>(selection_index);
                    }
                }
            );

            for (int enum_value = 0; enum_value < static_cast<int>(CrewPosition::MAX); enum_value++)
            {
                ui->addEntry(
                    crewPositionToString(static_cast<CrewPosition>(enum_value)),
                    string(enum_value)
                );
            }

            ui->update_func = [this, ui, index, entry]() -> int
            {
                if (auto v = entity.getComponent<SelfDestruct>())
                {
                    return static_cast<int>(
                        entry
                            ? v->entry_position[index]
                            : v->show_position[index]
                    );
                }

                return ui->getSelectionIndex();
            };

            new_page->apply_functions.push_back(
                [this, ui, index, entry]()
                {
                    int idx = ui->getSelectionIndex();
                    if (idx >= 0)
                    {
                        if (auto v = entity.getComponent<SelfDestruct>())
                        {
                            if (entry)
                                v->entry_position[index] = static_cast<CrewPosition>(idx);
                            else
                                v->show_position[index] = static_cast<CrewPosition>(idx);
                        }
                    }
                }
            );
        };

        for (int i = 0; i < SelfDestruct::max_codes; i++)
        {
            const string index = string(i + 1);

            add_selfdestruct_code(
                tr("tweak-text", "Code {index}:").format({
                    {"index", index}
                }),
                i
            );
            add_selfdestruct_bool(
                tr("tweak-text", "Confirmed {index}:").format({
                    {"index", index}
                }),
                i
            );
            add_selfdestruct_crew(
                tr("tweak-text", "Entry position {index}:").format({
                    {"index", index}
                }),
                i,
                true
            );
            add_selfdestruct_crew(
                tr("tweak-text", "Show position {index}:").format({
                    {"index", index}
                }),
                i,
                false
            );
        }
    }
    addPageToGroup(countermeasures_group);

    ADD_PAGE(tr("tweak-tab", "Radar block"), RadarBlock);
    new_page->description = tr("tweak-radar-block", "If present, this component causes this entity to block radar sensor signals around, and optionally also behind, it over the given radius. If this entity also has a Zone component with a defined outline of at least three points, the Zone's outline defines the obstruction shape instead of the radius.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Casts obstruction shadow"), RadarBlock, behind);
    ADD_NUM_SLIDER_TWEAK_SCALED(tr("tweak-text", "Radius (U):"), RadarBlock, 0.0f, 50000.0f, range, 0.001f, 3);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Never radar blocked"), NeverRadarBlocked);
    new_page->description = tr("tweak-never-radar-blocked", "If present, this entity is never obstructed on the long-range radar by entities with the Radar block component, such as nebulae.");
    ADD_LABEL(tr("tweak-text", "An entity with this component can't be blocked by radar obstructions"));
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Gravity"), Gravity);
    new_page->description = tr("tweak-gravity", "Defines this entity's gravitational attraction, which pulls nearby entities toward this one. Can optionally deal damage like a black hole.\n\nWhen Spiral force is enabled, entities are pulled into orbit around the center with a strong tangential force and a weak inward pull instead of directly toward the center.\n\nThe on_singularity callback fires when an entity reaches the center of the gravity well and can be defined through Lua scripting. The deprecated wormhole_target and on_teleportation fields are no longer used by the engine; use a Teleporter component instead.");
    ADD_NUM_SLIDER_TWEAK_SCALED(tr("tweak-text", "Radius (U):"), Gravity, 0.0f, 50000.0f, range, 0.001f, 3);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Attraction force:"), Gravity, force);
    ADD_BOOL_TWEAK(tr("tweak-text", "Damages affected hulls within radius"), Gravity, damage);
    ADD_BOOL_TWEAK(tr("tweak-text", "Spiral force (orbit)"), Gravity, spiral);
    addPageToGroup(world_group);

    ADD_PAGE(tr("tweak-tab", "Teleporter"), Teleporter);
    new_page->description = tr("tweak-teleporter", "Defines a destination and callback for teleporting entities. The on_teleportation callback receives the target coordinates, whether the teleporter is single-use, and the entity to teleport, and is responsible for moving or otherwise handling that entity. The callback can't be tweaked via this dialog.\n\nIf this entity also has a Zone component, the callback fires when an entity enters the zone. Otherwise, if Teleport on collision is enabled, this entity must have a Physics component. If Single use is enabled, this component is removed after the callback runs.");
    ADD_VEC2_TWEAK(tr("tweak-text", "Target coordinates:"), Teleporter, target_coordinates);
    ADD_BOOL_TWEAK(tr("tweak-text", "Teleport on Physics/Zone collision"), Teleporter, teleport_on_collision);

    ADD_PAGE(tr("tweak-tab", "Radar trace"), RadarTrace);
    new_page->description = tr("tweak-radar-trace", "Controls how this entity appears on radar. Defines its icon, display size, color (if not set by faction), and visibility flags.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Icon:"), RadarTrace, icon);
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Size (min/max):"), RadarTrace, min_size, max_size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Radius:"), RadarTrace, radius);
    ADD_COLOR_TWEAK(tr("tweak-text", "Color:"), RadarTrace, color);
    ADD_LABEL(tr("tweak-text", "Flags"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Align rotation with transform facing"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<RadarTrace>())
                {
                    if (value) v->flags |= RadarTrace::Rotate;
                    else v->flags &= ~RadarTrace::Rotate;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<RadarTrace>();
            return v && (v->flags & RadarTrace::Rotate);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Color by faction"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<RadarTrace>())
                {
                    if (value) v->flags |= RadarTrace::ColorByFaction;
                    else v->flags &= ~RadarTrace::ColorByFaction;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<RadarTrace>();
            return v && (v->flags & RadarTrace::ColorByFaction);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Render as arrow if not scanned"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<RadarTrace>())
                {
                    if (value) v->flags |= RadarTrace::ArrowIfNotScanned;
                    else v->flags &= ~RadarTrace::ArrowIfNotScanned;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<RadarTrace>();
            return v && (v->flags & RadarTrace::ArrowIfNotScanned);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Use additive blending"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<RadarTrace>())
                {
                    if (value) v->flags |= RadarTrace::BlendAdd;
                    else v->flags &= ~RadarTrace::BlendAdd;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<RadarTrace>();
            return v && (v->flags & RadarTrace::BlendAdd);
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");
        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Render on long-range radar"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<RadarTrace>())
                {
                    if (value) v->flags |= RadarTrace::LongRange;
                    else v->flags &= ~RadarTrace::LongRange;
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<RadarTrace>();
            return v && (v->flags & RadarTrace::LongRange);
        };
    }
    addPageToGroup(identity_group);

    ADD_PAGE(tr("tweak-tab", "Raw radar signature"), RawRadarSignatureInfo);
    new_page->description = tr("tweak-raw-radar-signature", "Permanent radar signature values (gravitational, electrical, thermal) that modify the sensor bands on the Target Analysis creen and Science and Operations radars.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Gravitational:"), RawRadarSignatureInfo, gravitational);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Electrical:"), RawRadarSignatureInfo, electrical);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Thermal:"), RawRadarSignatureInfo, thermal);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Dynamic radar signature"), DynamicRadarSignatureInfo);
    new_page->description = tr("tweak-dynamic-radar-signature", "Live radar signature values updated by the game engine during play, reflecting current ship state. For modifiable base values, see the Raw radar signature component.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Gravitational:"), DynamicRadarSignatureInfo, gravitational);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Electrical:"), DynamicRadarSignatureInfo, electrical);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Thermal:"), DynamicRadarSignatureInfo, thermal);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Missile flight"), MissileFlight);
    new_page->description = tr("tweak-missile-flight", "Parameters relevant if this entity is a missile in flight. Defines maximum travel speed and flight timeout before self-destruction.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Speed:"), MissileFlight, speed);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Timeout:"), MissileFlight, timeout);
    addPageToGroup(projectiles_group);

    ADD_PAGE(tr("tweak-tab", "Missile homing"), MissileHoming);
    new_page->description = tr("tweak-missile-homing", "Defines this entity's homing guidance system, turn rate for tracking, acquisition range, and the current tracked target entity. Most relevant if this entity is a missile.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Turn rate:"), MissileHoming, turn_rate);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Range:"), MissileHoming, range);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Target:"), MissileHoming, target);
    addPageToGroup(projectiles_group);

    ADD_PAGE(tr("tweak-tab", "Explode on touch"), ExplodeOnTouch);
    new_page->description = tr("tweak-explode-on-touch", "Explodes upon collision with another entity. Defines center/edge damage falloff, blast radius, owner, damage type, and explosion sound.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Damage at center:"), ExplodeOnTouch, damage_at_center);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Damage at edge:"), ExplodeOnTouch, damage_at_edge);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Blast range:"), ExplodeOnTouch, blast_range);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Owner:"), ExplodeOnTouch, owner);
    ADD_ENUM_TWEAK(tr("tweak-text", "Damage type:"), ExplodeOnTouch, damage_type,
        static_cast<int>(DamageType::Energy), static_cast<int>(DamageType::EMP), damageTypeToString);
    ADD_TEXT_TWEAK(tr("tweak-text", "Explosion SFX:"), ExplodeOnTouch, explosion_sfx);
    addPageToGroup(projectiles_group);

    ADD_PAGE(tr("tweak-tab", "Explode on timeout"), ExplodeOnTimeout);
    new_page->description = tr("tweak-explode-on-timeout", "Marker component for missiles or other weapons that detonate when their Missile flight component flight timer expires.");
    addPageToGroup(projectiles_group);

    ADD_PAGE(tr("tweak-tab", "Delayed explode on touch"), DelayedExplodeOnTouch);
    new_page->description = tr("tweak-delayed-explode-on-touch", "Contact detonation with an arming period. Doesn't trigger until the trigger holdoff delay expires after first contact.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Damage at center:"), DelayedExplodeOnTouch, damage_at_center);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Damage at edge:"), DelayedExplodeOnTouch, damage_at_edge);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Blast range:"), DelayedExplodeOnTouch, blast_range);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Owner:"), DelayedExplodeOnTouch, owner);
    ADD_ENUM_TWEAK(tr("tweak-text", "Damage type:"), DelayedExplodeOnTouch, damage_type,
        static_cast<int>(DamageType::Energy), static_cast<int>(DamageType::EMP), damageTypeToString);
    ADD_TEXT_TWEAK(tr("tweak-text", "Explosion SFX:"), DelayedExplodeOnTouch, explosion_sfx);
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Holdoff/delay:"), DelayedExplodeOnTouch, trigger_holdoff_delay, delay);
    ADD_BOOL_TWEAK(tr("tweak-text", "Triggered"), DelayedExplodeOnTouch, triggered);
    addPageToGroup(projectiles_group);

    ADD_PAGE(tr("tweak-tab", "Particle emitter"), ConstantParticleEmitter);
    new_page->description = tr("tweak-constant-particle", "Defines a continuous particle effect that this entity emits. The color shifts from start to end colors linearly across each particle's lifetime. When Face camera is enabled, particles face the camera position; when disabled, they align with the camera forward vector.");
    ADD_VALUE_MAX_TWEAK(tr("tweak-text", "Delay/Interval:"), ConstantParticleEmitter, delay, interval);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Travel random range:"), ConstantParticleEmitter, travel_random_range);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Start size:"), ConstantParticleEmitter, start_size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "End size:"), ConstantParticleEmitter, end_size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Lifetime:"), ConstantParticleEmitter, life_time);
    ADD_VEC3_COLOR_TWEAK(tr("tweak-text", "Start color:"), ConstantParticleEmitter, start_color);
    ADD_VEC3_COLOR_TWEAK(tr("tweak-text", "End color:"), ConstantParticleEmitter, end_color);
    ADD_BOOL_TWEAK(tr("tweak-text", "Face camera"), ConstantParticleEmitter, face_camera);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Mesh render"), MeshRenderComponent);
    new_page->description = tr("tweak-mesh-render", "3D mesh rendering. Defines the model file, its scale, and its offset, and also its texture and texture maps. Mesh and texture paths are relative to the resources directory.");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Mesh:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return v->mesh.name;

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->mesh.name = text;
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Texture:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return v->texture.name;

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->texture.name = text;
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Specular texture:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return v->specular_texture.name;

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->specular_texture.name = text;
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Illumination texture:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return v->illumination_texture.name;

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->illumination_texture.name = text;
            }
        );
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Normal texture:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiTextTweak(row);
        ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return v->normal_texture.name;

            return "";
        };
        ui->callback(
            [this](string text)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->normal_texture.name = text;
            }
        );
    }
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Scale:"), MeshRenderComponent, scale);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Mesh offset:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto x_ui = new GuiTextTweak(row);
        x_ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return string(v->mesh_offset.x, 3);

            return "";
        };
        x_ui->callback(
            [this](string t)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->mesh_offset.x = t.toFloat();
            }
        );

        auto y_ui = new GuiTextTweak(row);
        y_ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return string(v->mesh_offset.y, 3);

            return "";
        };
        y_ui->callback([this](string t) { if (auto v = entity.getComponent<MeshRenderComponent>()) v->mesh_offset.y = t.toFloat(); });

        auto z_ui = new GuiTextTweak(row);
        z_ui->update_func = [this]() -> string
        {
            if (auto v = entity.getComponent<MeshRenderComponent>())
                return string(v->mesh_offset.z, 3);

            return "";
        };
        z_ui->callback(
            [this](string t)
            {
                if (auto v = entity.getComponent<MeshRenderComponent>())
                    v->mesh_offset.z = t.toFloat();
            }
        );
    }
    ADD_VEC4_COLOR_TWEAK(tr("tweak-text", "Illumination modulation:"), MeshRenderComponent, illumination_modulation);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Engine emitter"), EngineEmitter);
    new_page->description = tr("tweak-energy-emitter", "Engine exhaust particle effects for ships. Each emitter has a position on the hull, a velocity direction, and a color.\n\nemitters_dirty is an internal flag and can't be tweaked.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Last particle time:"), EngineEmitter, last_engine_particle_time);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 210.0f)
            ->setAttribute("layout", "horizontal");
        (new GuiLabel(row, "", tr("tweak-text", "Emitters:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        auto ui = new GuiEngineEmittersTweak(row);
        ui->update_func = [this]() -> std::vector<EngineEmitter::Emitter>
        {
            if (auto v = entity.getComponent<EngineEmitter>()) return v->emitters;
            return {};
        };
        ui->on_add = [this](const EngineEmitter::Emitter& e)
        {
            if (auto v = entity.getComponent<EngineEmitter>())
            {
                v->emitters.push_back(e);
                v->emitters_dirty = true;
            }
        };
        ui->on_update = [this](int index, const EngineEmitter::Emitter& e)
        {
            auto v = entity.getComponent<EngineEmitter>();
            if (v && index >= 0 && index < static_cast<int>(v->emitters.size()))
            {
                v->emitters[index] = e;
                v->emitters_dirty = true;
            }
        };
        ui->on_remove = [this](int index)
        {
            auto v = entity.getComponent<EngineEmitter>();
            if (v && index >= 0 && index < static_cast<int>(v->emitters.size()))
            {
                v->emitters.erase(v->emitters.begin() + index);
                v->emitters_dirty = true;
            }
        };
    }
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Billboard renderer"), BillboardRenderer);
    new_page->description = tr("tweak-billboard-renderer", "Flat sprite billboard. Renders a 2D texture at a configurable size. When Face camera is enabled, the billboard faces the camera position; when disabled, it aligns with the camera forward vector.");
    ADD_TEXT_TWEAK(tr("tweak-text", "Texture:"), BillboardRenderer, texture);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Size:"), BillboardRenderer, size);
    ADD_BOOL_TWEAK(tr("tweak-text", "Face camera"), BillboardRenderer, face_camera);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Singularity renderer"), SingularityRenderer);
    new_page->description = tr("tweak-singularity-renderer", "Applies the optional shader-based rendering effect for an entity. This component is used only when shader-based black hole and wormhole effects are enabled in the Options menu.\n\nBlack holes ray-trace a gravitationally lensed event horizon with an accretion disk. Wormholes render a lensed portal.\n\nEffect radius is in world units and scales the entire effect; 5000 matches the default BlackHole/WormHole billboard size and gravity range. For black holes, the accretion disk extends to the effect radius. Ring inner/outer radii are relative to the singularity core radius. Lensing strength scales ray bending, brightness scales disk/portal emission, glow strength scales the photon-sphere halo, and spin speed scales disk/portal animation.");
    ADD_ENUM_TWEAK(tr("tweak-text", "Type:"), SingularityRenderer, type, 0, 1,
        [](SingularityRenderer::Type value)
        {
            return value == SingularityRenderer::Type::WormHole
                ? tr("tweak-enum", "Wormhole")
                : tr("tweak-enum", "Black hole");
        }
    );
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Effect radius (U):"), SingularityRenderer, radius);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Ring inner radius (x radius):"), SingularityRenderer, ring_inner_scale);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Ring outer radius (x radius):"), SingularityRenderer, ring_outer_scale);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Lensing strength:"), SingularityRenderer, lensing_strength);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Brightness:"), SingularityRenderer, brightness);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Glow strength:"), SingularityRenderer, glow_strength);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Spin speed:"), SingularityRenderer, spin_speed);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Nebula renderer"), NebulaRenderer);
    new_page->description = tr("tweak-nebula-renderer", "Nebula cloud rendering. Defines how far from the nebula it should be visible in 3D views. Cloud density scales the number of seed-generated clouds distributed throughout the volume; for explicit cloud lists with seed 0 it scales cloud and fog alpha instead.\n\nIf this entity also has a Zone component with at least three outline points, generated clouds are distributed across the Zone's outline instead of within the radius.\n\nclouds_dirty is an internal flag and can't be tweaked.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Radius:"), NebulaRenderer, radius);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Fog transition distance:"), NebulaRenderer, fog_transition_distance);
    ADD_VEC3_COLOR_TWEAK(tr("tweak-text", "Fog color:"), NebulaRenderer, fog_color);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Render range:"), NebulaRenderer, render_range);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Cloud density:"), NebulaRenderer, cloud_density);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "In-nebula visibility distance:"), NebulaRenderer, visibility_distance);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Seed (0=default):"), NebulaRenderer, seed);
    ADD_BOOL_TWEAK(tr("tweak-text", "Render irregular volumetric shape"), NebulaRenderer, volumetric);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Volumetric height (0=auto):"), NebulaRenderer, volumetric_height);
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 210.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Clouds:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiCloudVectorTweak(row);
        ui->update_func = [this]() -> std::vector<NebulaRenderer::Cloud> {
            if (auto v = entity.getComponent<NebulaRenderer>()) return v->clouds;
            return {};
        };
        ui->on_add = [this](const NebulaRenderer::Cloud& c) {
            if (auto v = entity.getComponent<NebulaRenderer>())
            {
                v->clouds.push_back(c);
                v->clouds_dirty = true;
            }
        };
        ui->on_update = [this](int index, const NebulaRenderer::Cloud& c) {
            auto v = entity.getComponent<NebulaRenderer>();
            if (v && index >= 0 && index < static_cast<int>(v->clouds.size()))
            {
                v->clouds[index] = c;
                v->clouds_dirty = true;
            }
        };
        ui->on_remove = [this](int index) {
            auto v = entity.getComponent<NebulaRenderer>();
            if (v && index >= 0 && index < static_cast<int>(v->clouds.size()))
            {
                v->clouds.erase(v->clouds.begin() + index);
                v->clouds_dirty = true;
            }
        };
    }
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Planet renderer"), PlanetRender);
    new_page->description = tr("tweak-planet-renderer", "Spherical planet rendering with surface texture, cloud layer, atmosphere glow, optional flat planetary ring, and size properties.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Size:"), PlanetRender, size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Cloud size:"), PlanetRender, cloud_size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Atmosphere size:"), PlanetRender, atmosphere_size);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Distance from plane:"), PlanetRender, distance_from_movement_plane);
    ADD_TEXT_TWEAK(tr("tweak-text", "Texture:"), PlanetRender, texture);
    ADD_TEXT_TWEAK(tr("tweak-text", "Cloud texture:"), PlanetRender, cloud_texture);
    ADD_TEXT_TWEAK(tr("tweak-text", "Atmosphere texture:"), PlanetRender, atmosphere_texture);
    ADD_VEC3_COLOR_TWEAK(tr("tweak-text", "Atmosphere color:"), PlanetRender, atmosphere_color);
    ADD_BOOL_TWEAK(tr("tweak-text", "Planetary ring"), PlanetRender, ring);
    ADD_VEC3_COLOR_TWEAK(tr("tweak-text", "Ring color:"), PlanetRender, ring_color);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring relative radius:"), PlanetRender, getRingRelativeRadius, setRingRelativeRadius);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring width:"), PlanetRender, getRingWidth, setRingWidth);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring band frequency:"), PlanetRender, getRingBandFrequency, setRingBandFrequency);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring band contrast:"), PlanetRender, getRingBandContrast, setRingBandContrast);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring gaps:"), PlanetRender, getRingGaps, setRingGaps);
    ADD_NUM_TEXT_TWEAK_GS(tr("tweak-text", "Ring opacity:"), PlanetRender, getRingOpacity, setRingOpacity);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Explosion effect"), ExplosionEffect);
    new_page->description = tr("tweak-explosion-effect", "Defines and initates a visual effect for an explosion. Controls the explosion's size and remaining lifetime.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Lifetime:"), ExplosionEffect, lifetime);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Size:"), ExplosionEffect, size);
    ADD_BOOL_TWEAK(tr("tweak-text", "Radar"), ExplosionEffect, radar);
    ADD_BOOL_TWEAK(tr("tweak-text", "Electrical"), ExplosionEffect, electrical);
    addPageToGroup(rendering_group);

    ADD_PAGE(tr("tweak-tab", "Drone controller"), DroneController);
    new_page->description = tr("tweak-drone-controller", "Allows this entity to control other entities that have the Drone link component. Sets the range within which drones can be controlled, and the energy drained per second while controlling a drone.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Control range:"), DroneController, control_range);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Energy drain/sec:"), DroneController, energy_drain_per_sec);
    addPageToGroup(drones_group);

    ADD_PAGE(tr("tweak-tab", "Drone link"), DroneLink);
    new_page->description = tr("tweak-drone-link", "Links this ship to a controllable drone entity that has the Allow drone link component.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Linked drone:"), DroneLink, linked_drone);
    addPageToGroup(drones_group);

    ADD_PAGE(tr("tweak-tab", "Allow drone link"), AllowDroneLink);
    new_page->description = tr("tweak-drone-link", "Marks this entity as a drone that can be controlled by an entity with the Drone controller component. Sets the owner ship that can establish a Drone link with this drone.");
    ADD_ENTITY_TWEAK(tr("tweak-text", "Owner:"), AllowDroneLink, owner);
    addPageToGroup(drones_group);

    ADD_PAGE(tr("tweak-tab", "Docking bay system"), DockingBaySystem);
    new_page->description = tr("tweak-docking-bay-system", "Ship system for docking bay operations. Affects the speed of docking operations based on system health.");
    ADD_SHIP_SYSTEM_TWEAK(DockingBaySystem);
    addPageToGroup(ship_systems_group);

    ADD_PAGE(tr("tweak-tab", "Sensors system"), SensorsSystem);
    new_page->description = tr("tweak-sensors-system", "Ship system for the sensors array. Affects drone control range and energy consumption, the short- and long-range radar range of this ship, the short-range radar coverage of scan probes owned by this ship, and the lock range and lock delay of the science scanning dialog, all based on system health.");
    ADD_SHIP_SYSTEM_TWEAK(SensorsSystem);
    addPageToGroup(ship_systems_group);

    ADD_PAGE(tr("tweak-tab", "Destroyed by area damage"), DestroyedByAreaDamage);
    new_page->description = tr("tweak-destroyed-by-area-damage", "If present, this entity can be destroyed by area-of-effect explosions, even if it does not have a Hull component. Configures which damage types affect this entity.");
    ADD_LABEL("Triggering damage type");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Energy damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DestroyedByAreaDamage>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::Energy));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::Energy));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DestroyedByAreaDamage>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::Energy)));
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "Kinetic damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DestroyedByAreaDamage>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::Kinetic));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::Kinetic));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DestroyedByAreaDamage>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::Kinetic)));
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        auto ui = new GuiToggleTweak(row, tr("tweak-text", "EMP damage"),
            [this](bool value)
            {
                if (auto v = entity.getComponent<DestroyedByAreaDamage>())
                {
                    if (value)
                        v->damaged_by_flags |= (1 << static_cast<int>(DamageType::EMP));
                    else
                        v->damaged_by_flags &= ~(1 << static_cast<int>(DamageType::EMP));
                }
            }
        );
        ui->update_func = [this]() -> bool
        {
            auto v = entity.getComponent<DestroyedByAreaDamage>();
            return v && (v->damaged_by_flags & (1 << static_cast<int>(DamageType::EMP)));
        };
    }
    addPageToGroup(combat_group);

    ADD_PAGE(tr("tweak-tab", "Scan state"), ScanState);
    new_page->description = tr("tweak-scan-state", "Configures scanning behavior for this entity. Sets whether the first scan goes directly to a full scan by default, the complexity and depth of the scanning minigame, and per-faction scan states.\n\nCallback members on_scan_initiated, on_scan_completed, and on_scan_cancelled can't be tweaked via this dialog.");
    ADD_BOOL_TWEAK(tr("tweak-text", "Use both simple and full scan stages"), ScanState, allow_simple_scan);
    ADD_INT_SLIDER_TWEAK(tr("tweak-text", "Custom complexity:"), ScanState, -1, 4, complexity);
    ADD_INT_SLIDER_TWEAK(tr("tweak-text", "Custom depth:"), ScanState, -1, 10, depth);
    ADD_LABEL(tr("tweak-text", "Value of -1 uses server defaults"));
    ADD_LABEL(tr("tweak-text", "Per-faction scan states"));
    ADD_LABEL(tr("tweak-text", "List can remain empty until scan state has changed"));
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Entries:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        vector_selector = new GuiVectorTweak(row, "VECTOR_SELECTOR");
        vector_selector->update_func = [this]() -> size_t {
            auto v = entity.getComponent<ScanState>();
            return v ? v->per_faction.size() : 0;
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Faction:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiFactionSelectorTweak(row, "FACTION_SELECTOR", [](int index, string value) {});
        ui->update_func = [this, vector_selector]() -> sp::ecs::Entity
        {
            auto v = entity.getComponent<ScanState>();
            int selected = vector_selector->getSelectedVectorIndex();
            if (v && selected >= 0 && selected < static_cast<int>(v->per_faction.size()))
                return v->per_faction[selected].faction;
            return sp::ecs::Entity();
        };
        ui->disable();
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row->setSize(GuiElement::GuiSizeMax, 30.0f)->setAttribute("layout", "horizontal");
        (new GuiLabel(row, "", tr("tweak-text", "State:"), 20.0f))->setAlignment(sp::Alignment::CenterRight)->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
        auto ui = new GuiSelectorTweak(row, "SCAN_STATE", [this, vector_selector](int index, string value) {
            if (auto v = entity.getComponent<ScanState>())
            {
                int selected = vector_selector->getSelectedVectorIndex();
                if (selected >= 0 && selected < static_cast<int>(v->per_faction.size()))
                {
                    v->per_faction[selected].state = static_cast<ScanState::State>(index);
                    v->per_faction_dirty = true;
                }
            }
        });
        ui->addEntry(tr("tweak-text", "Not scanned"), "0");
        ui->addEntry(tr("tweak-text", "Friend or foe identified"), "1");
        ui->addEntry(tr("tweak-text", "Simple scan"), "2");
        ui->addEntry(tr("tweak-text", "Full scan"), "3");
        ui->update_func = [this, vector_selector]() -> int {
            auto v = entity.getComponent<ScanState>();
            int selected = vector_selector->getSelectedVectorIndex();
            if (v && selected >= 0 && selected < static_cast<int>(v->per_faction.size()))
                return static_cast<int>(v->per_faction[selected].state);
            return 0;
        };
    }
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Science description"), ScienceDescription);
    new_page->description = tr("tweak-science-description", "Science descriptions shown at different scan levels.");
    ADD_LABEL(tr("tweak-text", "Entity will be fully scanned from the start, unless a Scan State component is added"));
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Not scanned:"), ScienceDescription, not_scanned);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Friend or foe identified:"), ScienceDescription, friend_or_foe_identified);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Simple scan:"), ScienceDescription, simple_scan);
    ADD_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Full scan:"), ScienceDescription, full_scan);
    addPageToGroup(sensors_group);

    ADD_PAGE(tr("tweak-tab", "Briefing"), Briefing);
    new_page->description = tr("tweak-briefing", "A sequence of pages displayed on the BriefingScreen. Each page can show a caption and image, and optionally play audio and auto-advance after a duration.");
    ADD_VECTOR(tr("tweak-text", "Page:"), Briefing, pages);
    ADD_VECTOR_TEXT_MULTILINE_TWEAK(tr("tweak-text", "Caption:"), Briefing, pages, caption);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Image:"), Briefing, pages, image);
    ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Audio:"), Briefing, pages, audio);
    ADD_VECTOR_NUM_TEXT_TWEAK(tr("tweak-text", "Duration (sec):"), Briefing, pages, duration);
    addPageToGroup(player_group);

    // Missile weapon data definition page
    ADD_PAGE(tr("tweak-tab", "Missile weapon data"), MissileWeaponData);
    new_page->description = tr("tweak-missile-data", "Defines a missile weapon type's properties. Use the Missile types button to select weapon type entities, or its New button to create a blank definition.\n\nTo create new weapon types with scripts, see missileWeaponData.lua for the default types.");

    ADD_TEXT_TWEAK(tr("tweak-text", "Name:"), MissileWeaponData, name);
    ADD_TEXT_TWEAK(tr("tweak-text", "Locale name:"), MissileWeaponData, locale_name);
    ADD_INT_SLIDER_TWEAK(tr("tweak-text", "Order:"), MissileWeaponData, 0, 15, order);

    ADD_LABEL(tr("tweak-text", "Flight characteristics"));
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Speed:"), MissileWeaponData, 0.0f, 1000.0f, speed);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Turn rate:"), MissileWeaponData, 0.0f, 359.9f, turnrate);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Lifetime:"), MissileWeaponData, 0.0f, 300.0f, lifetime);
    ADD_BOOL_TWEAK(tr("tweak-text", "Infinite lifetime"), MissileWeaponData, no_lifetime_on_missile);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Homing range:"), MissileWeaponData, 0.0f, 30000.0f, homing_range);
    ADD_INT_SLIDER_TWEAK(tr("tweak-text", "Fire count:"), MissileWeaponData, 1, 64, fire_count);

    ADD_LABEL(tr("tweak-text", "Damage"));
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Damage at center:"), MissileWeaponData, 0.0f, 1000.0f, damage_at_center);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Damage at edge:"), MissileWeaponData, 0.0f, 1000.0f, damage_at_edge);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Blast range:"), MissileWeaponData, 0.0f, 5000.0f, blast_range);
    ADD_ENUM_TWEAK(tr("tweak-text", "Damage type:"), MissileWeaponData, damage_type,
        static_cast<int>(DamageType::Energy), static_cast<int>(DamageType::EMP), damageTypeToString);

    ADD_LABEL(tr("tweak-text", "Audio/visual"));
    ADD_TEXT_TWEAK(tr("tweak-text", "Fire sound:"), MissileWeaponData, fire_sound);
    ADD_TEXT_TWEAK(tr("tweak-text", "Explosion SFX:"), MissileWeaponData, explosion_sfx);
    ADD_TEXT_TWEAK(tr("tweak-text", "Radar trace:"), MissileWeaponData, radar_trace);
    ADD_COLOR_TWEAK(tr("tweak-text", "Color:"), MissileWeaponData, color);

    ADD_LABEL(tr("tweak-text", "Behavior flags"));
    ADD_BOOL_TWEAK(tr("tweak-text", "Explodes on timeout"), MissileWeaponData, explodes_on_timeout);
    ADD_BOOL_TWEAK(tr("tweak-text", "Delayed explosion"), MissileWeaponData, is_delayed_explode);
    ADD_BOOL_TWEAK(tr("tweak-text", "Circle collision"), MissileWeaponData, circle_collision);
    ADD_NUM_SLIDER_TWEAK(tr("tweak-text", "Trigger range factor:"), MissileWeaponData, 0.0f, 5.0f, trigger_range_factor);
    ADD_INT_SLIDER_TWEAK(tr("tweak-text", "Avoid object delay"), MissileWeaponData, 0, 60, avoid_object_delay);

    // Keep the missile type registry in sync when this page adds or removes
    // the component. The browser also rebuilds it while open so name and order
    // edits take effect.
    new_page->add_component = [page_ptr = new_page](sp::ecs::Entity e)
    {
        e.addComponent<MissileWeaponData>();
        for (auto& fn : page_ptr->apply_functions) fn();
        MissileWeaponDataRegistry::instance().rebuild();
    };
    new_page->remove_component = [](sp::ecs::Entity e)
    {
        e.removeComponent<MissileWeaponData>();
        MissileWeaponDataRegistry::instance().rebuild();
    };
    addPageToGroup(projectiles_group);

    // BeamEffect component, visual beam effect
    ADD_PAGE(tr("tweak-tab", "Beam effect"), BeamEffect);
    new_page->description = tr("tweak-beam-effect", "Visual effect for a beam weapon. Defines the beam's lifetime, fade speed, source and target entities, offsets, hit location, texture, and color.");
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Lifetime:"), BeamEffect, lifetime);
    ADD_NUM_TEXT_TWEAK(tr("tweak-text", "Fade speed:"), BeamEffect, fade_speed);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Source:"), BeamEffect, source);
    ADD_ENTITY_TWEAK(tr("tweak-text", "Target:"), BeamEffect, target);
    ADD_VEC3_TWEAK(tr("tweak-text", "Source offset:"), BeamEffect, source_offset);
    ADD_VEC3_TWEAK(tr("tweak-text", "Target offset:"), BeamEffect, target_offset);
    ADD_VEC2_TWEAK(tr("tweak-text", "Target location:"), BeamEffect, target_location);
    ADD_VEC3_TWEAK(tr("tweak-text", "Hit normal:"), BeamEffect, hit_normal);
    ADD_BOOL_TWEAK(tr("tweak-text", "Fire ring:"), BeamEffect, fire_ring);
    ADD_TEXT_TWEAK(tr("tweak-text", "Beam texture:"), BeamEffect, beam_texture);
    ADD_COLOR_TWEAK(tr("tweak-text", "Beam color:"), BeamEffect, beam_color);
    addPageToGroup(projectiles_group);

    // CustomShipFunctions component, custom buttons and messages
    ADD_PAGE(tr("tweak-tab", "Custom ship functions"), CustomShipFunctions);
    new_page->description = tr("tweak-custom-ship-functions", "Custom buttons and messages displayed on crew screens for the configured crew positions.");
    new_page->mark_dirty = [this]() { if (auto v = entity.getComponent<CustomShipFunctions>()) v->functions_dirty = true; };
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Functions:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        vector_selector = new GuiVectorTweak(row, "VECTOR_SELECTOR");
        vector_selector->update_func = [this]() -> size_t
            {
                auto v = entity.getComponent<CustomShipFunctions>();
                return v ? v->functions.size() : 0;
            };
        auto add = new GuiButton(row, "", tr("tweak-button", "Add"),
            [this, vector_selector]()
            {
                if (auto v = entity.getComponent<CustomShipFunctions>())
                {
                    CustomShipFunctions::Function function;
                    function.type = CustomShipFunctions::Function::Type::Info;
                    function.order = 0;
                    v->functions.push_back(function);
                    v->functions_dirty = true;
                    vector_selector->setSelectionIndex(static_cast<int>(v->functions.size()) - 1);
                }
            }
        );
        add
            ->setTextSize(20.0f)
            ->setSize(50.0f, GuiElement::GuiSizeMax);

        auto del = new GuiButton(row, "", tr("tweak-button", "Delete"),
            [this, vector_selector]()
            {
                if (auto v = entity.getComponent<CustomShipFunctions>())
                {
                    int index = vector_selector->getSelectedVectorIndex();
                    if (index >= 0 && index < static_cast<int>(v->functions.size()))
                    {
                        v->functions.erase(v->functions.begin() + index);
                        v->functions_dirty = true;
                    }
                }
            }
        );
        del
            ->setTextSize(20.0f)
            ->setSize(60.0f, GuiElement::GuiSizeMax);

        ADD_VECTOR_ENUM_TWEAK(tr("tweak-text", "Type:"), CustomShipFunctions, functions, type, 0, 2,
            [](CustomShipFunctions::Function::Type type)
            {
                switch (type)
                {
                case CustomShipFunctions::Function::Type::Info: return tr("tweak-text", "Info");
                case CustomShipFunctions::Function::Type::Button: return tr("tweak-text", "Button");
                case CustomShipFunctions::Function::Type::Message: return tr("tweak-text", "Message");
                }
                return string("?");
            }
        );
        ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Name:"), CustomShipFunctions, functions, name);
        ADD_VECTOR_TEXT_TWEAK(tr("tweak-text", "Caption:"), CustomShipFunctions, functions, caption);
        {
            auto order_row = new GuiElement(new_page->tweaks, "");
            order_row
                ->setSize(GuiElement::GuiSizeMax, 30.0f)
                ->setAttribute("layout", "horizontal");

            (new GuiLabel(order_row, "", tr("tweak-text", "Order:"), 20.0f))
                ->setAlignment(sp::Alignment::CenterRight)
                ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

            auto order_ui = new GuiSliderTweak(order_row, "", 0.0f, 0.0f, 0.0f,
                [this, vector_selector](float value)
                {
                    auto v = entity.getComponent<CustomShipFunctions>();
                    int index = vector_selector->getSelectedVectorIndex();
                    if (v && index >= 0 && index < static_cast<int>(v->functions.size()))
                    {
                        v->functions[index].order = static_cast<int>(std::round(value));
                        v->functions_dirty = true;
                    }
                }
            );
            order_ui->setDisplayScale(1.0f, 0);
            order_ui->update_func = [this, vector_selector, order_ui]() -> float
            {
                auto v = entity.getComponent<CustomShipFunctions>();
                int count = v ? static_cast<int>(v->functions.size()) : 0;
                float max_value = std::max(0, count - 1);
                auto slider = order_ui->slider;

                if (slider->getRangeMax() != max_value)
                {
                    slider
                        ->clearSnapValues()
                        ->setRange(0.0f, max_value);

                    for (int i = 0; i <= static_cast<int>(max_value); i++)
                        slider->addSnapValue(static_cast<float>(i), 0.5f);
                }

                int index = vector_selector->getSelectedVectorIndex();
                if (v && index >= 0 && index < static_cast<int>(v->functions.size()))
                    return static_cast<float>(v->functions[index].order);

                return 0.0f;
            };
        }
        ADD_LABEL(tr("tweak-text", "Crew positions"));
        auto crew_ui = new GuiCrewPositionsTweak(new_page->tweaks);
        crew_ui->getter = [this, vector_selector]() -> CrewPositions
        {
            auto v = entity.getComponent<CustomShipFunctions>();
            int index = vector_selector->getSelectedVectorIndex();
            if (v && index >= 0 && index < static_cast<int>(v->functions.size()))
                return v->functions[index].crew_positions;

            return CrewPositions{};
        };
        crew_ui->setter = [this, vector_selector](CrewPositions positions)
        {
            auto v = entity.getComponent<CustomShipFunctions>();
            int index = vector_selector->getSelectedVectorIndex();

            if (v && index >= 0 && index < static_cast<int>(v->functions.size()))
            {
                v->functions[index].crew_positions = positions;
                v->functions_dirty = true;
            }
        };
    }
    addPageToGroup(scripting_group);

    // ShipLog component, read-only log contents and clear action
    ADD_PAGE(tr("tweak-tab", "Ship log"), ShipLog);
    new_page->description = tr("tweak-ship-log", "The ship's log. Entries are created by scripts and communications; this page can display the entry counts and clear the log.");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Entry count:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto value = new GuiReadOnlyLabel(row);
        value->update_func = [this]() -> string
        {
            auto v = entity.getComponent<ShipLog>();
            return v ? string(static_cast<int>(v->size())) : "";
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "New entry count:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto value = new GuiReadOnlyLabel(row);
        value->update_func = [this]() -> string
        {
            auto v = entity.getComponent<ShipLog>();
            return v ? string(static_cast<int>(v->new_entry_count)) : "";
        };
    }
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 30.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiButton(row, "", tr("tweak-button", "Clear log"),
            [this]()
            {
                if (auto v = entity.getComponent<ShipLog>()) v->clear();
            }
        ))
            ->setTextSize(20.0f)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    }
    addPageToGroup(player_group);

    // Waypoints component, player waypoint list
    ADD_PAGE(tr("tweak-tab", "Waypoints"), Waypoints);
    new_page->description = tr("tweak-waypoints", "Player waypoints. New points are added to waypoint set 1; existing points from all sets can be removed.");
    {
        auto row = new GuiElement(new_page->tweaks, "");
        row
            ->setSize(GuiElement::GuiSizeMax, 150.0f)
            ->setAttribute("layout", "horizontal");

        (new GuiLabel(row, "", tr("tweak-text", "Points:"), 20.0f))
            ->setAlignment(sp::Alignment::CenterRight)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

        auto ui = new GuiVec2VectorTweak(row);
        ui->update_func = [this]() -> std::vector<glm::vec2>
        {
            std::vector<glm::vec2> result;
            if (auto v = entity.getComponent<Waypoints>())
            {
                for (const auto& point : v->waypoints)
                    result.push_back(point.position);
            }

            return result;
        };
        ui->on_add = [this](const glm::vec2& point)
        {
            if (auto v = entity.getComponent<Waypoints>()) v->addNew(point);
        };
        ui->on_remove = [this](int index)
        {
            if (auto v = entity.getComponent<Waypoints>())
                if (index >= 0 && index < static_cast<int>(v->waypoints.size()))
                    v->remove(v->waypoints[index].id, v->waypoints[index].set_id);
        };
    }
    addPageToGroup(player_group);

    for (GuiTweakPage* page : pages)
    {
        page
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
            ->hide();
    }

    component_description = new GuiScrollFormattedText(content, "COMPONENT_DESC", "");
    component_description
        ->setTextSize(24.0f)
        ->setSize(300.0f, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 0, 20, 0");
    setDescriptionVisible(true);

    showGroups();
}

void GuiEntityTweak::open(sp::ecs::Entity e, string select_component)
{
    if (!description_initialized && getRootCanvas() && getRootCanvas()->getRect().size.x > 0.0f)
        initializeDescriptionVisibility(getRootCanvas()->getRect().size.x);

    // Open and hide all tweak pages for this entity. If a component is
    // selected, reveal its page.
    entity = e;
    for (auto page : pages) page->open(e);

    if (!select_component.empty())
    {
        for (size_t group = 0; group < component_groups.size(); group++)
        {
            for (size_t component_index = 0; component_index < component_groups[group].page_indices.size(); component_index++)
            {
                int page_index = component_groups[group].page_indices[component_index];
                if (page_labels[page_index].find(select_component) != -1)
                {
                    showGroupComponents(static_cast<int>(group));
                    for (size_t fi = 0; fi < filtered_indices.size(); fi++)
                    {
                        if (filtered_indices[fi] == static_cast<int>(page_index))
                        {
                            component_list->setSelectionIndex(static_cast<int>(fi) + 1);
                            break;
                        }
                    }
                    for (auto page : pages) page->hide();

                    pages[page_index]->show();
                    showPageDescription(page_index);
                    show();

                    return;
                }
            }
        }
    }

    showGroups();
    show();
}

void GuiEntityTweak::showGroups()
{
    in_group_view = true;
    in_search_view = false;
    current_group_index = -1;

    for (auto page : pages) page->hide();

    component_list->clear();
    filtered_group_indices.clear();

    for (int gi = 0; gi < static_cast<int>(component_groups.size()); gi++)
    {
        auto& group = component_groups[gi];
        if (show_only_existing)
        {
            bool has_match = false;
            for (int pi : group.page_indices)
            {
                if (pages[pi]->has_component(entity))
                {
                    has_match = true;
                    break;
                }
            }
            if (!has_match) continue;
        }

        filtered_group_indices.push_back(gi);
        component_list->addEntry(group.name, "");
    }

    component_list->setSelectionIndex(0);
    component_description->setText("");
}

void GuiEntityTweak::showGroupComponents(int group_index)
{
    in_group_view = false;
    in_search_view = false;
    current_group_index = group_index;
    for (auto page : pages) page->hide();

    component_list->clear();
    component_list->addEntry(tr("tweak-nav", "Back"), "");
    auto& group = component_groups[group_index];

    filtered_indices.clear();
    for (int pi : group.page_indices)
    {
        if (show_only_existing && !pages[pi]->has_component(entity))
            continue;
        component_list->addEntry(page_labels[pi], "");
        filtered_indices.push_back(pi);
    }

    if (!filtered_indices.empty())
    {
        component_list->setSelectionIndex(1);
        pages[filtered_indices[0]]->show();
        showPageDescription(filtered_indices[0]);
    }
    else component_description->setText("");
}

void GuiEntityTweak::showSearchResults(const string& query)
{
    in_group_view = false;
    in_search_view = true;
    current_group_index = -1;
    for (auto page : pages) page->hide();
    search_result_indices.clear();
    component_list->clear();
    string lower_query = query.lower();

    for (int i = 0; i < static_cast<int>(page_labels.size()); i++)
    {
        if (page_labels[i].lower().find(lower_query) != -1)
        {
            if (show_only_existing && !pages[i]->has_component(entity))
                continue;
            search_result_indices.push_back(i);
            component_list->addEntry(page_labels[i], "");
        }
    }

    if (!search_result_indices.empty())
    {
        component_list->setSelectionIndex(0);
        pages[search_result_indices[0]]->show();
        showPageDescription(search_result_indices[0]);
    }
    else component_description->setText("");
}

void GuiEntityTweak::showPageDescription(int page_index)
{
    if (page_index >= 0 && page_index < static_cast<int>(pages.size()))
        component_description->setText(pages[page_index]->description);
    else
        component_description->setText("");
}

void GuiEntityTweak::setDescriptionVisible(bool visible)
{
    description_visible = visible;
    if (component_description) component_description->setVisible(visible);
    if (description_toggle)
        description_toggle->setStyle(visible ? "button.toggle.on" : "button.toggle.off");
}

void GuiEntityTweak::initializeDescriptionVisibility(float virtual_width)
{
    description_initialized = true;
    setDescriptionVisible(virtual_width >= 1400.0f);
}

void GuiEntityTweak::onDraw(sp::RenderTarget& target)
{
    if (!description_initialized)
        initializeDescriptionVisibility(target.getVirtualSize().x);

    GuiPanel::onDraw(target);

    if (entity)
    {
        string new_title = tr("tweak-title", "Tweak entity:");

        if (auto faction = entity.getComponent<Faction>())
            new_title += faction->getInfo(faction->entity).locale_name + " ";
        if (auto type_name = entity.getComponent<TypeName>())
            new_title += type_name->localized + " ";
        if (auto callsign = entity.getComponent<CallSign>())
            new_title += callsign->callsign + " ";

        new_title += "(id " + entity.toString() + ")";

        title->setText(new_title);
    }
}

GuiTweakPage::GuiTweakPage(GuiContainer* owner)
: GuiElement(owner, "")
{
    add_remove_button = new GuiButton(this, "ADD_REMOVE", "",
        [this]()
        {
            if (has_component(entity)) remove_component(entity);
            else add_component(entity);
        }
    );
    add_remove_button
        ->setSize(300.0f, GuiElement::GuiSizeRow)
        ->setAttribute("alignment", "topcenter");

    tweaks = new GuiScrollContainer(this, "TWEAKS");
    tweaks
        ->setPosition(0.0f, 75.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setMargins(30.0f, 0.0f)
        ->setAttribute("layout", "vertical");
}

void GuiTweakPage::open(sp::ecs::Entity e)
{
    entity = e;
}

void GuiTweakPage::onDraw(sp::RenderTarget& target)
{
    if (has_component(entity))
    {
        add_remove_button
            ->setText(tr("tweak-button", "Remove component"))
            ->setStyle("button.toggle.on");
    }
    else
    {
        add_remove_button
            ->setText(tr("tweak-button", "Create component"))
            ->setStyle("button.toggle.off");
    }

    // Show or hide conditional tweak rows based on their conditions.
    for (auto& ct : conditional_tweaks)
    {
        bool visible = ct.condition ? ct.condition() : true;
        const auto& children = tweaks->getChildren();
        for (size_t i = ct.begin; i < ct.end && i < children.size(); i++)
            children[i]->setVisible(visible);
    }

    tweaks->show();
}
