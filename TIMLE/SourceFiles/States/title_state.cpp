#include <SFML/Graphics/RenderWindow.hpp>

#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"
#include "Utils/utility.hpp"

#include "States/title_state.hpp"


TitleState::TitleState(StateStack& stack, Context context)
: State(stack, context)
, _showText(true)
, _textEffectTime(sf::Time::Zero)
{
    _backgroundSprite.setTexture(context.mTextures->get(Textures::ID::TitleScreen));

    _text.setFont(context.mFonts->get(Fonts::ID::Main));
    _text.setString(texts::ui("continue"));
    utils::centerOrigin(_text);
    _text.setPosition(GUI::logicalCenter);
}

void TitleState::draw()
{
    auto& window = *getContext().mWindow;
    GUI::drawBackground(window, _backgroundSprite);

    if (_showText)
    {
        window.draw(_text);
    }
}

bool TitleState::update(const sf::Time dt)
{
    _textEffectTime += dt;

    if (_textEffectTime >= sf::seconds(0.5f))
    {
        _showText = !_showText;
        _textEffectTime = sf::Time::Zero;
    }

    return true;
}

bool TitleState::handleEvent(const sf::Event& event)
{
    if (_prompt.handleEvent(event, *getContext().mWindow))
    {
        requestStackPop();
        requestStackPush(States::ID::Menu);
    }

    return true;
}
