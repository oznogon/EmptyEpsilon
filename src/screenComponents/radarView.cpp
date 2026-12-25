#include "radarView.h"
#include "featureDefs.h"
#include "ecs/query.h"
#include "main.h"
#include "gameGlobalInfo.h"
#include "tween.h"
#include "playerInfo.h"
#include "missileTubeControls.h"
#include "targetsContainer.h"

#include "components/beamweapon.h"
#include "components/collision.h"
#include "components/docking.h"
#include "components/drone.h"
#include "components/hull.h"
#include "components/impulse.h"
#include "components/missiletubes.h"
#include "components/mounts.h"
#include "components/missileWeaponTarget.h"
#include "components/name.h"
#include "components/radar.h"
#include "components/radarblock.h"
#include "components/scanning.h"
#include "components/shields.h"
#include "components/target.h"
#include "components/utilityBeam.h"
#include "components/zone.h"
#include "math/centerOfMass.h"
#include "math/triangulate.h"

#include "systems/collision.h"
#include "systems/missilesystem.h"
#include "systems/radar.h"
#include "systems/radarblock.h"

#include <unordered_set>
#include <cmath>

GuiRadarView::GuiRadarView(GuiContainer* owner, string id, TargetsContainer* targets)
: GuiElement(owner, id),
    targets(targets),
    auto_center_target(my_spaceship),
    auto_distance(true)
{
}

GuiRadarView::GuiRadarView(GuiContainer* owner, string id, float distance, TargetsContainer* targets)
: GuiElement(owner, id),
    targets(targets),
    auto_center_target(my_spaceship),
    distance(distance)
{
}

void GuiRadarView::onDraw(sp::RenderTarget& renderer)
{
    // Keep centered on my_spaceship when the player's assigned ship changes.
    if (track_my_spaceship && my_spaceship)
        auto_center_target = my_spaceship;

    // Auto-center on the target, defaulting to my_spaceship on creation.
    auto transform = auto_center_target.getComponent<sp::Transform>();

    // If target has no transform, it might be docked inside another ship.
    // Otherwise, if the target doesn't physically exist, fall back to
    // my_spaceship if possible.
    if (!transform)
    {
        if (auto dp = auto_center_target.getComponent<DockingPort>())
            transform = dp->target.getComponent<sp::Transform>();
        else if (!transform && my_spaceship)
            auto_center_target = my_spaceship;
        else
            auto_center_target = sp::ecs::Entity();
    }

    if (transform && auto_center_on_ship)
    {
        view_position = transform->getPosition();
        if (auto_rotate_on_ship)
            view_rotation = transform->getRotation() + 90.0f;
    }

    if (auto_distance)
    {
        distance = long_range ? 30000.0f : 5000.0f;
        if (auto lrr = my_spaceship.getComponent<LongRangeRadar>())
        {
            distance = long_range ? lrr->long_range : lrr->short_range;
            if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
            {
                float eff = sensors->getSystemEffectiveness();
                distance = long_range
                    ? sensorsScaleLongRange(lrr->long_range, eff)
                    : sensorsScaleShortRange(lrr->short_range, eff);
            }
        }
    }
    // A missing or unpowered sensors system can produce zero/NaN range before
    // replication settles. Dividing by that creates huge sector loops and
    // invalid geometry, so keep the radar on a finite positive range.
    if (!std::isfinite(distance) || distance < 1.0f)
        distance = long_range ? 30000.0f : 5000.0f;
    if (!std::isfinite(view_position.x) || !std::isfinite(view_position.y))
        view_position = glm::vec2(0.0f);
    if (!std::isfinite(view_rotation))
        view_rotation = 0.0f;

    // Make sure all the drawing until now is no longer queued and passed to
    // the GPU.
    renderer.finish();

    // We must take some care to not overstep our bounds, quite literally.
    // We use scissoring to define a "box" in which all draw operations can
    // happen. This allows the side main screen to work correctly even when
    // falling back in the non-render texture path.
    renderer.pushClipRegion(rect);

    // Draw the initial background 'clear' color.
    if (style == Rectangular) drawBackground(renderer);

    // Draw the radar's outline first, and before any stencil kicks in.
    // This way, the outline is not even part of the rendering area.
    const float radar_outline_thickness = 4.0f;
    if (style == CircularMasked || style == Circular)
        renderer.drawCircleOutline(getCenterPoint(), std::min(rect.size.x, rect.size.y) * 0.5f, radar_outline_thickness, radar_outline_style->get(getState()).color);

    // Set up visibility masks.
    renderer.finish();
    const bool circular_clip = style == CircularMasked || style == Circular;
    if (circular_clip)
    {
        renderer.fillCircle(getCenterPoint(),
            std::min(rect.size.x, rect.size.y) * 0.5f - radar_outline_thickness,
            glm::u8vec4{20, 20, 20, background_alpha});
        renderer.finish();
        renderer.pushCircularClip(getCenterPoint(),
            std::min(rect.size.x, rect.size.y) * 0.5f - radar_outline_thickness);
    }
    if (fog_style == NebulaFogOfWar)
        drawNebulaBlockedAreas(renderer);
    else if (fog_style == FriendlysShortRangeFogOfWar)
        drawNoneFriendlyBlockedAreas(renderer);

    // Visibility masking is set up!
    renderer.finish();

    // Finish drawing the background.
    // Draw these things within the radar's confines.

    // From bottom, draw the sector grid, range circles, target projections if
    // enabled, and missile tubes if enabled.
    drawSectorGrid(renderer);
    drawRangeIndicators(renderer);
    if (show_target_projection) drawTargetProjections(renderer);
    if (show_missile_tubes) drawMissileTubes(renderer);

    // Draw the foreground, which includes anything within the radar confines
    // that isn't masked out by radar visibility limits.

    // Draw ghost dots (physics movement trails).
    if (show_ghost_dots)
    {
        updateGhostDots();
        drawGhostDots(renderer);
    }

    // Draw objects subject to fog of war/radar blocking, if enabled.
    drawObjects(renderer);

    // Post-masking radar boundaries.
    renderer.finish();

    // Always draw waypoints, if enabled.
    if (show_waypoints)
    {
        if (show_game_master_data) drawAllPlayerWaypoints(renderer);
        else drawWaypoints(renderer);
    }

    // Always draw heading indicators, if enabled.
    if (show_heading_indicators) drawHeadingIndicators(renderer);

    // Always draw the target reticule overlay.
    drawTargets(renderer);

    // Draw other callback-defined radar overlays, such as GM screen creation
    // preview traces.
    if (overlay_func) overlay_func(renderer);

    // Draw off-screen target indicators for Relay/GM screen.
    if (style == Rectangular && transform)
    {
        auto ship_offset = (transform->getPosition() - view_position) / distance * std::min(rect.size.x, rect.size.y) / 2.0f;
        if (ship_offset.x < -rect.size.x / 2.0f || ship_offset.x > rect.size.x / 2.0f || ship_offset.y < -rect.size.y / 2.0f || ship_offset.y > rect.size.y / 2.0f)
        {
            glm::vec2 position(rect.position.x + rect.size.x / 2.0f, rect.position.y + rect.size.y / 2.0f);
            position += ship_offset / glm::length(ship_offset) * std::min(rect.size.x, rect.size.y) * 0.4f;

            renderer.drawRotatedSprite("waypoint.png", position, 32, vec2ToAngle(ship_offset) - 90);
        }
    }

    if (style == Circular || style == CircularMasked)
        renderer.popCircularClip();

    // Done with visibility masking and scissoring.
    renderer.finish();
    renderer.popClipRegion();
}

