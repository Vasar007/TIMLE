#pragma once

#include <SFML/Audio/Sound.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Text.hpp>

#include "Interface/container.hpp"
#include "Mechanics/texts.hpp"
#include "States/state.hpp"


class DialogState final : public State
{
    private:
        texts::Conversation     _conversation;
        bool                    _choosing = false;

        sf::Texture             _texture;
        sf::Sprite              _sprite;
        sf::Text                _text;
        sf::Text                _talking;
        GUI::Container          _guiContainer;
        sf::Sound               _sound;

        PlayerInfo&             _playerInfo;


        void advance(bool skip);
        void setText();

    public:
             DialogState(StateStack& stack, Context context);

#ifdef TIMLE_DEVELOPER
        void writeTrace(std::ostream& out) const override;
#endif
        void draw() override;
        bool update(const sf::Time dt) noexcept override;
        bool handleEvent(const sf::Event& event) override;
};
