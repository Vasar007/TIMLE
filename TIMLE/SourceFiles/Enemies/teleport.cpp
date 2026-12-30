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

    // Join only touching or overlapping surfaces at the current foot height.
    float start = hero.left;
    float end = hero.left;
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

    left = std::max(left, start);
    right = std::min(right, end) - hero.width;
    if (hero.left < left || hero.left > right)
    {
        return hero.left;
    }

    const bool awayRight = hero.left >= soldier.left;
    for (bool toRight : {awayRight, !awayRight})
    {
        auto landing = hero;
        landing.left = toRight ? right : left;
        while (toRight ? landing.left > hero.left : landing.left < hero.left)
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