void GuiRadarView::updateGhostDots()
{
    if (next_ghost_dot_update < engine->getElapsedTime())
    {
        next_ghost_dot_update = engine->getElapsedTime() + 5.0f;
        for (auto [entity, impulse, transform] : sp::ecs::Query<ImpulseEngine, sp::Transform>())
        {
            if (glm::length(transform.getPosition() - view_position) < distance)
                ghost_dots.push_back(GhostDot(transform.getPosition()));
        }

        for (unsigned int n=0; n < ghost_dots.size(); n++)
        {
            if (ghost_dots[n].end_of_life <= engine->getElapsedTime())
            {
                ghost_dots.erase(ghost_dots.begin() + n);
                n--;
            }
        }
    }
}

void GuiRadarView::drawBackground(sp::RenderTarget& renderer)
{
    uint8_t tint = fog_style == NoFogOfWar ? 20 : 0;
    // When drawing a non-rectangular radar (ie circle),
    // we need full transparency on the outer edge.
    // We then use the stencil mask to allow the actual drawing.
    if (style == Rectangular)
        renderer.fillRect(rect, {tint, tint, tint, background_alpha});
    else
        renderer.fillRect(rect, {0, 0, 0, 0});
}

void GuiRadarView::drawNoneFriendlyBlockedAreas(sp::RenderTarget& renderer)
{
    if (!my_spaceship) return;

    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    for (auto [entity, ssrr, transform] : sp::ecs::Query<ShareShortRangeRadar, sp::Transform>())
    {
        if (Faction::getRelation(my_spaceship, entity) != FactionRelation::Friendly)
            continue;
        auto r = getEffectiveShortRangeRadarRange(entity) * scale;
        renderer.fillCircle(worldToScreen(transform.getPosition()), r, glm::u8vec4{ 20, 20, 20, background_alpha });
    }
}

