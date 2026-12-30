#include <iostream>
#include <utility>

#include "Mechanics/texts.hpp"
#include "Player/checkpoints.hpp"
#include "States/game_state.hpp"


GameState::GameState(StateStack& stack, const Context context)
: State(stack, context)
, _world(*context.mWindow, *context.mTextures, *context.mFonts, *context.mSounds, 
         *context.mPlayerInfo, *context.mAudio, context.mCurrentSettings->mDebugMode,
         std::move(*context.mPendingLevel))
, _playerInfo(*context.mPlayerInfo)
{
    _playerInfo.setGameStatus(PlayerInfo::GameStatus::GameRunning);
}

void GameState::draw()
{
    _world.draw();
}

bool GameState::update(const sf::Time dt)
{
    _world.update(dt);

    if(!_world.hasAlivePlayer())
    {
        if (_playerInfo.mLivesCount == 0 || _playerInfo.isFigthWithBoss())
        {
            if (getContext().mAudio->isPlaying())
            {
                getContext().mAudio->stopAllMusics();
            }
            _playerInfo.setGameStatus(PlayerInfo::GameStatus::GameOver);
#ifdef TIMLE_DEVELOPER
            _checkpointAtEnd = checkpoint();
#endif
            requestStackPush(States::ID::GameOver);
        }
        else
        {
            _playerInfo.ressurectPlayer();
        }
        
    }
    else if(_world.hasPlayerReachedEnd())
    {
        if (getContext().mAudio->isPlaying())
        {
            getContext().mAudio->stopAllMusics();
        }

        if (_world.getLevelNumber() == 3)
        {
#ifndef TIMLE_DEVELOPER
            if (!checkpoints::clear(checkpoints::playerFile()))
            {
                std::cerr << "Could not remove the checkpoint after the ending.\n";
            }
#endif
            _playerInfo.setGameStatus(PlayerInfo::GameStatus::CampaignComplete);
            _playerInfo.showDialog(texts::catalog().select(_playerInfo, PlayerInfo::Ending));
            requestStackPush(States::ID::Dialog);
            return false;
        }
#ifndef TIMLE_DEVELOPER
        // Save the next entrance before the five-second level-complete screen.
        auto next = _playerInfo;
        next.advanceLevel();
        checkpoints::save(checkpoints::playerFile(), next, 0);
#endif
        _playerInfo.setGameStatus(PlayerInfo::GameStatus::LevelComplete);
#ifdef TIMLE_DEVELOPER
        _checkpointAtEnd = checkpoint();
#endif
        requestStackPush(States::ID::GameOver);
    }

    _world.handleEvent();

    if (_playerInfo.mDialogNumber != 0)
    {
        requestStackPush(States::ID::Dialog);
    }

    if (_playerInfo.getLevelNumber() != _world.getLevelNumber())
    {
        _playerInfo.setLevelNumber(_world.getLevelNumber());
    }

    if (_playerInfo.mTransiting)
    {
        _playerInfo.mTransiting = false;
        requestStackPush(States::ID::Transit);
    }

    return true;
}

bool GameState::handleEvent(const sf::Event& event)
{
    // Game input handling.
    _world.handleEvent();

    handlePauseEvent(event);

    return true;
}
