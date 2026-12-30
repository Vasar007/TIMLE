#include <array>
#include <cstdint>
#include <ostream>

#include "States/choosing_state.hpp"
#include "States/dialog_state.hpp"
#include "States/game_state.hpp"
#include "States/state_stack.hpp"


namespace
{
    void writePose(std::ostream& out, const sf::Sprite& sprite)
    {
        const auto position = sprite.getPosition();
        const auto origin = sprite.getOrigin();
        const auto frame = sprite.getTextureRect();
        out << position.x << ',' << position.y << ',' << sprite.getScale().x
            << ',' << origin.x << ',' << origin.y << ',' << frame.left << ',' << frame.top
            << ',' << frame.width << ',' << frame.height;
    }
}

void PlayerInfo::noteContact(const Entity& actor, int damage)
{
    actorContacts.push_back({actor.mTypeID, actor.x, actor.y, damage});
}

void StateStack::resetForScene()
{
    clearStates();
    applyPendingChanges();
    // Reproduce the pending title push of a fresh command-line run.
    pushState(States::ID::Title);
}

GameState* StateStack::game() const
{
    for (const auto& entry : _stack)
    {
        if (entry.id == States::ID::Game)
        {
            return static_cast<GameState*>(entry.state.get());
        }
    }
    return nullptr;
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
    if (_currentLevelNumber == 3)
    {
        out << " lever=" << _playerInfo.mQuests.at(PlayerInfo::Quest::PulledLever)
            << " leverReady=" << nearLever()
            << " rune=" << _playerInfo.mQuests.at(PlayerInfo::Quest::FinalRune)
            << " kingDefeated=" << _playerInfo.mQuests.at(PlayerInfo::Quest::DefeatedKing)
            << " checkpoint=" << _playerInfo.mLastSavePoint.x << ',' << _playerInfo.mLastSavePoint.y;
    }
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

    out << " heroPose=";
    writePose(out, hero.mSprite);
    const auto view = getViewBounds();
    const auto battlefield = getBattlefieldBounds();
    out << " poses=";
    for (const auto& actor : _entities)
    {
        const auto type = actor->mTypeID;
        if ((type == Type::ID::Dwarf || type == Type::ID::DwarfArcher ||
             type == Type::ID::DwarvenCommander || type == Type::ID::DarkArcher ||
             type == Type::ID::MinotaurMage) &&
            (type == Type::ID::DarkArcher ? battlefield : view).intersects(actor->getRect()))
        {
            const auto body = actor->getBodyRect();
            out << static_cast<int>(type) << '@' << actor->mHitpoints << ','
                << body.left << ',' << body.top << ',' << body.width << ',' << body.height << ',';
            writePose(out, actor->mSprite);
            out << '|';
        }
    }
    if (!_guidedProjectiles.empty())
    {
        out << " magic=";
        for (const auto& arrow : _guidedProjectiles)
        {
            out << arrow->x << ',' << arrow->y << '|';
        }
    }
    out << " blood=";
    for (const auto& effect : _effects)
    {
        if (effect->type_ID == Type::ID::Bloodsplat && view.intersects(effect->get_rect()))
        {
            const auto bounds = effect->sprite.getGlobalBounds();
            out << bounds.left + bounds.width / 2.f << ',' << bounds.top + bounds.height / 2.f
                << ',' << static_cast<int>(effect->sprite.getColor().a) << '|';
        }
    }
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