void GuiRadarView::drawSectorGrid(sp::RenderTarget& renderer)
{
    auto radar_screen_center = rect.center();
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    float sector_size = 20000.0f;
    const float super_sector_size = sector_size * 10.0f;
    if (distance > super_sector_size) sector_size = super_sector_size;
    const float sub_sector_size = sector_size / 10.0f;

    int sector_x_min = static_cast<int>(floor((view_position.x - (radar_screen_center.x - rect.position.x) / scale) / sector_size)) + 1;
    int sector_x_max = static_cast<int>(floor((view_position.x + (rect.position.x + rect.size.x - radar_screen_center.x) / scale) / sector_size));
    int sector_y_min = static_cast<int>(floor((view_position.y - (radar_screen_center.y - rect.position.y) / scale) / sector_size)) + 1;
    int sector_y_max = static_cast<int>(floor((view_position.y + (rect.position.y + rect.size.y - radar_screen_center.y) / scale) / sector_size));
    auto& sector_grid_style = radar_sector_grid_style->get(getState());
    glm::u8vec4 color = sector_grid_style.color;
    color.a = static_cast<uint8_t>(color.a * sector_grid_opacity);
    glm::u8vec4 subsector_grid_color({color.r, color.g, color.b, static_cast<uint8_t>(color.a / 2)});

    // Fallback to radar font, then bold_font.
    auto font = sector_grid_style.font;
    if (!font)
    {
        font = radar_style->get(getState()).font;
        if (!font) font = bold_font;
    }

    if (distance <= super_sector_size)
    {
        for (int sector_x = sector_x_min - 1; sector_x <= sector_x_max; sector_x++)
        {
            float x = sector_x * sector_size;
            for (int sector_y = sector_y_min - 1; sector_y <= sector_y_max; sector_y++)
            {
                float y = sector_y * sector_size;
                auto pos = worldToScreen(glm::vec2(x + (10 / scale), y + (10 / scale)));

                renderer.drawText(
                    sp::Rect(pos.x, pos.y, 0, 0),
                    getSectorName(glm::vec2(sector_x * sector_size + sub_sector_size, sector_y * sector_size + sub_sector_size)),
                    sp::Alignment::TopLeft,
                    sector_grid_style.size,
                    font,
                    subsector_grid_color
                );
            }
        }
    }

    for (int sector_x = sector_x_min; sector_x <= sector_x_max; sector_x++)
    {
        float x = sector_x * sector_size;
        renderer.drawLine(worldToScreen(glm::vec2(x, (sector_y_min - 1) * sector_size)), worldToScreen(glm::vec2(x, (sector_y_max + 1) * sector_size)), 1.0f, color);
    }
    for (int sector_y = sector_y_min; sector_y <= sector_y_max; sector_y++)
    {
        float y = sector_y * sector_size;
        renderer.drawLine(worldToScreen(glm::vec2((sector_x_min - 1) * sector_size, y)), worldToScreen(glm::vec2((sector_x_max + 1) * sector_size, y)), 1.0f, color);
    }

    int sub_sector_x_min = static_cast<int>(floor((view_position.x - (radar_screen_center.x - rect.position.x) / scale) / sub_sector_size)) + 1;
    int sub_sector_x_max = static_cast<int>(floor((view_position.x + (rect.position.x + rect.size.x - radar_screen_center.x) / scale) / sub_sector_size));
    int sub_sector_y_min = static_cast<int>(floor((view_position.y - (radar_screen_center.y - rect.position.y) / scale) / sub_sector_size)) + 1;
    int sub_sector_y_max = static_cast<int>(floor((view_position.y + (rect.position.y + rect.size.y - radar_screen_center.y) / scale) / sub_sector_size));

    for(int sector_x = sub_sector_x_min; sector_x <= sub_sector_x_max; sector_x++)
    {
        float x = sector_x * sub_sector_size;
        for(int sector_y = sub_sector_y_min; sector_y <= sub_sector_y_max; sector_y++)
        {
            float y = sector_y * sub_sector_size;
            renderer.drawPoint(worldToScreen(glm::vec2(x,y)), color);
        }
    }

    //We finish the rendering here, to make sure the sector grid lines are drawn below anything else.
    renderer.finish();
}

