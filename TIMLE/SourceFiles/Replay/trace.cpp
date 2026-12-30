#include <array>
#include <ostream>

#include "States/dialog_state.hpp"
#include "States/game_state.hpp"
#include "States/state_stack.hpp"


void StateStack::writeTrace(std::ostream& out) const
{
    static constexpr std::array names{
        "None", "Title", "Menu", "Game", "Loading", "Pause", "Settings",
        "GameOver", "Dialog", "Choosing", "Titre", "ChangingSettings", "Transit"
    };

    out << " scenes=";
    for (const auto& entry : _stack)
    {
        out << '/' << names.at(static_cast<std::size_t>(entry.id));
    }
    for (const auto& entry : _stack)
    {
        entry.state->writeTrace(out);
    }
}

void GameState::writeTrace(std::ostream& out) const
{
    _world.writeTrace(out);
}

void DialogState::writeTrace(std::ostream& out) const
{
    out << " line=" << _textNumber << " choosing=" << _choosing;
}

void World::writeTrace(std::ostream& out) const
{
    const auto& hero = *_playerHero;
    const auto camera = _worldView.getCenter();
    out << " x=" << hero.x << " y=" << hero.y << " dx=" << hero.dx << " dy=" << hero.dy
        << " hp=" << hero.mHitpoints << " ground=" << hero.mOnGround
        << " facing=" << static_cast<int>(hero.mState) << " frame=" << hero.mCurrentFrame
        << " key=" << hero.mGotKey << " gate=" << hero.mActivatedGate
        << " end=" << hero.mIsRichedEnd << " shot=" << hero.mShooted
        << " camera=" << camera.x << ',' << camera.y
        << " door=" << (_playerInfo.mCanTransit ? _playerInfo.mNumberOfDoor.first : 0)
        << " contacts=";
    for (int id : _playerInfo.contacts)
    {
        out << id << ',';
    }
    out << " entities=" << _entities.size() << " health=";
    for (const auto& entity : _entities)
    {
        out << entity->mHitpoints << ',';
    }
    _worldContext.writeTrace(out);
}

void WorldContext::writeTrace(std::ostream& out) const
{
    if (const auto& shadow = _shadowBoss.mShadow)
    {
        out << " shadow=" << shadow->mHitpoints << ',' << shadow->x << ',' << shadow->y
            << ',' << _shadowBoss.mIsActive << ',' << shadow->summoning;
    }
    if (const auto& golem = _golemBoss.mGolem)
    {
        out << " golem=" << golem->mHitpoints << ',' << golem->x << ',' << golem->y
            << ',' << _golemBoss.mIsActive;
    }
}
