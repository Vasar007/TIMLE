#pragma once

#include <vector>

#include "Interface/object.hpp"


namespace teleport
{
    class Charge
    {
        unsigned _ticks = 0;

    public:
        // World reports contact after the soldier moves. Count the following updates.
        bool advance(bool previousContact)
        {
            constexpr unsigned delay = 30;
            if (!previousContact)
            {
                _ticks = 0;
                return false;
            }
            return _ticks < delay && ++_ticks == delay;
        }
    };

    float destination(const sf::FloatRect& hero, const sf::FloatRect& soldier,
                      sf::Vector2u bounds, const std::vector<object>& objects,
                      const std::vector<sf::FloatRect>& barriers,
                      const std::vector<sf::FloatRect>& enemies);
}