void GuiRadarView::drawNebulaBlockedAreas(sp::RenderTarget& renderer)
{
    auto transform = my_spaceship.getComponent<sp::Transform>();
    if (!transform) return;

    auto scan_center = transform->getPosition();
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    for (auto [entity, radarblock, block_transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        const glm::vec2 block_position = block_transform.getPosition();
        if (auto zone = entity.getComponent<Zone>(); zone && zone->hasShape())
        {
            if (pointInPolygonOrOnEdge(zone->outline, scan_center - block_position))
            {
                // Inside a nebula - everything is blocked out.
                renderer.fillRect(rect, glm::u8vec4(0, 0, 0, 255));
                break;
            }

            std::vector<glm::vec2> outline_world;
            outline_world.reserve(zone->outline.size());
            for (const auto& p : zone->outline)
                outline_world.push_back(block_position + p);

            std::vector<uint16_t> zone_triangles;
            const auto* triangles = &zone->triangles;
            if (triangles->size() != (zone->outline.size() - 2) * 3 || triangles->empty())
            {
                Triangulate::process(zone->outline, zone_triangles);
                triangles = &zone_triangles;
            }
            if (!triangles->empty())
            {
                std::vector<glm::vec2> outline_screen;
                outline_screen.reserve(outline_world.size());
                for (const auto& p : outline_world)
                    outline_screen.push_back(worldToScreen(p));
                renderer.drawTriangles(outline_screen, *triangles, glm::u8vec4(0, 0, 0, 255));
            }

            if (radarblock.behind)
            {
                const size_t count = outline_world.size();
                for (size_t i = 0; i < count; i++)
                {
                    const glm::vec2 a = outline_world[i];
                    const glm::vec2 b = outline_world[(i + 1) % count];
                    const glm::vec2 da = a - scan_center;
                    const glm::vec2 db = b - scan_center;
                    if (glm::length2(da) <= 0.0f || glm::length2(db) <= 0.0f) continue;
                    const glm::vec2 far_a = scan_center + glm::normalize(da) * distance * 3.0f;
                    const glm::vec2 far_b = scan_center + glm::normalize(db) * distance * 3.0f;
                    static const std::vector<uint16_t> quad_indices = {0, 1, 2, 0, 2, 3};
                    renderer.drawTriangles({
                        worldToScreen(a), worldToScreen(b),
                        worldToScreen(far_b), worldToScreen(far_a)
                    }, quad_indices, glm::u8vec4(0, 0, 0, 255));
                }
            }
            continue;
        }

        auto diff = block_position - scan_center;
        float diff_len = glm::length(diff);

        if (diff_len < radarblock.range + distance)
        {
            if (diff_len < radarblock.range)
            {
                // Inside a nebula - everything is blocked out.
                renderer.fillRect(rect, glm::u8vec4(0, 0, 0, 255));

                // Leave the loop here: there's no point adding more blocked areas.
                break;
            }
            else
            {
                float r = radarblock.range * scale;
                renderer.fillCircle(worldToScreen(block_position), r, glm::u8vec4(0, 0, 0, 255));

                if (radarblock.behind)
                {
                    float diff_angle = vec2ToAngle(diff);
                    float angle = glm::degrees(acosf(radarblock.range / diff_len));

                    auto pos_a = block_position - vec2FromAngle(diff_angle + angle) * radarblock.range;
                    auto pos_b = block_position - vec2FromAngle(diff_angle - angle) * radarblock.range;
                    auto pos_c = scan_center + glm::normalize(pos_a - scan_center) * distance * 3.0f;
                    auto pos_d = scan_center + glm::normalize(pos_b - scan_center) * distance * 3.0f;
                    auto pos_e = scan_center + diff / diff_len * distance * 3.0f;

                    renderer.drawTriangleStrip({worldToScreen(pos_a), worldToScreen(pos_b), worldToScreen(pos_c), worldToScreen(pos_d), worldToScreen(pos_e)}, glm::u8vec4(0, 0, 0, 255));
                }
            }
        }
    }

    // ship's short radar range is always visible.
    if (auto lrr = my_spaceship.getComponent<LongRangeRadar>())
    {
        float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

        auto short_range = lrr->short_range;
        if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
            short_range = sensorsScaleShortRange(short_range, sensors->getSystemEffectiveness());
        auto r = short_range * scale;
        renderer.fillCircle(worldToScreen(transform->getPosition()), r, glm::u8vec4{ 20, 20, 20, background_alpha });
    }
}

void GuiRadarView::drawGhostDots(sp::RenderTarget& renderer)
{
    auto& color = theme->getStyle("radar.ghost_dots")->get(getState()).color;
    for (unsigned int n=0; n<ghost_dots.size(); n++)
    {
        renderer.drawPoint(
            worldToScreen(ghost_dots[n].position),
            glm::u8vec4(color.r, color.g, color.b, color.a * std::max(((ghost_dots[n].end_of_life - engine->getElapsedTime()) / GhostDot::total_lifetime), 0.0f))
        );
    }
}

void GuiRadarView::drawWaypointSetForShip(sp::RenderTarget& renderer, Waypoints* waypoints, int set_id, const GuiThemeStyle* sprite_style, const GuiThemeStyle* bg_style, const GuiThemeStyle* text_style, bool show_route, const string& owner_label, glm::u8vec4 owner_label_color)
{
    const auto& waypoint_sprite = sprite_style->get(getState()).texture;
    const auto& waypoint_color = bg_style->get(getState()).color;
    const auto& waypoint_text_style = text_style->get(getState());
    auto font = waypoint_text_style.font;
    if (!font) font = bold_font;

    glm::vec2 radar_screen_center(rect.position.x + rect.size.x * 0.5f, rect.position.y + rect.size.y * 0.5f);

    // Draw route line if enabled
    if (show_route && waypoints->is_route[set_id - 1])
    {
        std::vector<Waypoints::Point*> set_points;

        for (auto& p : waypoints->waypoints)
            if (p.set_id == set_id) set_points.push_back(&p);

        std::sort(set_points.begin(), set_points.end(),
            [](auto* a, auto* b)
            {
                return a->id < b->id;
            }
        );
        glm::u8vec4 route_color(waypoint_color.r, waypoint_color.g, waypoint_color.b, waypoint_color.a / 2);
        for (size_t i = 1; i < set_points.size(); i++)
        {
            auto p0 = worldToScreen(set_points[i - 1]->position);
            auto p1 = worldToScreen(set_points[i]->position);
            renderer.drawLine(p0, p1, 1.0f, route_color);
        }
    }

    // Draw waypoint sprites
    for (auto& wp : waypoints->waypoints)
    {
        if (wp.set_id != set_id) continue;
        auto screen_position = worldToScreen(wp.position);

        glm::u8vec4 label_color = (owner_label_color.a != 0) ? owner_label_color : waypoint_text_style.color;
        renderer.drawSprite(waypoint_sprite, screen_position - glm::vec2(0, 10), 20, waypoint_color);
        renderer.drawText(sp::Rect(screen_position.x, screen_position.y - 10, 0, 0), string(wp.id), sp::Alignment::Center, 14, font, waypoint_text_style.color);
        if (!owner_label.empty())
            renderer.drawText(sp::Rect(screen_position.x, screen_position.y + 4.0f, 0.0f, 0.0f), owner_label, sp::Alignment::Center, 14, font, label_color);

        if (style != Rectangular && glm::length(screen_position - radar_screen_center) > std::min(rect.size.x, rect.size.y) * 0.5f)
        {
            screen_position = radar_screen_center + ((screen_position - radar_screen_center) / glm::length(screen_position - radar_screen_center) * std::min(rect.size.x, rect.size.y) * 0.4f);
            renderer.drawRotatedSprite(waypoint_sprite, screen_position, 20, vec2ToAngle(screen_position - radar_screen_center) - 90, waypoint_color);
            renderer.drawText(sp::Rect(screen_position.x, screen_position.y, 0, 0), string(wp.id), sp::Alignment::Center, 14, font, waypoint_text_style.color);
            if (!owner_label.empty())
                renderer.drawText(sp::Rect(screen_position.x, screen_position.y + 14.0f, 0.0f, 0.0f), owner_label, sp::Alignment::Center, 14, font, label_color);
        }
    }
}

void GuiRadarView::drawWaypoints(sp::RenderTarget& renderer)
{
    auto waypoints = my_spaceship.getComponent<Waypoints>();
    if (!waypoints) return;

    bool show_route = gameGlobalInfo && gameGlobalInfo->enable_waypoint_routes;
    int max_sets = (gameGlobalInfo && gameGlobalInfo->enable_multiple_waypoint_sets) ? Waypoints::MAX_SETS : 1;

    const GuiThemeStyle* bg_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_background_style,
        ship_waypoint_set2_background_style,
        ship_waypoint_set3_background_style,
        ship_waypoint_set4_background_style,
    };
    const GuiThemeStyle* sprite_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_style,
        ship_waypoint_set2_style,
        ship_waypoint_set3_style,
        ship_waypoint_set4_style,
    };
    const GuiThemeStyle* text_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_text_style,
        ship_waypoint_set2_text_style,
        ship_waypoint_set3_text_style,
        ship_waypoint_set4_text_style,
    };

    for (int s = 1; s <= max_sets; s++)
    {
        drawWaypointSetForShip(
            renderer,
            waypoints,
            s,
            sprite_styles[s - 1],
            bg_styles[s - 1],
            text_styles[s - 1],
            show_route,
            ""
        );
    }
}

