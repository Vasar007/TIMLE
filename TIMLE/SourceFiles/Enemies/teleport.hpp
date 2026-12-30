#pragma once

#include <vector>

#include "Interface/object.hpp"


namespace teleport
{
    class Charge
    {
        public:
            // World reports contact after the soldier moves. Count the following updates.
            bool advance(bool previousContact)
            {
                constexpr unsigned delay = 30;
                if (!previousContact)
                {
                    // A spent attack needs two clear updates. A partial charge cancels at once.
                    if (_ticks < delay || _wasClear)
                    {
                        _ticks = 0;
                    }
                    _wasClear = true;
                    return false;
                }
                _wasClear = false;
                return _ticks < delay && ++_ticks == delay;
            }

        private:
            unsigned _ticks = 0;
            bool _wasClear = false;
    };

    float destination(const sf::FloatRect& hero, const sf::FloatRect& soldier,
                      sf::Vector2u bounds, const std::vector<object>& objects,
                      const std::vector<sf::FloatRect>& barriers,
                      const std::vector<sf::FloatRect>& enemies);
}
