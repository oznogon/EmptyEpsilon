#include "systems/radarblock.h"
#include "components/radarblock.h"
#include "components/collision.h"
#include "components/zone.h"
#include "ecs/query.h"
#include "math/centerOfMass.h"
#include <glm/gtx/norm.hpp>


void RadarBlockSystem::renderOnRadar(sp::RenderTarget& renderer, sp::ecs::Entity e, glm::vec2 screen_position, float scale, float rotation, RadarBlock& component)
{
    if (auto zone = e.getComponent<Zone>(); zone && zone->hasShape())
    {
        std::vector<glm::vec2> outline_points;
        outline_points.reserve(zone->outline.size() + 1);
        for (auto p : zone->outline)
            outline_points.push_back(screen_position + rotateVec2(p * scale, -rotation));
        outline_points.push_back(outline_points[0]);
        renderer.drawLine(outline_points, 2.0f, glm::u8vec4(255, 255, 255, 64));
        return;
    }
    renderer.drawCircleOutline(screen_position, component.range * scale, 2.0, glm::u8vec4(255, 255, 255, 64));
}

bool RadarBlockSystem::inRadarBlock(glm::vec2 position)
{
    for(auto [entity, block, transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        if (auto zone = entity.getComponent<Zone>(); zone && zone->hasShape())
        {
            if (pointInPolygonOrOnEdge(zone->outline, position - transform.getPosition()))
                return true;
        }
        else if (glm::length2(position - transform.getPosition()) < block.range*block.range)
        {
            return true;
        }
    }
    return false;
}

bool RadarBlockSystem::isRadarBlockedFrom(glm::vec2 source, sp::ecs::Entity entity, float short_range)
{
    if (entity.hasComponent<NeverRadarBlocked>()) return false;
    auto et = entity.getComponent<sp::Transform>();
    if (!et) return false;

    auto startEndDiff = et->getPosition() - source;
    float startEndLength = glm::length(startEndDiff);
    if (startEndLength < short_range)
        return false;

    for(auto [block_entity, block, transform] : sp::ecs::Query<RadarBlock, sp::Transform>())
    {
        if (auto zone = block_entity.getComponent<Zone>(); zone && zone->hasShape())
        {
            const glm::vec2 local_source = source - transform.getPosition();
            const glm::vec2 local_target = et->getPosition() - transform.getPosition();
            if (block.behind)
            {
                if (segmentIntersectsPolygon(zone->outline, local_source, local_target))
                    return true;
            }
            else if (pointInPolygonOrOnEdge(zone->outline, local_source))
            {
                return true;
            }
            continue;
        }

        if (block.behind) {
            //Calculate point q, which is a point on the line start-end that is closest to n->getPosition
            float f = glm::dot(startEndDiff, transform.getPosition() - source) / startEndLength;
            if (f < 0.0f)
                f = 0.0f;
            if (f > startEndLength)
                f = startEndLength;
            auto q = source + startEndDiff / startEndLength * f;
            if (glm::length2(q - transform.getPosition()) < block.range*block.range)
                return true;
        } else {
            if (glm::length2(source - transform.getPosition()) < block.range*block.range)
                return true;
        }
    }
    return false;
}