void GuiRadarView::drawAllPlayerWaypoints(sp::RenderTarget& renderer)
{
    bool show_route = gameGlobalInfo && gameGlobalInfo->enable_waypoint_routes;
    int max_sets = (gameGlobalInfo && gameGlobalInfo->enable_multiple_waypoint_sets) ? Waypoints::MAX_SETS : 1;

    const GuiThemeStyle* bg_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_background_style,
        ship_waypoint_set2_background_style,
        ship_waypoint_set3_background_style,
        ship_waypoint_set4_background_style,
    };
    const GuiThemeStyle* sprite_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_style,
        ship_waypoint_set2_style,
        ship_waypoint_set3_style,
        ship_waypoint_set4_style,
    };
    const GuiThemeStyle* text_styles[Waypoints::MAX_SETS] = {
        ship_waypoint_text_style,
        ship_waypoint_set2_text_style,
        ship_waypoint_set3_text_style,
        ship_waypoint_set4_text_style,
    };

    constexpr glm::u8vec4 gm_owner_label_color{255, 255, 255, 208};
    for (auto [entity, waypoints, cs] : sp::ecs::Query<Waypoints, CallSign>())
    {
        for (int s = 1; s <= max_sets; s++)
        {
            drawWaypointSetForShip(
                renderer,
                &waypoints,
                s,
                sprite_styles[s - 1],
                bg_styles[s - 1],
                text_styles[s - 1],
                show_route,
                cs.callsign,
                gm_owner_label_color
            );
        }
    }
}

void GuiRadarView::drawRangeIndicators(sp::RenderTarget& renderer)
{
    if (range_indicator_step_size < 1.0f) return;

    glm::vec2 radar_screen_center(rect.position.x + rect.size.x * 0.5f, rect.position.y + rect.size.y * 0.5f);
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    const auto& range_indicators_style = radar_range_indicators_style->get(getState());

    // Fallback to radar font, then bold font
    auto font = range_indicators_style.font;
    if (!font)
    {
        font = radar_style->get(getState()).font;
        if (!font) font = bold_font;
    }
    const auto& color = range_indicators_style.color;

    for (float circle_size = range_indicator_step_size; circle_size < distance; circle_size += range_indicator_step_size)
    {
        const float s = circle_size * scale;
        renderer.drawCircleOutline(
            radar_screen_center,
            s,
            3.0f,
            glm::u8vec4(color.r, color.g, color.b, color.a / 2)
        );
        renderer.drawText(
            sp::Rect(radar_screen_center.x, radar_screen_center.y - s - 20, 0, 0),
            string(static_cast<int>(circle_size / 1000.0f + 0.1f)) + DISTANCE_UNIT_1K,
            sp::Alignment::Center,
            range_indicators_style.size,
            font,
            color
        );
    }
}

