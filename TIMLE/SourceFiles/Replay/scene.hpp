#pragma once

#include <optional>
#include <string_view>

#include <SFML/System/Vector2.hpp>


class level;
class PlayerInfo;

namespace replay
{
    class Scene
    {
        public:
            explicit Scene(std::string_view spec);
            void start(PlayerInfo& player) const;
            sf::Vector2f landing(const level& map, sf::Vector2f start,
                                 sf::Vector2f size) const;

        private:
            unsigned int _level;
            std::optional<int> _object;
            std::optional<sf::Vector2f> _position;
            bool _commander = false;
            bool _heinrich = false;
            bool _golem = false;
    };
}
