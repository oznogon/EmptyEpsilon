#include "zone.h"
#include "math/centerOfMass.h"
#include "math/triangulate.h"
#include <cmath>


bool Zone::hasShape() const
{
    return outline.size() >= 3 && std::abs(polygonArea(outline)) > 1e-4f;
}

void Zone::updateTriangles()
{
    // Re-initalize the zone radius cache and shape.
    radius = 1.0f;
    triangles.clear();

    // If there aren't any points, clear the shape.
    if (outline.empty()) return;

    // Place the label at the center of the outline. Very small outlines
    // don't have an area-based centroid yet.
    if (outline.size() >= 3)
    {
        label_offset = centerOfMass(outline);
    }
    else
    {
        label_offset = glm::vec2{0.0f, 0.0f};
        for (const auto& p : outline)
            label_offset += p;
        label_offset /= static_cast<float>(outline.size());
    }

    // Populate the shape and recalculate radius from outline points.
    for (auto p : outline)
    {
        p -= label_offset;
        radius = std::max(radius, glm::length(p));
    }

    // Re-triangulate the shape.
    Triangulate::process(outline, triangles);
}
