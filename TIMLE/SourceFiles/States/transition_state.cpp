#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Mechanics/resource_holder.hpp"
#include "Player/player.hpp"
#include "Utils/utility.hpp"

#include "States/transition_state.hpp"


TransitionState::TransitionState(StateStack& stack, Context context)
: State(stack, context)
, _opacity(5)
, _appearence(false)
, _elapsedTime(sf::Time::Zero)
, _playerInfo(*context.mPlayerInfo)
{
}

void TransitionState::draw()
{
    auto& window = *getContext().mWindow;

    if (!_appearence)
    {
        window.setView(window.getDefaultView());
    }

    // Create dark, semitransparent background.
    sf::RectangleShape backgroundShape(window.getDefaultView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, static_cast<sf::Uint8>(_opacity)));

    window.draw(backgroundShape);
}

bool TransitionState::update(const sf::Time dt)
{
    // Show state for 5 seconds, after move hero to transit position.
    _elapsedTime += dt;
    if (!_appearence && _opacity < 255)
    {
        _opacity += 5;
    }

    _playerInfo.getPlayer()->mSpeed = 0.f;
    _playerInfo.getPlayer()->dx = 0.f;
    _playerInfo.getPlayer()->dy = 0.f;

    if (!_appearence && _elapsedTime > sf::seconds(1))
    {
        _appearence = true;
        _playerInfo.getPlayer()->x = _playerInfo.mTransitPos.first;
        _playerInfo.getPlayer()->y = _playerInfo.mTransitPos.second;
        _playerInfo.getPlayer()->update(static_cast<float>(_elapsedTime.asMilliseconds()));

    }
    else if (_appearence)
    {
        _playerInfo.mDoTransit = false;
        requestStackPop();
    }

    return true;
}

bool TransitionState::handleEvent(const sf::Event&) noexcept
{
    return false;
}
