#pragma once

#include <optional>

#include <SFML/Graphics/View.hpp>


namespace sf
{
    class Event;
    class RenderTarget;
    class Sprite;
}

namespace GUI
{
    inline const sf::Vector2f logicalSize(1280.f, 720.f);
    inline const sf::Vector2f logicalCenter = logicalSize / 2.f;

    sf::View uiView(sf::Vector2u pixels);
    std::optional<sf::Vector2f> uiPoint(const sf::RenderTarget& target, sf::Vector2i pixel);
    sf::View backgroundView(sf::Vector2u pixels, sf::Vector2f image);
    void drawBackground(sf::RenderTarget& target, const sf::Sprite& sprite);

    class ContinuePrompt
    {
        public:
            bool handleEvent(const sf::Event& event, const sf::RenderTarget& target);

        private:
            bool _pressed = false;
    };
}
