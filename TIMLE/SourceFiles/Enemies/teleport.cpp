#include "Enemies/teleport.hpp"

#include <algorithm>


float teleport::destination(const sf::FloatRect& hero, const sf::FloatRect& soldier,
                            sf::Vector2u bounds, const std::vector<object>& objects,
                            const std::vector<sf::FloatRect>& barriers,
                            const std::vector<sf::FloatRect>& enemies)
{
    const float feet = hero.top + hero.height;
    if (hero.top < 0.f || feet > bounds.y)
    {
        return hero.left;
    }

    // Clip the whole path, including the space above both ends of the floor.
    constexpr float range = 160.f;
    float left = std::max(0.f, hero.left - range);
    float right = std::min(static_cast<float>(bounds.x), hero.left + hero.width + range);
    const auto block = [&](const sf::FloatRect& rect, bool lethal = false)
    {
        if ((rect.top < feet || (lethal && rect.top == feet)) && rect.top + rect.height > hero.top)
        {
            if (rect.left >= hero.left + hero.width)
            {
                right = std::min(right, rect.left);
            }
            else
            {
                left = std::max(left, rect.left + rect.width);
            }
        }
    };

    for (const auto& barrier : barriers)
    {
        block(barrier);
    }
    std::vector<sf::FloatRect> floors;
    for (const auto& obj : objects)
    {
        const auto& rect = obj.rect;
        if (rect.left >= right || rect.left + rect.width <= left)
        {
            continue;
        }
        if (obj.name == "solid" && rect.top == feet && rect.height > 0.f)
        {
            floors.push_back(rect);
        }
        else if (obj.name == "solid" || obj.name == "rock" || obj.name == "death" ||
                 obj.name == "boss" || obj.name == "end" || obj.name == "door" ||
                 obj.name == "dialogMessage")
        {
            block(rect, obj.name == "death");
        }
    }

    if (hero.left < left || hero.left + hero.width > right)
    {
        return hero.left;
    }

    // Either foot can overhang the edge. Start on the floor that supports the hero.
    const auto supportsHero = [&](const auto& floor)
    {
        return floor.left < hero.left + hero.width && floor.left + floor.width > hero.left;
    };
    const auto support = std::find_if(floors.begin(), floors.end(), supportsHero);
    if (support == floors.end())
    {
        return hero.left;
    }
    float start = support->left;
    float end = start + support->width;
    bool extended;
    do
    {
        extended = false;
        for (const auto& floor : floors)
        {
            const float edge = floor.left + floor.width;
            if (floor.left <= end && edge >= start && (floor.left < start || edge > end))
            {
                start = std::min(start, floor.left);
                end = std::max(end, edge);
                extended = true;
            }
        }
    } while (extended);

    // Two separate surfaces under the hero leave a gap in the path.
    for (const auto& floor : floors)
    {
        if (supportsHero(floor) && (floor.left < start || floor.left + floor.width > end))
        {
            return hero.left;
        }
    }

    left = std::max(left, start);
    right = std::min(right, end) - hero.width;
    constexpr float minimumMove = 16.f;
    const bool awayRight = hero.left >= soldier.left;
    for (bool toRight : {awayRight, !awayRight})
    {
        auto landing = hero;
        landing.left = toRight ? right : left;
        const float limit = toRight ? std::max(left, hero.left + minimumMove)
                                    : std::min(right, hero.left - minimumMove);
        while (toRight ? landing.left >= limit : landing.left <= limit)
        {
            if (landing.intersects(soldier))
            {
                break;
            }
            const auto occupied = std::find_if(enemies.begin(), enemies.end(),
                [&](const auto& enemy) { return landing.intersects(enemy); });
            if (occupied == enemies.end())
            {
                return landing.left;
            }
            landing.left = toRight ? occupied->left - hero.width : occupied->left + occupied->width;
        }
    }
    return hero.left;
}
