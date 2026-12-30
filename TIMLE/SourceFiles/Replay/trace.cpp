#include <array>
#include <cstdint>
#include <ostream>

#include "States/choosing_state.hpp"
#include "States/dialog_state.hpp"
#include "States/game_state.hpp"
#include "States/state_stack.hpp"


void PlayerInfo::noteContact(const Entity& actor, int damage)
{
    actorContacts.push_back({actor.mTypeID, actor.x, actor.y, damage});
}

void StateStack::writeTrace(std::ostream& out)
{
    static constexpr std::array names{
        "None", "Title", "Menu", "Game", "Loading", "Pause", "Settings",
        "GameOver", "Dialog", "Choosing", "Titre", "ChangingSettings", "Transit"
    };

    out << " changes=";
    if (_changes)
    {
        for (const auto& change : *_changes)
        {
            if (change.mAction == Action::Clear)
            {
                out << "clear,";
            }
            else
            {
                out << (change.mAction == Action::Push ? '+' : '-')
                    << names.at(static_cast<std::size_t>(change.mStateID)) << ',';
            }
        }
        _changes->clear();
    }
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

namespace
{
    // FNV-1a on UTF-8 keeps the trace independent of the window width and system locale.
    std::uint64_t textId(sf::String text)
    {
        text.replace("\n", " ");
        std::uint64_t hash = 14695981039346656037ULL;
        for (const auto byte : text.toUtf8())
        {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
        return hash;
    }
}

void DialogState::writeTrace(std::ostream& out) const
{
    out << " line=" << _conversation.lineNumber() << " choosing=" << _choosing
        << " speaker=" << _conversation.line().speaker
        << " text=" << textId(_talking.getString() + "|" + _text.getString());
}

void ChoosingState::writeTrace(std::ostream& out) const
{
    out << " choice=" << _playerInfo.mChoosingNumber << " question=" << textId(_text.getString());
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
    out << " hits=";
    for (const auto& hit : _playerInfo.actorContacts)
    {
        out << static_cast<int>(hit.type) << '@' << hit.x << ',' << hit.y << ':' << hit.damage << ',';
    }
    out << " entities=" << _entities.size() << " actors=";
    for (const auto& entity : _entities)
    {
        out << static_cast<int>(entity->mTypeID) << '@' << entity->x << ',' << entity->y
            << ':' << entity->mHitpoints << ',';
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
