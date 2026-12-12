#include "systems/radar.h"
#include "playerInfo.h"
#include "main.h"

#include "components/faction.h"
#include "components/scanning.h"
#include "components/collision.h"
#include "components/radarblock.h"

int RadarRenderSystem::current_flags;
float RadarRenderSystem::current_scale;
float RadarRenderSystem::current_rotation_offset;
glm::vec2 RadarRenderSystem::radar_screen_center;
glm::dvec2 RadarRenderSystem::view_position;
sp::Bitset RadarRenderSystem::visible_objects;
float RadarRenderSystem::current_opacity = 1.0f;
std::vector<RadarRenderSystem::Handler> RadarRenderSystem::handlers;

static glm::u8vec4 applyRadarOpacity(glm::u8vec4 color)
{
    color.a = static_cast<uint8_t>(color.a * RadarRenderSystem::current_opacity);
    return color;
}

void BasicRadarRendering::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, RadarTrace& trace)
{
    // Nebulae are rendered by NebulaRadarRendering at a lower priority.
    if (entity.hasComponent<RadarBlock>()) return;

    // Exit early if the trace is flagged for LongRange and this is non-GM
    // LongRange radar.
    if ((RadarRenderSystem::current_flags & RadarRenderSystem::FlagLongRange)
        && !(RadarRenderSystem::current_flags & RadarRenderSystem::FlagGM)
        && !(trace.flags & RadarTrace::LongRange))
        return;

    auto scanstate = entity.getComponent<ScanState>();
    auto size = trace.radius * scale * 2.0f;
    size = std::clamp(size, trace.min_size, std::max(trace.min_size, trace.max_size));

    auto color = trace.color;
    if (trace.flags & RadarTrace::ColorByFaction)
    {
        color = Faction::getInfo(entity).gm_color;

        if (my_spaceship)
        {
            if (entity == my_spaceship)
                color = glm::u8vec4(192, 192, 255, 255);
            else if (scanstate && scanstate->getStateFor(my_spaceship) == ScanState::State::NotScanned)
                color = glm::u8vec4(192, 192, 192, 255);
            else if (Faction::getRelation(my_spaceship, entity) == FactionRelation::Enemy)
                color = glm::u8vec4(255, 0, 0, 255);
            else if (Faction::getRelation(my_spaceship, entity) == FactionRelation::Friendly)
                color = glm::u8vec4(128, 255, 128, 255);
            else
                color = glm::u8vec4(128, 128, 255, 255);
        }
    }
    auto icon = trace.icon;
    if ((trace.flags & RadarTrace::ArrowIfNotScanned) && scanstate && my_spaceship)
    {
        // If the object is a ship that hasn't been scanned, draw the default icon.
        // Otherwise, draw the ship-specific icon.
        switch(scanstate->getStateFor(my_spaceship)) {
        case ScanState::State::NotScanned:
        case ScanState::State::FriendOrFoeIdentified:
            icon = "radar/ship.png";
            break;
        default:
            break;
        }
    }

    color = applyRadarOpacity(color);

    // Additive sprites have no per-sprite alpha, so fall back to regular
    // alpha blending when a radar-wide opacity is requested.
    if (RadarRenderSystem::current_opacity >= 1.0f && (trace.flags & RadarTrace::BlendAdd) && (trace.flags & RadarTrace::Rotate))
        renderer.drawRotatedSpriteBlendAdd(icon, screen_position, size, rotation);
    else if (RadarRenderSystem::current_opacity >= 1.0f && (trace.flags & RadarTrace::BlendAdd))
        renderer.drawRotatedSpriteBlendAdd(icon, screen_position, size, 0);
    else if (trace.flags & RadarTrace::Rotate)
        renderer.drawRotatedSprite(icon, screen_position, size, rotation, color);
    else
        renderer.drawSprite(icon, screen_position, size, color);
}

void BasicRadarRendering::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, CallSign& callsign)
{
    if (entity == my_spaceship || !(RadarRenderSystem::current_flags & RadarRenderSystem::FlagCallsigns)) return;

    float text_distance = 15.0f;
    if (auto trace = entity.getComponent<RadarTrace>()) text_distance = std::clamp(trace->radius * 1.5f * scale, trace->min_size, trace->max_size) + 15.0f * 1.5f * scale;

    renderer.drawText(sp::Rect(screen_position.x, screen_position.y - text_distance, 0, 0), callsign.callsign, sp::Alignment::Center, 15, bold_font);
}

void NebulaRadarRendering::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity entity, glm::vec2 screen_position, float scale, float rotation, RadarTrace& trace)
{
    // Render only entities with the RadarBlock component, such as nebulae.
    if (!entity.hasComponent<RadarBlock>()) return;

    auto size = trace.radius * scale * 2.0f;
    size = std::clamp(size, trace.min_size, std::max(trace.min_size, trace.max_size));

    const auto color = applyRadarOpacity(trace.color);
    const auto icon = trace.icon;

    if (trace.flags & RadarTrace::Rotate)
    {
        renderer.drawRotatedSprite(
            icon,
            screen_position,
            size,
            rotation,
            color
        );
    }
    else
    {
        renderer.drawSprite(
            icon,
            screen_position,
            size,
            color
        );
    }
}
