#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Interface/button.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"
#include "Utils/utility.hpp"

#include "States/pause_state.hpp"


PauseState::PauseState(StateStack& stack, Context context)
: State(stack, context)
, _playerInfo(*context.mPlayerInfo)
{
    const auto& font = context.mFonts->get(Fonts::ID::Main);
    const auto& windowSize = GUI::logicalSize;

    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    _pausedText.setFont(font);
    _pausedText.setString(texts::ui("pause.title"));
    _pausedText.setCharacterSize(70);
    utils::centerOrigin(_pausedText);
    _pausedText.setPosition(0.5f * windowSize.x, 0.4f * windowSize.y);

    auto returnButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                      *context.mSounds);
    returnButton->setPosition(0.5f * windowSize.x - 100.f, 0.4f * windowSize.y + 75.f);
    returnButton->setText(texts::ui("pause.resume"));
    returnButton->setCallback([this] ()
    {
        requestStackPop();
    });

    auto backToMenuButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                          *context.mSounds);
    backToMenuButton->setPosition(0.5f * windowSize.x - 100.f, 0.4f * windowSize.y + 125.f);
    backToMenuButton->setText(texts::ui("pause.menu"));
    backToMenuButton->setCallback([this] ()
    {
        _playerInfo.mDialogNumber = 0;
        _playerInfo.mChoosingNumber = 0;
        _playerInfo.mShowedDialogs.clear();
        _playerInfo.resetData();
        requestStateClear();
        requestStackPush(States::ID::Menu);
    });

    _guiContainer.pack(returnButton);
    _guiContainer.pack(backToMenuButton);
}

void PauseState::draw()
{
    auto& window = *getContext().mWindow;
    window.setView(GUI::uiView(window.getSize()));

    sf::RectangleShape backgroundShape(window.getView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, 150));

    window.draw(backgroundShape);
    window.draw(_pausedText);
    window.draw(_guiContainer);
}

bool PauseState::update(const sf::Time) noexcept
{
    return false;
}

bool PauseState::handleEvent(const sf::Event& event)
{
    if ((event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased) &&
        event.key.code == sf::Keyboard::Return)
    {
        _sound.play();
    }

    _guiContainer.handleEvent(event, *getContext().mWindow);
    return false;
}
