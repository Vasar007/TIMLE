#include <algorithm>
#include <iterator>

#include "player_info.hpp"


namespace
{
    constexpr int towerGuards[] = {3362, 3363, 3364, 3365, 3366, 3367, 4075};
    constexpr int fireGuard = 4077;
    constexpr sf::Keyboard::Key runKeys[] = {sf::Keyboard::LShift, sf::Keyboard::RShift};
}

const std::map<PlayerInfo::Quest, bool> PlayerInfo::_defaultQuestValues{
    { Quest::TalkWithOswald,        false },
    { Quest::KillDwarvenCommanderM, false },
    { Quest::TalkWithHeinrich,      false },
    { Quest::FightGolemDark,        false },
    { Quest::KillGolemDark,         false },
    { Quest::FightShadow,           false },
    { Quest::KillShadow,            false },
    { Quest::GolemRune,             false },
    { Quest::FreedHeinrich,         false },
    { Quest::FightTower,            false },
    { Quest::TowerRune,             false },
    { Quest::FightFireHall,         false },
    { Quest::ClearedFireHall,       false },
    { Quest::PulledLever,           false },
    { Quest::FightRuneGuard,        false },
    { Quest::FinalRune,             false },
    { Quest::FightKing,             false },
    { Quest::DefeatedKing,          false }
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

    _currentLevelNumber = 1;
    _currentGameStatus = GameStatus::GameRunning;
    resetLevel();
}

void PlayerInfo::advanceLevel()
{
    if (_currentLevelNumber >= 3)
    {
        return;
    }
    ++_currentLevelNumber;
    resetLevel();
}

void PlayerInfo::resetLevel()
{
    setPlayer(nullptr);
    mLivesCount = 3;
    mLastSavePoint = {0.f, 0.f};
    mCheckpoint = 0;
    mNumberOfDoor = {};
    mTransitPos = {};
    mCanRessurect = false;
    mDialogNumber = 0;
    mChoosingNumber = 0;
    mShowedDialogs.clear();
    _defeatedGuards.clear();
}

void PlayerInfo::visitTrigger(std::size_t trigger)
{
    if (_currentLevelNumber == 3)
    {
        if (trigger == 29 && !mQuests.at(Quest::FinalRune))
        {
            mQuests.at(Quest::FightRuneGuard) = true;
        }
        if (trigger == 31 && !mQuests.at(Quest::DefeatedKing))
        {
            mQuests.at(Quest::FightKing) = true;
        }
        return;
    }
    if (_currentLevelNumber == 1 && trigger == 9 && mQuests.at(Quest::KillGolemDark))
    {
        mQuests.at(Quest::GolemRune) = true;
    }
    if (_currentLevelNumber != 2)
    {
        return;
    }

    switch (trigger)
    {
        case 16: mQuests.at(Quest::FreedHeinrich) = true; break;
        case 21: mQuests.at(Quest::FightTower) = true; break;
        case 26: mQuests.at(Quest::FightFireHall) = canOpenCastleGate(FireHallEntrance); break;
        default: return;
    }
    updateCastleFights();
}

void PlayerInfo::defeatCastleGuard(int id)
{
    if (_currentLevelNumber == 3)
    {
        if (id == RuneGuard && mQuests.at(Quest::FightRuneGuard))
        {
            mQuests.at(Quest::FightRuneGuard) = false;
            mQuests.at(Quest::FinalRune) = true;
        }
        if (id == King && mQuests.at(Quest::FightKing))
        {
            mQuests.at(Quest::FightKing) = false;
            mQuests.at(Quest::DefeatedKing) = true;
        }
        return;
    }
    if (_currentLevelNumber != 2)
    {
        return;
    }
    if (id == RuneBearer)
    {
        mQuests.at(Quest::GolemRune) = true;
    }
    else if (id == fireGuard ||
             std::find(std::begin(towerGuards), std::end(towerGuards), id) != std::end(towerGuards))
    {
        _defeatedGuards.insert(id);
        updateCastleFights();
    }
}

bool PlayerInfo::guardDefeated(int id) const
{
    if (_currentLevelNumber == 3)
    {
        return id == RuneGuard && mQuests.at(Quest::FinalRune);
    }
    if (_currentLevelNumber != 2)
    {
        return false;
    }
    if (id == RuneBearer)
    {
        return mQuests.at(Quest::GolemRune);
    }
    if (id == fireGuard)
    {
        return mQuests.at(Quest::ClearedFireHall);
    }
    return mQuests.at(Quest::TowerRune) &&
           std::find(std::begin(towerGuards), std::end(towerGuards), id) != std::end(towerGuards);
}

