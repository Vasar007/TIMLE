#include <algorithm>
#include <iterator>

#include "player_info.hpp"


const std::map<PlayerInfo::Quest, bool> PlayerInfo::_defaultQuestValues{
    { Quest::TalkWithOswald,        false },
    { Quest::KillDwarvenCommanderM, false },
    { Quest::TalkWithHeinrich,      false },
    { Quest::FightGolemDark,        false },
    { Quest::KillGolemDark,         false },
    { Quest::FightShadow,           false },
    { Quest::KillShadow,            false }
};
const std::map<PlayerInfo::Solution, std::size_t> PlayerInfo::_defaultSolutionValues{
    { Solution::LootKnightAndDwarven, 0 },
    { Solution::InteractWithGolem,    0 }
};

PlayerInfo::PlayerInfo()
: _keyBinding{ { sf::Keyboard::Left,  PlayerInfo::Action::MoveLeft },
               { sf::Keyboard::Right, PlayerInfo::Action::MoveRight },
               { sf::Keyboard::Up,    PlayerInfo::Action::MoveUp },
               { sf::Keyboard::Down,  PlayerInfo::Action::MoveDown },
               { sf::Keyboard::Space, PlayerInfo::Action::Fire },
               { sf::Keyboard::M,     PlayerInfo::Action::LaunchMissile },
               { sf::Keyboard::E,     PlayerInfo::Action::UseDoor }
}
, _currentGameStatus(PlayerInfo::GameStatus::GameRunning)
, _currentLevelNumber(1)
, _player(nullptr)
, mDialogNumber(0)
, mChoosingNumber(0)
, mChosenSolution(_defaultSolutionValues)
, mQuests(_defaultQuestValues)
, mLoaded(false)
, mLivesCount(3)
, mLastSavePoint(0.f, 0.f)
, mCanRessurect(false)
, mCanTransit(false)
, mNeedTransit(false)
, mDoTransit(false)
, mTransiting(false)
, mNumberOfDoor()
{
    // Set initial action bindings.
    initializeActions();

    // Assign all categories to player's hero
    //FOREACH(auto& pair, mActionBinding)
    //    pair.second.category = Category::PlayerHero;
}

void PlayerInfo::showDialog(const std::size_t number)
{
    if (const auto it = std::find(std::begin(mShowedDialogs), std::end(mShowedDialogs), number);
        it == std::end(mShowedDialogs))
    {
        mDialogNumber = number;
        mShowedDialogs.push_back(number);
    }
}

void PlayerInfo::assignKey(const Action action, const sf::Keyboard::Key key)
{
    // Remove all keys that already map to action.
    for (auto it = std::begin(_keyBinding); it != std::end(_keyBinding);)
    {
        if (it->second == action)
        {
            it = _keyBinding.erase(it);
        }
        else
        {
            ++it;
        }
    }

    // Insert new binding.
    _keyBinding.emplace(key, action);
}

sf::Keyboard::Key PlayerInfo::getAssignedKey(const Action action) const
{
    for (const auto& [key, value_action] : _keyBinding)
    {
        if (value_action == action)
        {
            return key;
        }
    }

    return sf::Keyboard::Unknown;
}

void PlayerInfo::setGameStatus(const GameStatus status) noexcept
{
    _currentGameStatus = status;
}

PlayerInfo::GameStatus PlayerInfo::getGameStatus() const noexcept
{
    return _currentGameStatus;
}

void PlayerInfo::setLevelNumber(const std::size_t number) noexcept
{
    _currentLevelNumber = number;
}

std::size_t PlayerInfo::getLevelNumber() const noexcept
{
    return _currentLevelNumber;
}

