#include <stdexcept>
#include <string>

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Interface/button.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"

#include "States/dialog_state.hpp"


DialogState::DialogState(StateStack& stack, Context context)
: State(stack, context)
, _conversation(texts::catalog().dialog(context.mPlayerInfo->getLevelNumber(),
                                      context.mPlayerInfo->mDialogNumber))
, _texture(context.mTextures->get(Textures::ID::DialogBox))
, _playerInfo(*context.mPlayerInfo)
{
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    _talking.setFont(context.mFonts->get(Fonts::ID::Main));
    _talking.setCharacterSize(24);

    _text.setFont(context.mFonts->get(Fonts::ID::Main));
    _text.setFillColor(sf::Color::Black);
    _sprite.setTexture(_texture);

    _sprite.setScale(windowSize.x / _sprite.getLocalBounds().width, 1.5f);

    setText();

    auto nextButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                    *context.mSounds);
    nextButton->setPosition(windowCenter.x + windowSize.x / 2.f - 220.f, 
                            windowCenter.y + windowSize.y / 2.f - 107.f);
    nextButton->setText(texts::ui("dialog.next"));
    nextButton->setCallback([this] { advance(false); });
    _guiContainer.pack(nextButton);

    auto skipButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                    *context.mSounds);
    skipButton->setPosition(windowCenter.x + windowSize.x / 2.f - 220.f, 
                            windowCenter.y + windowSize.y / 2.f - 57.f);
    skipButton->setText(texts::ui("dialog.skip"));
    skipButton->setCallback([this] { advance(true); });
    _guiContainer.pack(skipButton);
}

void DialogState::advance(bool skip)
{
    switch (_conversation.advance(_playerInfo, skip))
    {
        case texts::Conversation::Result::Line:
            _choosing = false;
            setText();
            break;
        case texts::Conversation::Result::Choice:
            _choosing = true;
            setText();
            requestStackPush(States::ID::Choosing);
            break;
        case texts::Conversation::Result::End:
            if (_playerInfo.getGameStatus() == PlayerInfo::GameStatus::CampaignComplete)
            {
                _playerInfo.resetData();
                requestStateClear();
                requestStackPush(States::ID::Menu);
            }
            else
            {
                requestStackPop();
            }
            break;
    }
}

void DialogState::setText()
{
    const auto& line = _conversation.line();
    _talking.setString(line.name);
    const auto box = _sprite.getGlobalBounds();
    // Leave room for the buttons on the right and the inset on each side.
    const float width = box.width - 260.f;
    constexpr unsigned minimumSize = 14;
    for (unsigned size = 18; size >= minimumSize; --size)
    {
        _text.setCharacterSize(size);
        sf::String wrapped = line.text;
        std::size_t start = 0;
        std::size_t space = sf::String::InvalidPos;
        for (std::size_t end = 0; end <= wrapped.getSize(); ++end)
        {
            if (end < wrapped.getSize() && wrapped[end] != ' ')
            {
                continue;
            }
            _text.setString(wrapped.substring(start, end - start));
            const auto row = _text.getLocalBounds();
            if (space != sf::String::InvalidPos && row.left + row.width > width)
            {
                wrapped[space] = '\n';
                start = space + 1;
            }
            space = end;
        }
        _text.setString(wrapped);
        const auto bounds = _text.getLocalBounds();
        if (bounds.left + bounds.width <= width && bounds.top + bounds.height <= box.height - 15.f)
        {
            return;
        }
    }
    throw std::runtime_error("dialogs.xml: Text does not fit in dialog " +
                             std::to_string(_playerInfo.mDialogNumber) + " on level " +
                             std::to_string(_playerInfo.getLevelNumber()) +
                             ". Split the text into shorter lines.");
}

void DialogState::draw()
{
    auto& window = *getContext().mWindow;
    window.setView(GUI::uiView(window.getSize()));

    const auto& center = window.getView().getCenter();
    const auto& size = window.getView().getSize();

    _text.setPosition(center.x - size.x / 2.f + 20.f,
                      center.y + size.y / 2.f - _sprite.getGlobalBounds().height + 10.f);
    _talking.setPosition(center.x - size.x / 2.f + 20.f,
                         center.y + size.y / 2.f - _sprite.getGlobalBounds().height - 30.f);
    _sprite.setPosition(center.x - size.x / 2.f,
                        center.y + size.y / 2.f - _sprite.getGlobalBounds().height);

    sf::RectangleShape backgroundShape(window.getView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, 150));

    window.draw(backgroundShape);

    window.draw(_sprite);
    window.draw(_text);
    window.draw(_talking);
    window.draw(_guiContainer);
}

bool DialogState::update(const sf::Time) noexcept
{
    return false;
}

bool DialogState::handleEvent(const sf::Event& event)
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
