#pragma once

#include <SFML/Audio/Sound.hpp>
#include <SFML/Graphics/Text.hpp>

#include "Interface/container.hpp"
#include "Player/player_info.hpp"
#include "States/state.hpp"


class ChoosingState final : public State
{
private:
    sf::Text                _text;
    GUI::Container          _guiContainer;
    sf::Sound               _sound;

    PlayerInfo&             _playerInfo;


public:
    ChoosingState(StateStack& stack, Context context);

#ifdef TIMLE_DEVELOPER
    void writeTrace(std::ostream& out) const override;
#endif
    void draw() override;
    bool update(const sf::Time dt) noexcept override;
    bool handleEvent(const sf::Event& event) override;
};