void GuiRadarView::drawTargetProjections(sp::RenderTarget& renderer)
{
    const float seconds_per_distance_tick = 5.0f;
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;
    const auto& color = theme->getStyle("radar.target_projections")->get(getState()).color;

    auto entity = target_projection_entity
        ? target_projection_entity
        : my_spaceship;
    auto transform = entity.getComponent<sp::Transform>();
    bool has_aim = missile_tube_controls || target_projection_manual_aim_func;

    if (transform && has_aim)
    {
        if (auto mounts = entity.getComponent<Mounts>())
        {
            for (auto& mount : mounts->mounts)
            {
                if (mount.type != MountType::MissileWeapon) continue;
                if (mount.state != MountState::Loaded) continue;
                auto fire_position = transform->getPosition() + rotateVec2(glm::vec2(mount.position), transform->getRotation());

                auto& registry = MissileWeaponDataRegistry::instance();
                float data_speed = registry.getSpeed(mount.type_loaded);
                float data_turnrate = registry.getTurnrate(mount.type_loaded);
                float data_lifetime = registry.getLifetime(mount.type_loaded);
                float fire_angle = mount.direction + (transform->getRotation());
                float missile_target_angle = fire_angle;

                if (data_turnrate > 0.0f)
                {
                    bool manual_aim = false;
                    float target_angle = 0.0f;

                    if (missile_tube_controls)
                    {
                        manual_aim = missile_tube_controls->getManualAim();
                        target_angle = missile_tube_controls->getMissileTargetAngle();
                    }
                    else if (target_projection_manual_aim_func)
                    {
                        manual_aim = target_projection_manual_aim_func();
                        if (target_projection_angle_func)
                            target_angle = target_projection_angle_func();
                    }

                    if (manual_aim)
                        missile_target_angle = target_angle;
                    else
                    {
                        sp::ecs::Entity target_entity;

                        if (auto tgt = entity.getComponent<MissileWeaponTarget>())
                            target_entity = tgt->entity;
                        else if (auto tgt = entity.getComponent<Target>())
                            target_entity = tgt->entity;

                        if (target_entity)
                        {
                            float firing_solution = MissileSystem::calculateFiringSolution(entity, mount, target_entity);
                            if (firing_solution != std::numeric_limits<float>::infinity())
                                missile_target_angle = firing_solution;
                        }
                    }
                }

                float angle_diff = angleDifference(missile_target_angle, fire_angle);
                float turn_radius = ((360.0f / data_turnrate) * data_speed) / (2.0f * float(M_PI));

                if (data_turnrate == 0.0f) turn_radius = 0.0f;

                float left_or_right = 90.0f;
                if (angle_diff > 0) left_or_right = -90.0f;

                auto turn_center = vec2FromAngle(fire_angle + left_or_right) * turn_radius;
                auto turn_exit = turn_center + vec2FromAngle(missile_target_angle - left_or_right) * turn_radius;

                float turn_distance = fabs(angle_diff) / 360.0f * (turn_radius * 2.0f * float(M_PI));
                float lifetime_after_turn = data_lifetime - turn_distance / data_speed;
                float length_after_turn = data_speed * lifetime_after_turn;

                std::vector<glm::vec2> missile_path;
                missile_path.push_back(worldToScreen(fire_position));

                for (int cnt = 0; cnt < 10; cnt++)
                    missile_path.push_back(worldToScreen(fire_position + (turn_center + vec2FromAngle(fire_angle - angle_diff / 10.0f * cnt - left_or_right) * turn_radius)));

                missile_path.push_back(worldToScreen(fire_position + turn_exit));
                missile_path.push_back(worldToScreen(fire_position + (turn_exit + vec2FromAngle(missile_target_angle) * length_after_turn)));
                renderer.drawLine(
                    missile_path,
                    1.0f,
                    glm::u8vec4(color.r, color.g, color.b, color.a / 2)
                );
                float offset = seconds_per_distance_tick * data_speed;

                for (int cnt = 0; cnt < floor(data_lifetime / seconds_per_distance_tick); cnt++)
                {
                    glm::vec2 p;
                    glm::vec2 n{};

                    if (offset < turn_distance)
                    {
                        n = vec2FromAngle(fire_angle - (angle_diff * offset / turn_distance) - left_or_right);
                        p = worldToScreen(fire_position + (turn_center + n * turn_radius));
                    }
                    else
                    {
                        p = worldToScreen(fire_position + (turn_exit + vec2FromAngle(missile_target_angle) * (offset - turn_distance)));
                        n = vec2FromAngle(missile_target_angle + 90.0f);
                    }

                    n = rotateVec2(n, -view_rotation);
                    n = glm::normalize(n);

                    renderer.drawLine(
                        p - glm::vec2(n.x, n.y) * 10.0f,
                        p + glm::vec2(n.x, n.y) * 10.0f,
                        2.0f,
                        color
                    );

                    offset += seconds_per_distance_tick * data_speed;
                }
            }
        }
    }

    if (targets)
    {
        for (auto obj : targets->getTargets())
        {
            auto physics = obj.getComponent<sp::Physics>();
            if (!physics || glm::length2(physics->getVelocity()) < 1.0f)
                continue;

            auto transform = obj.getComponent<sp::Transform>();
            if (!transform) continue;

            auto start = worldToScreen(transform->getPosition());
            renderer.drawLine(
                start,
                worldToScreen(transform->getPosition() + physics->getVelocity() * 60.0f),
                2.0f,
                glm::u8vec4(color.r, color.g, color.b, color.a / 2),
                glm::u8vec4(color.r, color.g, color.b, 0)
            );
            glm::vec2 n = glm::normalize(rotateVec2(glm::vec2(-physics->getVelocity().y, physics->getVelocity().x), -view_rotation)) * 10.0f;

            for (int cnt = 0; cnt < 5; cnt++)
            {
                auto p = rotateVec2(physics->getVelocity() * (seconds_per_distance_tick * (cnt + 1.0f) * scale), -view_rotation);
                renderer.drawLine(start + p + n, start + p - n, 2.0f, glm::u8vec4(color.r, color.g, color.b, color.a / 2 - cnt * 20));
            }
        }
    }
}

void GuiRadarView::drawMissileTubes(sp::RenderTarget& renderer)
{
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;
    auto entity = target_projection_entity ? target_projection_entity : my_spaceship;

    auto mounts = entity.getComponent<Mounts>();
    if (!mounts) return;

    auto transform = entity.getComponent<sp::Transform>();
    if (!transform) return;

    const auto& color = theme->getStyle("radar.missile_tubes")->get(getState()).color;

    for (auto& mount : mounts->mounts)
    {
        if (mount.type != MountType::MissileWeapon) continue;
        auto fire_position = transform->getPosition() + rotateVec2(glm::vec2(mount.position), transform->getRotation());
        auto fire_draw_position = worldToScreen(fire_position);

        float fire_angle = transform->getRotation() + mount.direction - view_rotation;

        renderer.drawLine(
            fire_draw_position,
            fire_draw_position + (vec2FromAngle(fire_angle) * 1000.0f * scale),
            2.0f,
            color,
            glm::u8vec4(color.r, color.g, color.b, 0)
        );
    }
}

