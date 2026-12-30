#include <stdexcept>

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Interface/button.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"

#include "States/choosing_state.hpp"


ChoosingState::ChoosingState(StateStack& stack, Context context)
: State(stack, context)
, _playerInfo(*context.mPlayerInfo)
{
    // Define some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    _text.setFont(context.mFonts->get(Fonts::ID::Main));
    _text.setCharacterSize(24);
    _text.setFillColor(sf::Color::White);

    const auto& choice = texts::catalog().choice(_playerInfo.mChoosingNumber);
    _text.setString(choice.question);

    const auto options = choice.available(_playerInfo);
    float y = windowCenter.y + windowSize.y / 2.f - 207.f - 50.f * static_cast<float>(options.size() - 1);
    _text.setPosition(windowCenter.x - 200.f, windowCenter.y);
    const auto bounds = _text.getGlobalBounds();
    if (bounds.left + bounds.width > windowSize.x - 20.f || bounds.top + bounds.height > y)
    {
        throw std::runtime_error("dialogs.xml: Shorten the question in choice " +
                                 std::to_string(_playerInfo.mChoosingNumber));
    }
    for (const auto& option : options)
    {
        auto button = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                    *context.mSounds);
        button->setPosition(windowCenter.x + windowSize.x / 2.f - 220.f, y);
        if (!button->setText(option.label))
        {
            throw std::runtime_error("dialogs.xml: Shorten the answer in choice " +
                                     std::to_string(_playerInfo.mChoosingNumber));
        }
        button->setCallback([this, solution = choice.solution, value = option.value]
        {
            _playerInfo.mChosenSolution.at(solution) = value;
            requestStackPop();
        });
        _guiContainer.pack(button);
        y += 50.f;
    }
}

void ChoosingState::draw()
{
    auto& window = *getContext().mWindow;
    window.setView(GUI::uiView(window.getSize()));

    sf::RectangleShape backgroundShape(window.getView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, 150));

    window.draw(backgroundShape);

    window.draw(_text);
    window.draw(_guiContainer);
}

bool ChoosingState::update(const sf::Time) noexcept
{
    return false;
}

bool ChoosingState::handleEvent(const sf::Event& event)
{
    if (handlePauseEvent(event))
    {
        return false;
    }

    if ((event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased) &&
        event.key.code == sf::Keyboard::Return)
    {
        _sound.play();
    }

    _guiContainer.handleEvent(event, *getContext().mWindow);
    return false;
}
