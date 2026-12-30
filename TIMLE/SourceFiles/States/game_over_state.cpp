#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Player/player.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"
#include "Utils/utility.hpp"

#include "States/game_over_state.hpp"


GameOverState::GameOverState(StateStack& stack, Context context)
: State(stack, context)
, _opacity(5)
, _elapsedTime(sf::Time::Zero)
, _playerInfo(*context.mPlayerInfo)
{
    const auto& font = context.mFonts->get(Fonts::ID::Main);
    const auto& windowSize = GUI::logicalSize;

    _gameOverText.setFont(font);
    if (context.mPlayerInfo->getGameStatus() == PlayerInfo::GameStatus::GameOver)
    {
        _gameOverText.setString(texts::ui("end.game"));
    }
    else
    {
        _gameOverText.setString(texts::ui("end.level"));
    }

    _gameOverText.setCharacterSize(70);
    utils::centerOrigin(_gameOverText);
    _gameOverText.setPosition(0.5f * windowSize.x, 0.4f * windowSize.y);
}

void GameOverState::draw()
{
    auto& window = *getContext().mWindow;
    window.setView(GUI::uiView(window.getSize()));

    // Create dark, semitransparent background.
    sf::RectangleShape backgroundShape(window.getView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, static_cast<sf::Uint8>(_opacity)));

    window.draw(backgroundShape);
    window.draw(_gameOverText);
}

bool GameOverState::update(const sf::Time dt)
{
    // Show state for 5 seconds, after return to menu or load next level.
    _elapsedTime += dt;
    if (_opacity < 255)
    {
        _opacity += 5;
    }

    _playerInfo.getPlayer()->dx = 0.f;
    _playerInfo.getPlayer()->dy = 0.f;
    _playerInfo.getPlayer()->mState = Player::State::Right;
    _playerInfo.getPlayer()->update(static_cast<float>(_elapsedTime.asMilliseconds()));

    if (_elapsedTime > sf::seconds(5))
    {
        _playerInfo.mShowedDialogs.clear();
        if (_playerInfo.getGameStatus() == PlayerInfo::GameStatus::LevelComplete)
        {
            _playerInfo.setLevelNumber(_playerInfo.getLevelNumber() + 1);

            requestStackPop();
            requestStackPop();
            requestStackPush(States::ID::Loading);
        }
        else
        {
            requestStateClear();
            requestStackPush(States::ID::Menu);
        }
    }

    return false;
}

bool GameOverState::handleEvent(const sf::Event&) noexcept
{
    return false;
}