void GuiRadarView::drawObjects(sp::RenderTarget& renderer)
{
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    sp::Bitset visible_objects;
    switch(fog_style)
    {
    case NoFogOfWar:
        for (auto [entity, transform] : sp::ecs::Query<sp::Transform>())
            visible_objects.set(entity.getIndex());
        break;
    case FriendlysShortRangeFogOfWar:
        // Reveal objects if they are within short-range radar range (or 5U) of
        // a friendly ship, station, or scan probe.

        // Continue only if the player's ship exists.
        if (!my_spaceship) return;

        // For each SpaceObject on the map...
        for (auto [entity, transform] : sp::ecs::Query<sp::Transform>())
        {
            // If the object can't hide in a nebula, it's considered visible.
            if (entity.hasComponent<NeverRadarBlocked>()) {
                visible_objects.set(entity.getIndex());
                continue;
            }

            // Consider the object only if it's friendly and shares short-range radar.
            // This check is duplicated in RelayScreen::onDraw.
            if (!entity.hasComponent<ShareShortRangeRadar>())
                continue;
            if (Faction::getRelation(my_spaceship, entity) != FactionRelation::Friendly)
                continue;

            // Set the radius to reveal as the entity's effective short-range
            // radar range (scaled by its Sensors system, or its owner's Sensors
            // system for entities without a LongRangeRadar such as scan probes).
            float r = getEffectiveShortRangeRadarRange(entity);

            // Query for objects within short-range radar/5U of this object.
            auto position = transform.getPosition();

            // For each of those objects, check if it is at least partially
            // inside the revealed radius. If so, reveal the object on the map.
            for (auto entity2 : sp::TransformQuery::queryArea(position - glm::vec2(r, r), position + glm::vec2(r, r)))
            {
                //TODO: This isn't great, as not everything will collision attached...
                auto trace = entity2.getComponent<RadarTrace>();
                float r2 = r + (trace ? trace->radius : 300.0f);
                if (auto t2 = entity2.getComponent<sp::Transform>())
                {
                    if (glm::length2(transform.getPosition() - t2->getPosition()) < r2*r2)
                        visible_objects.set(entity2.getIndex());
                }
            }
        }

        break;
    case NebulaFogOfWar:
        if (auto transform = my_spaceship.getComponent<sp::Transform>())
        {
            auto lrr = my_spaceship.getComponent<LongRangeRadar>();
            auto short_range = lrr ? lrr->short_range : 5000.0f;

            if (lrr)
            {
                if (auto sensors = my_spaceship.getComponent<SensorsSystem>())
                    short_range = sensorsScaleShortRange(short_range, sensors->getSystemEffectiveness());
            }

            for (auto [entity, t] : sp::ecs::Query<sp::Transform>())
            {
                if (RadarBlockSystem::isRadarBlockedFrom(transform->getPosition(), entity, short_range))
                    continue;
                visible_objects.set(entity.getIndex());
            }
        }
        break;
    }

    int flags = 0;
    if (long_range) flags |= RadarRenderSystem::FlagLongRange;
    else flags |= RadarRenderSystem::FlagShortRange;
    if (show_game_master_data) flags |= RadarRenderSystem::FlagGM;
    if (show_callsigns) flags |= RadarRenderSystem::FlagCallsigns;
    if (!show_shields) flags |= RadarRenderSystem::FlagHideShields;
    if (!show_beam_arcs) flags |= RadarRenderSystem::FlagHideBeamArcs;
    if (!show_ai_targets) flags |= RadarRenderSystem::FlagHideAITargets;

    glm::vec2 radar_screen_center = rect.center();

    RadarRenderSystem::render(renderer, radar_screen_center, scale, view_position, view_rotation, flags, visible_objects, radar_trace_opacity);
}

void GuiRadarView::drawTargets(sp::RenderTarget& renderer)
{
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    if (!targets) return;

    for (auto obj : targets->getTargets())
    {
        auto transform = obj.getComponent<sp::Transform>();
        if (!transform) continue;

        auto object_position_on_screen = worldToScreen(transform->getPosition());
        auto trace = obj.getComponent<RadarTrace>();
        float r = trace ? trace->radius * scale : 0.0f;
        sp::Rect object_rect(object_position_on_screen.x - r, object_position_on_screen.y - r, r * 2, r * 2);

        if (obj != my_spaceship && rect.overlaps(object_rect))
            renderer.drawSprite("redicule.png", object_position_on_screen, 48);
    }

    auto waypoints = my_spaceship.getComponent<Waypoints>();
    if (my_spaceship && waypoints && targets->getWaypointIndex() > -1)
    {
        if (auto waypoint_position = waypoints->get(targets->getWaypointIndex(), targets->getWaypointSetId()))
        {
            auto object_position_on_screen = worldToScreen(waypoint_position.value());

            renderer.drawSprite("redicule.png", object_position_on_screen - glm::vec2{0, 10}, 48);
        }
    }
}

void GuiRadarView::drawHeadingIndicators(sp::RenderTarget& renderer)
{
    auto radar_screen_center = rect.center();
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f;

    // If radar is 600-800px then tigs run every 20 degrees, small tigs every 5.
    // So if radar is 400-600x then the tigs should run every 45 degrees and smalls every 5.
    // If radar is <400px, tigs every 90, smalls every 10.
    unsigned int tig_interval = 20;
    unsigned int small_tig_interval = 5;

    if (scale >= 300.0f)
    {
        tig_interval = 20;
        small_tig_interval = 5;
    }
    else if (scale > 200.0f && scale <= 300.0f)
    {
        tig_interval = 45;
        small_tig_interval = 5;
    }
    else if (scale <= 200.0f)
    {
        tig_interval = 90;
        small_tig_interval = 10;
    }

    // Main radar tigs
    for (unsigned int n = 0; n < 360; n += tig_interval)
    {
        renderer.drawLine(
            radar_screen_center + vec2FromAngle(float(n) - 90 - view_rotation) * (scale - 20),
            radar_screen_center + vec2FromAngle(float(n) - 90 - view_rotation) * (scale - 40),
            2.0f,
            {255, 255, 255, 255}
        );
    }

    for (unsigned int n = 0; n < 360; n += small_tig_interval)
    {
        renderer.drawLine(
            radar_screen_center + vec2FromAngle(float(n) - 90 - view_rotation) * (scale - 20),
            radar_screen_center + vec2FromAngle(float(n) - 90 - view_rotation) * (scale - 30),
            1.0f,
            {255, 255, 255, 255}
        );
    }

    for (unsigned int n = 0; n < 360; n += tig_interval)
    {
        renderer.drawRotatedText(
            radar_screen_center + vec2FromAngle(float(n) - 90 - view_rotation) * (scale - 50),
            n - view_rotation,
            string(n),
            15.0f,
            main_font,
            {255, 255, 255, 255}
        );
    }
}

