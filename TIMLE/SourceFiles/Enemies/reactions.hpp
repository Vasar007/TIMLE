#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include "Interface/object.hpp"


namespace reactions
{
    // Keep the reach of the old ten 30-pixel sight probes in every direction.
    inline constexpr float mageRadius = 300.f;

    inline bool mageSees(sf::Vector2f mage, sf::Vector2f hero)
    {
        const auto offset = hero - mage;
        return offset.x * offset.x + offset.y * offset.y <= mageRadius * mageRadius;
    }

    inline bool nearby(const sf::FloatRect& from, const sf::FloatRect& to,
                       const std::vector<object>& objects)
    {
        // Calls and pursuit reach ten tiles along a floor and one tile up or down.
        const float x = from.left + from.width / 2.f;
        const float target = to.left + to.width / 2.f;
        if (std::abs(target - x) > 160.f ||
            std::abs((from.top + from.height) - (to.top + to.height)) > 16.f)
        {
            return false;
        }

        const float y = std::max(from.top, to.top);
        const float bottom = std::min(from.top + from.height, to.top + to.height);
        const sf::FloatRect path(std::min(x, target), y, std::abs(target - x), bottom - y);
        return std::none_of(objects.begin(), objects.end(), [&](const object& obstacle)
        {
            return obstacle.name == "solid" && path.intersects(obstacle.rect);
        });
    }

    inline bool canStartChase(const sf::FloatRect& body, const std::vector<sf::FloatRect>& solids)
    {
        const float center = body.left + body.width / 2.f;
        const float feet = body.top + body.height;
        return std::any_of(solids.begin(), solids.end(), [center, feet](const auto& rect)
        {
            return rect.top == feet && rect.contains(center, feet);
        });
    }

    // The patrol floor bounds the descent. Solids are in left-to-right order.
    inline std::optional<float> nextFeet(const sf::FloatRect& body, float nextX, float floor,
                                         float tile, const std::vector<sf::FloatRect>& solids)
    {
        const float feet = body.top + body.height;
        // The ground must be continuous from the center to the advancing foot.
        const float center = body.left + body.width / 2.f;
        float support = nextX > body.left ? center : nextX;
        const float end = nextX > body.left ? nextX + body.width : center;
        float landing = floor;
        bool grounded = false;
        for (const auto& block : solids)
        {
            const float right = block.left + block.width;
            if (std::abs(block.top - feet) > tile || block.top > floor)
            {
                continue;
            }
            if (block.top == feet && right > body.left && block.left < body.left + body.width)
            {
                grounded = true;
            }
            if (block.left <= support)
            {
                support = std::max(support, right);
            }
            if (right > nextX && block.left < nextX + body.width)
            {
                landing = std::min(landing, block.top);
            }
        }
        if (!grounded || support < end || landing - feet > tile)
        {
            return std::nullopt;
        }

        // Test the lift at the old position, then sweep the raised body across the step.
        const float top = std::min(feet, landing) - body.height;
        const sf::FloatRect sweep(std::min(body.left, nextX), top,
                                  body.width + std::abs(nextX - body.left), body.height);
        for (const auto& block : solids)
        {
            if (sweep.intersects(block))
            {
                return std::nullopt;
            }
        }
        return landing;
    }
}
