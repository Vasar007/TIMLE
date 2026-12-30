#include <algorithm>

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Window/Event.hpp>

#include "Interface/layout.hpp"


sf::View GUI::uiView(sf::Vector2u pixels)
{
    sf::View view(logicalCenter, logicalSize);
    if (pixels.x && pixels.y)
    {
        const sf::Vector2f size(pixels);
        const float scale = std::min(size.x / logicalSize.x, size.y / logicalSize.y);
        const float width = logicalSize.x * scale / size.x;
        const float height = logicalSize.y * scale / size.y;
        view.setViewport({(1.f - width) / 2.f, (1.f - height) / 2.f, width, height});
    }
    return view;
}

std::optional<sf::Vector2f> GUI::uiPoint(const sf::RenderTarget& target, sf::Vector2i pixel)
{
    const auto view = uiView(target.getSize());
    if (!target.getViewport(view).contains(pixel))
    {
        return std::nullopt;
    }
    return target.mapPixelToCoords(pixel, view);
}

sf::View GUI::backgroundView(sf::Vector2u pixels, sf::Vector2f image)
{
    if (!pixels.x || !pixels.y)
    {
        return sf::View(image / 2.f, image);
    }
    const sf::Vector2f size(pixels);
    const float scale = std::max(size.x / image.x, size.y / image.y);
    return sf::View(image / 2.f, size / scale);
}

void GUI::drawBackground(sf::RenderTarget& target, const sf::Sprite& sprite)
{
    const auto bounds = sprite.getLocalBounds();
    target.setView(backgroundView(target.getSize(), {bounds.width, bounds.height}));
    target.draw(sprite);
    target.setView(uiView(target.getSize()));
}

bool GUI::ContinuePrompt::handleEvent(const sf::Event& event, const sf::RenderTarget& target)
{
    if (event.type == sf::Event::MouseLeft || event.type == sf::Event::Resized ||
        event.type == sf::Event::LostFocus)
    {
        _pressed = false;
    }
    if ((event.type == sf::Event::MouseButtonPressed || event.type == sf::Event::MouseButtonReleased)
        && event.mouseButton.button == sf::Mouse::Left)
    {
        const auto point = uiPoint(target, {event.mouseButton.x, event.mouseButton.y});
        const bool clicked = _pressed && point && event.type == sf::Event::MouseButtonReleased;
        _pressed = point && event.type == sf::Event::MouseButtonPressed;
        return clicked;
    }
    return event.type == sf::Event::KeyReleased;
}
