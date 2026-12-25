#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/vec2.hpp>
#include <glm/gtx/norm.hpp>

static inline float polygonArea(const std::vector<glm::vec2>& path)
{
    int size = static_cast<int>(path.size());
    // Don't bother with paths that aren't at least triangles.
    if (size < 3) return 0;

    float a = 0;
    for(int i=0, j=size-1; i<size; i++)
    {
        a += (path[j].x + path[i].x) * (path[j].y - path[i].y);
        j = i;
    }

    return a * -0.5f;
}

static inline glm::vec2 centerOfMass(const std::vector<glm::vec2>& path)
{
    float x = 0, y = 0;
    auto p0 = path[path.size() - 1];

    for (unsigned int n = 0; n < path.size(); n++)
    {
        auto p1 = path[n];

        auto p0x = p0.x - path[0].x;
        auto p0y = p0.y - path[0].y;
        auto p1x = p1.x - path[0].x;
        auto p1y = p1.y - path[0].y;

        float second_factor = ((p0x * p1y) - (p1x * p0y));

        x += (p0x + p1x) * second_factor;
        y += (p0y + p1y) * second_factor;
        p0 = p1;
    }

    float area = polygonArea(path);
    x = x / 6 / area + path[0].x;
    y = y / 6 / area + path[0].y;

    return glm::vec2(x, y);
}

// Check if we are inside the polygon. We do this by tracing from the point
// toward the negative X direction, and incrementing the counter with each line
// we cross. If we have an even number of crossings, then we aren't inside the
// polygon.
static inline bool insidePolygon(const std::vector<glm::vec2>& path, glm::vec2 point)
{
    if (path.size() < 1) return false;

    int crossings = 0;
    glm::ivec2 p = glm::ivec2(point);
    glm::ivec2 p0 = glm::ivec2(path[path.size()-1]);

    for (unsigned int n = 0; n < path.size(); n++)
    {
        glm::ivec2 p1 = glm::ivec2(path[n]);

        if ((p0.y >= p.y && p1.y < p.y) || (p1.y > p.y && p0.y <= p.y))
        {
            int64_t x = p0.x + (p1.x - p0.x) * (p.y - p0.y) / (p1.y - p0.y);
            if (x >= p.x) crossings++;
        }
        p0 = p1;
    }

    return (crossings % 2) == 1;
}

static inline float cross2D(glm::vec2 a, glm::vec2 b)
{
    return a.x * b.y - a.y * b.x;
}

static inline bool pointOnSegment(glm::vec2 point, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::length2(ab);
    if (len2 <= 0.0f) return glm::length2(point - a) <= 1e-6f;
    if (std::abs(cross2D(ab, point - a)) > 1e-4f * std::sqrt(len2)) return false;
    const float t = glm::dot(point - a, ab) / len2;
    return t >= -1e-4f && t <= 1.0f + 1e-4f;
}

static inline bool pointInPolygonOrOnEdge(const std::vector<glm::vec2>& path, glm::vec2 point)
{
    if (insidePolygon(path, point)) return true;
    if (path.empty()) return false;

    auto p0 = path[path.size() - 1];
    for (const auto& p1 : path)
    {
        if (pointOnSegment(point, p0, p1)) return true;
        p0 = p1;
    }
    return false;
}

static inline bool segmentsIntersect(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d)
{
    const float o1 = cross2D(b - a, c - a);
    const float o2 = cross2D(b - a, d - a);
    const float o3 = cross2D(d - c, a - c);
    const float o4 = cross2D(d - c, b - c);
    const float eps1 = 1e-4f * glm::length(b - a);
    const float eps2 = 1e-4f * glm::length(d - c);
    const int s1 = (o1 > eps1) - (o1 < -eps1);
    const int s2 = (o2 > eps1) - (o2 < -eps1);
    const int s3 = (o3 > eps2) - (o3 < -eps2);
    const int s4 = (o4 > eps2) - (o4 < -eps2);
    if (s1 * s2 < 0 && s3 * s4 < 0) return true;
    if (s1 == 0 && pointOnSegment(c, a, b)) return true;
    if (s2 == 0 && pointOnSegment(d, a, b)) return true;
    if (s3 == 0 && pointOnSegment(a, c, d)) return true;
    if (s4 == 0 && pointOnSegment(b, c, d)) return true;
    return false;
}

static inline bool segmentIntersectsPolygon(const std::vector<glm::vec2>& path, glm::vec2 a, glm::vec2 b)
{
    if (path.size() < 3) return false;
    if (pointInPolygonOrOnEdge(path, a) || pointInPolygonOrOnEdge(path, b)) return true;

    auto p0 = path[path.size() - 1];
    for (const auto& p1 : path)
    {
        if (segmentsIntersect(a, b, p0, p1)) return true;
        p0 = p1;
    }
    return false;
}

// Find the distance from a point to the closest position on the edge of a polygon.
static inline float distanceToEdge(const std::vector<glm::vec2>& path, glm::vec2 point)
{
    if (path.size() < 1) return 0.0f;

    auto p0 = path[path.size()-1];

    float min_dist2 = std::numeric_limits<float>::infinity();

    for (unsigned int n=0; n<path.size(); n++)
    {
        auto p1 = path[n];

        auto len2 = glm::length2(p1 - p0);
        if (len2 <= 0) continue;

        float t = std::clamp(glm::dot(point-p0, p1-p0) / len2, 0.0f, 1.0f);

        auto closest_pos = p0 + t * (p1 - p0);
        auto dist2 = glm::length2(closest_pos - point);
        if (dist2 < min_dist2) min_dist2 = dist2;

        p0 = p1;
    }

    return std::sqrt(min_dist2);
}