void PlayerInfo::initializeActions()
{
    //mActionBinding[MoveLeft].action = derivedAction<Hero>(AircraftMover(-1, 0));
    //mActionBinding[MoveRight].action = derivedAction<Hero>(AircraftMover(+1, 0));
    //mActionBinding[MoveUp].action = derivedAction<Hero>(AircraftMover(0, -1));
    //mActionBinding[MoveDown].action = derivedAction<Hero>(AircraftMover(0, +1));
    //mActionBinding[Fire].action = derivedAction<Hero>([](Hero& a, sf::Time) { a.fire(); });
    //mActionBinding[LaunchMissile].action = derivedAction<Hero>([](Hero& a, sf::Time) 
    //                                                           { a.launchMissile(); });
}

bool PlayerInfo::isRealtimeAction(const Action action)
{
    switch (action)
    {
        case PlayerInfo::Action::MoveLeft: 
            [[fallthrough]];
        case PlayerInfo::Action::MoveRight:
            [[fallthrough]];
        case PlayerInfo::Action::MoveDown:
            [[fallthrough]];
        case PlayerInfo::Action::MoveUp:
            [[fallthrough]];
        case PlayerInfo::Action::Fire:
            return true;

        default:
            return false;
    }
}

void PlayerInfo::setPlayer(Player* const player) noexcept
{
    _player = player;
    mCanTransit = false;
    mDoorPressed = false;
    mNeedTransit = false;
    mDoTransit = false;
    mTransiting = false;
}

Player* PlayerInfo::getPlayer() const noexcept
{
    return _player;
}

void PlayerInfo::resetData()
{
    mQuests = _defaultQuestValues;
    mChosenSolution = _defaultSolutionValues;

    mLivesCount = 3;

    mLastSavePoint.x = 0.f;
    mLastSavePoint.y = 0.f;
}

const PlayerInfo::SavePoint PlayerInfo::AfterHeinrich{5056.f, 1264.f};
const PlayerInfo::SavePoint PlayerInfo::AfterGolem{8060.f, 1184.f};

void PlayerInfo::ressurectPlayer()
{
    if (mLivesCount == 0)
    {
        mCanRessurect = false;
        return;
    }

    --mLivesCount;
    mCanRessurect = true;

    // Save after finishing first quest with knights.
    if (mQuests.at(Quest::TalkWithHeinrich))
    {
        mLastSavePoint = AfterHeinrich;
    }
    // Save after fighting with first mini-boss.
    if (mQuests.at(Quest::KillGolemDark))
    {
        mLastSavePoint = AfterGolem;
    }
}

bool PlayerInfo::isFigthWithBoss() const
{
    const bool first_mini_boss = mQuests.at(Quest::FightGolemDark) &
                                 !mQuests.at(Quest::KillGolemDark);

    const bool first_boss = mQuests.at(Quest::FightShadow) & !mQuests.at(Quest::KillShadow);

    return first_mini_boss || first_boss;
}


void PlayerInfo::pollKeys(GameInput& input) const
{
    for (const auto& binding : _keyBinding)
    {
        if (sf::Keyboard::isKeyPressed(binding.first))
        {
            input.held.set(binding.first);
        }
    }
}

void PlayerInfo::applyInput(const GameInput& input)
{
    // Sample before the world updates, including the tick that pops the transition.
    mDoorPressed = false;
    const auto doorKey = getAssignedKey(Action::UseDoor);
    if (!mNeedTransit && !mDoTransit && doorKey != sf::Keyboard::Unknown)
    {
        bool down = _heldKeys.test(doorKey);
        for (const auto& event : input.events)
        {
            if (event.type == sf::Event::KeyReleased && event.key.code == doorKey)
            {
                down = false;
            }
            else if (event.type == sf::Event::KeyPressed && event.key.code == doorKey && !down)
            {
                mDoorPressed = true;
                break;
            }
        }
        mDoorPressed = mDoorPressed || (!down && input.held.test(doorKey));
    }
    _heldKeys = input.held;
#ifdef TIMLE_DEVELOPER
    contacts.clear();
    actorContacts.clear();
#endif
}

bool PlayerInfo::isPressed(Action action) const
{
    const auto key = getAssignedKey(action);
    return key != sf::Keyboard::Unknown && _heldKeys.test(key);
}