glm::vec2 GuiRadarView::worldToScreen(glm::vec2 world_position)
{
    glm::vec2 radar_screen_center = rect.center();
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    auto radar_position = rotateVec2((world_position - view_position) * scale, -view_rotation);
    return glm::vec2(radar_position.x, radar_position.y) + radar_screen_center;
}

glm::vec2 GuiRadarView::screenToWorld(glm::vec2 screen_position)
{
    glm::vec2 radar_screen_center = rect.center();
    float scale = std::min(rect.size.x, rect.size.y) / 2.0f / distance;

    glm::vec2 radar_position = rotateVec2((screen_position - radar_screen_center) / scale, view_rotation);
    return view_position + glm::vec2(radar_position.x, radar_position.y);
}

bool GuiRadarView::onMouseDown(sp::io::Pointer::Button button, glm::vec2 position, sp::io::Pointer::ID id)
{
    if (style == Circular || style == CircularMasked)
    {
        const float radius = std::min(rect.size.x, rect.size.y) * 0.5f;
        if (glm::length(position - getCenterPoint()) > radius) return false;
    }

    if (enable_gestures && button == sp::io::Pointer::Button::Touch)
    {
        gesture_tracker.fingerDown(id, position);
        if (gesture_tracker.isGestureActive())
        {
            gesture_was_active = true;
            gesture_start_distance = distance;
            gesture_start_pinch = gesture_tracker.getPinchDistance();
            gesture_prev_pinch = gesture_start_pinch;
            gesture_start_centroid = gesture_tracker.getCentroid();
            LOG(Debug, "[radarview] Gesture start: distance=", gesture_start_distance, " pinch=", gesture_start_pinch, " centroid=", gesture_start_centroid.x, ",", gesture_start_centroid.y);
        }
        else
        {
            if (mouse_down_func)
                mouse_down_func(button, screenToWorld(position));
        }

        return true;
    }

    if (!mouse_down_func && !mouse_drag_func && !mouse_up_func)
        return false;

    if (mouse_down_func)
        mouse_down_func(button, screenToWorld(position));

    return true;
}

void GuiRadarView::onMouseDrag(glm::vec2 position, sp::io::Pointer::ID id)
{
    if (enable_gestures && gesture_tracker.hasFinger(id))
    {
        gesture_tracker.fingerMove(id, position);

        if (gesture_tracker.isGestureActive())
        {
            float pinch = gesture_tracker.getPinchDistance();

            if (gesture_start_pinch > 0.0f)
            {
                float pinch_ratio = gesture_prev_pinch / pinch;
                float new_distance = distance * pinch_ratio;
                new_distance = std::clamp(new_distance, min_zoom_distance, max_zoom_distance);

                glm::vec2 world_before = screenToWorld(gesture_start_centroid);
                setDistance(new_distance);
                glm::vec2 world_after = screenToWorld(gesture_start_centroid);
                setViewPosition(getViewPosition() + world_before - world_after);

                gesture_prev_pinch = pinch;

                LOG(Debug, "[radarview] Pinch gesture: prev_pinch=", gesture_prev_pinch, " current_pinch=", pinch, " new_distance=", new_distance);
            }

            return;
        }

        if (!gesture_tracker.isGestureActive())
        {
            if (gesture_was_active)
            {
                gesture_was_active = false;
                if (mouse_down_func)
                    mouse_down_func(sp::io::Pointer::Button::Touch, screenToWorld(position));
            }

            if (mouse_drag_func) mouse_drag_func(screenToWorld(position));

            return;
        }
    }

    if (mouse_drag_func) mouse_drag_func(screenToWorld(position));
}

void GuiRadarView::onMouseUp(glm::vec2 position, sp::io::Pointer::ID id)
{
    if (enable_gestures && gesture_tracker.hasFinger(id))
    {
        bool was_gesture = gesture_tracker.isGestureActive();
        gesture_tracker.fingerUp(id);

        if (was_gesture && !gesture_tracker.isGestureActive())
        {
            gesture_start_pinch = 0.0f;
            gesture_prev_pinch = 0.0f;
            LOG(Debug, "[radarview] Gesture end");
        }

        if (gesture_tracker.getFingerCount() == 0)
        {
            if (!gesture_was_active && mouse_up_func)
                mouse_up_func(screenToWorld(position));
            gesture_was_active = false;
        }
        return;
    }

    if (mouse_up_func) mouse_up_func(screenToWorld(position));
}


bool GuiRadarView::onMouseWheelScroll(glm::vec2 position, float value)
{
    if (mouse_wheel_func)
    {
        mouse_wheel_func(value, position);
        return true;
    }

    return false;
}
