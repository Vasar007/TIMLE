#pragma once

#include <bitset>
#include <vector>

#include <SFML/Window/Event.hpp>


struct GameInput
{
    std::bitset<sf::Keyboard::KeyCount> held;
    std::vector<sf::Event> events;
};
