#pragma once

#include <algorithm>
#include <vector>

#include "Interface/object.hpp"


namespace movement
{
    inline bool canStepOnto(const sf::FloatRect& body, float previousX,
                            const object& target, const std::vector<object>& obstacles)
    {
        // The stair entrances in level 3 rise 7 pixels. A ledge in level 2 rises 10.
        constexpr float maxRise = 7.f;
        const auto& step = target.rect;
        const float feet = body.top + body.height;
        const float rise = feet - step.top;
        if (rise <= 0.f || rise > maxRise)
        {
            return false;
        }

        const bool right = target.name == "stair" ? target.type == "right" : body.left > previousX;
        float edge = right ? step.left : step.left + step.width;

        // The raised body must fit both before and after the horizontal move.
        const float left = std::min(previousX, body.left);
        const sf::FloatRect path(left, step.top - body.height,
                                 body.width + (std::max(previousX, body.left) - left), body.height);
        bool joinedTread = false;
        float support = right ? previousX : previousX + body.width;
        for (const auto& obstacle : obstacles)
        {
            const auto& rect = obstacle.rect;
            if ((obstacle.name == "solid" || obstacle.name == "rock") && path.intersects(rect))
            {
                return false;
            }

            // A one-way tread supports the feet but never blocks the head.
            if (obstacle.name != "solid" && obstacle.name != "stair")
            {
                continue;
            }

            // Overlapping rectangles can describe the same landing in either order.
            const float end = rect.left + rect.width;
            if (rect.top == step.top && body.intersects(rect))
            {
                edge = right ? std::min(edge, rect.left) : std::max(edge, end);
            }
            if (rect.top == feet && rect.left < previousX + body.width && end > previousX)
            {
                // A turn during descent can put the leading foot inside the next tread.
                const bool landing = obstacle.name == "solid" && rect.width >= body.width;
                if (target.name == "stair" && (landing || (obstacle.name == "stair" && target.type == obstacle.type)) &&
                    (right ? end == step.left : rect.left == step.left + step.width))
                {
                    joinedTread = true;
                }
                support = right ? std::max(support, end) : std::min(support, rect.left);
            }
        }

        // A wide body can overlap both sides of a gap. The floors must meet.
        if (joinedTread)
        {
            return true;
        }
        return right ? previousX + body.width <= edge && support >= edge
                     : previousX >= edge && support <= edge;
    }
}