void PlayerInfo::updateCastleFights()
{
    if (mQuests.at(Quest::FightTower) &&
        std::all_of(std::begin(towerGuards), std::end(towerGuards),
                    [this](int guard) { return _defeatedGuards.count(guard) != 0; }))
    {
        mQuests.at(Quest::TowerRune) = true;
    }
    if (mQuests.at(Quest::FightFireHall) && _defeatedGuards.count(fireGuard))
    {
        mQuests.at(Quest::ClearedFireHall) = true;
    }
}

bool PlayerInfo::canUseDoor(int id) const
{
    if (_currentLevelNumber == 3)
    {
        if (id == 5334 || id == 5335)
        {
            return mQuests.at(Quest::PulledLever);
        }
        return id != 6284 || mQuests.at(Quest::FinalRune);
    }
    return _currentLevelNumber != 2 || (id != 3991 && id != 3992 && id != 3994) ||
           mQuests.at(Quest::TowerRune);
}

bool PlayerInfo::sealClosed(const std::string& type) const
{
    if (type == "rune")
    {
        return !mQuests.at(Quest::FinalRune);
    }
    if (type == "shaft")
    {
        return mQuests.at(Quest::FightKing) || mQuests.at(Quest::DefeatedKing);
    }
    return (type == "throne" || type == "west") && !mQuests.at(Quest::DefeatedKing);
}

bool PlayerInfo::canSaveAt(const std::string& type) const
{
    if (_currentLevelNumber == 3)
    {
        return (type != "lever" || mQuests.at(Quest::PulledLever)) &&
               (type != "rune" || mQuests.at(Quest::FinalRune));
    }
    return _currentLevelNumber == 2 && (type != "runes" || canOpenCastleGate(FireHallEntrance));
}

bool PlayerInfo::canOpenCastleGate(int id) const
{
    switch (id)
    {
        case 3708: return mQuests.at(Quest::FreedHeinrich);
        case 3709: return mQuests.at(Quest::TowerRune);
        case FireHallEntrance: return mQuests.at(Quest::GolemRune) && mQuests.at(Quest::TowerRune);
        case FireHallExit: return canOpenCastleGate(FireHallEntrance) && mQuests.at(Quest::ClearedFireHall);
        default: return false;
    }
}

bool PlayerInfo::castleGateClosed(int id) const
{
    return (id == 3710 && mQuests.at(Quest::FightTower) && !mQuests.at(Quest::TowerRune)) ||
           (id == 3712 && mQuests.at(Quest::FightFireHall) && !mQuests.at(Quest::ClearedFireHall));
}

bool PlayerInfo::canLeaveLevel() const
{
    if (_currentLevelNumber == 3)
    {
        return mQuests.at(Quest::FinalRune) && mQuests.at(Quest::DefeatedKing);
    }
    return _currentLevelNumber != 2 || canOpenCastleGate(FireHallExit);
}

const PlayerInfo::SavePoint PlayerInfo::AfterHeinrich{5056.f, 1264.f};
const PlayerInfo::SavePoint PlayerInfo::AfterGolem{8060.f, 1184.f};
const PlayerInfo::SavePoint PlayerInfo::AfterShadow{12400.f, 1170.f};

void PlayerInfo::ressurectPlayer()
{
    if (mLivesCount == 0)
    {
        mCanRessurect = false;
        return;
    }

    --mLivesCount;
    mCanRessurect = true;

    if (_currentLevelNumber == 3)
    {
        mQuests.at(Quest::FightRuneGuard) = false;
        mQuests.at(Quest::FightKing) = false;
        return;
    }

    if (_currentLevelNumber != 1)
    {
        mQuests.at(Quest::FightTower) = false;
        mQuests.at(Quest::FightFireHall) = false;
        return;
    }

    if (mQuests.at(Quest::KillShadow))
    {
        // Gate 350 stays shut. Retry on the arena floor before the two exit gates.
        mLastSavePoint = AfterShadow;
        return;
    }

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
    if (_currentLevelNumber != 1)
    {
        return false;
    }

    const bool first_mini_boss = mQuests.at(Quest::FightGolemDark) &&
                                 !mQuests.at(Quest::KillGolemDark);

    const bool first_boss = mQuests.at(Quest::FightShadow) && !mQuests.at(Quest::KillShadow);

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
    for (const auto key : runKeys)
    {
        if (_keyBinding.count(key) == 0)
        {
            input.held.set(key, sf::Keyboard::isKeyPressed(key));
        }
    }
}

void PlayerInfo::applyInput(const GameInput& input)
{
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

bool PlayerInfo::isRunHeld() const
{
    return std::any_of(std::begin(runKeys), std::end(runKeys), [this](auto key)
    {
        return _heldKeys.test(key) && _keyBinding.count(key) == 0;
    });
}
