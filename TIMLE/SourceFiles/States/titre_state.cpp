#include <SFML/Graphics/RenderWindow.hpp>

#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"
#include "Utils/utility.hpp"

#include "States/titre_state.hpp"


TitreState::TitreState(StateStack& stack, Context context)
: State(stack, context)
, _textEffectTime(sf::Time::Zero)
, _textAppearenceTime(sf::Time::Zero)
{
    _backgroundSprite.setTexture(context.mTextures->get(Textures::ID::TitleScreen));

    _text.setFont(context.mFonts->get(Fonts::ID::Main));
    _text.setString(sf::String("\t\t\t\t\t\t\t\t\t") + texts::ui("credits.studio") + "\n" +
                    texts::ui("credits.authors") + "\n" + texts::ui("credits.first") + "\n" +
                    texts::ui("credits.second") + "\n" + texts::ui("credits.third") +
                    "\n\n\n\n\n\n\n" + texts::ui("continue"));
    setText();
    utils::centerOrigin(_text);
    _text.setPosition(GUI::logicalCenter + sf::Vector2f(0.f, 350.f));
    _text.setOutlineColor(sf::Color::Black);
}

void TitreState::draw()
{
    auto& window = *getContext().mWindow;
    GUI::drawBackground(window, _backgroundSprite);

    window.draw(_text);
}

bool TitreState::update(const sf::Time dt)
{
    _textEffectTime += dt;
    _textAppearenceTime += dt;

    if (_textEffectTime >= sf::seconds(0.01f))
    {
        _text.setPosition(_text.getPosition().x, _text.getPosition().y - 
                          static_cast<float>(_textEffectTime.asSeconds()) * 100.f);
        _textEffectTime = sf::Time::Zero;
    }

    if (_textAppearenceTime > sf::seconds(10.f))
    {
        requestStackPop();
        requestStackPush(States::ID::Menu);
    }

    return true;
}

bool TitreState::handleEvent(const sf::Event& event)
{
    if (_prompt.handleEvent(event, *getContext().mWindow))
    {
        requestStackPop();
        requestStackPush(States::ID::Menu);
    }

    return true;
}

void TitreState::setText()
{
    sf::String text = _text.getString();
    for (std::size_t i = 0; i < text.getSize(); ++i)
    {
        if (i % static_cast<int>(_backgroundSprite.getGlobalBounds().width /
            (_text.getCharacterSize() - 5.f)) == 0 && i > 0)
        {
            //text.insert(i, "\n");
        }
    }
    _text.setString(text);
}
