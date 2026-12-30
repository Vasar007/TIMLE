#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "Mechanics/application.hpp"
#include "States/game_state.hpp"
#include "Utils/utility.hpp"


namespace
{
    const wchar_t* const Help =
        L"status   Состояние игры       pause   Пауза       step   Один такт       resume   Продолжить\n"
        L"scene 2:object:3987   Новая сцена       checkpoint heinrich   или   checkpoint golem\n"
        L"teleport X Y   Переместить героя       retry   Начать заново с контрольной точки\n"
        L"capture take   Записать ввод с начала выбранной сцены в новую папку take. F10 завершает запись.";

    bool digits(const std::string& value)
    {
        return !value.empty() && value.find_first_not_of("0123456789") == std::string::npos;
    }
}

const char* GameState::checkpoint() const
{
    if (_playerInfo.getLevelNumber() != 1) return nullptr;
    if (_playerInfo.mQuests.at(PlayerInfo::Quest::KillGolemDark)) return "1:golem";
    if (_playerInfo.mQuests.at(PlayerInfo::Quest::TalkWithHeinrich)) return "1:heinrich";
    return _checkpointAtEnd;
}

void PlayerInfo::resetForScene(bool capture)
{
    PlayerInfo fresh;
    if (!capture)
    {
        fresh._keyBinding.swap(_keyBinding);
    }
    *this = std::move(fresh);
}

std::wstring Application::status() const
{
    std::wostringstream result;
    result << L"Такт " << _tick << L"     Зерно " << _seed;
    if (!_selectedScene.empty())
    {
        result << L"     Старт " << std::wstring(_selectedScene.begin(), _selectedScene.end());
    }
    if (!_stateStack.game())
    {
        result << (_stateStack.top() == States::ID::Loading ? L"     Загрузка карты" : L"     Карта не открыта");
        return result.str();
    }
    const auto& hero = *_playerInfo.getPlayer();
    result << L"\nКарта " << _playerInfo.getLevelNumber() << L"     X " << hero.x << L"     Y " << hero.y
           << L"     Здоровье " << hero.mHitpoints << L"     Жизни " << _playerInfo.mLivesCount;
    const auto& quests = _playerInfo.mQuests;
    using Quest = PlayerInfo::Quest;
    result << L"\nЗадания     Освальд " << quests.at(Quest::TalkWithOswald)
           << L"     Командир " << quests.at(Quest::KillDwarvenCommanderM)
           << L"     Генрих " << quests.at(Quest::TalkWithHeinrich)
           << L"\nГолем     бой " << quests.at(Quest::FightGolemDark) << L"   победа " << quests.at(Quest::KillGolemDark)
           << L"     Тень     бой " << quests.at(Quest::FightShadow) << L"   победа " << quests.at(Quest::KillShadow);
    return result.str();
}

void Application::command(const std::string& line)
{
    std::istringstream stream(line);
    std::string verb, first, second, extra;
    stream >> verb >> first >> second >> extra;
    if ((verb == "help" || verb == u8"помощь") && first.empty())
    {
        return _console.reply(Help);
    }
    if ((verb == "status" || verb == u8"статус") && first.empty())
    {
        printStatus();
        return _console.reply(status());
    }
    if ((verb == "pause" || verb == u8"пауза") && first.empty())
    {
        _console.paused = true;
        return _console.reply(L"После закрытия консоли игра останется на паузе.");
    }
    if ((verb == "resume" || verb == u8"продолжить") && first.empty())
    {
        _console.paused = false;
        return _console.reply(L"Закройте консоль, чтобы продолжить игру.");
    }
    if (_stateStack.top() == States::ID::Loading)
    {
        return _console.reply(L"Дождитесь загрузки карты и повторите команду.", true);
    }
    if ((verb == "step" || verb == u8"шаг") && first.empty())
    {
        _console.paused = true;
        _assisted = true;
        advance({});
        ++_tick;
        return _console.reply(status());
    }

    if ((verb == "teleport" || verb == u8"перенос") && digits(first) && digits(second) && extra.empty())
    {
        if (_stateStack.top() != States::ID::Game || _playerInfo.mNeedTransit || _playerInfo.mDoTransit ||
            _playerInfo.getPlayer()->mHitpoints <= 0)
        {
            return _console.reply(L"Перемещение доступно только во время игры с живым героем.", true);
        }
        try
        {
            const auto spec = std::to_string(_playerInfo.getLevelNumber()) + ":at:" + first + "," + second;
            _stateStack.game()->teleport(replay::Scene(spec));
        }
        catch (const std::invalid_argument&)
        {
            return _console.reply(L"Нельзя встать в этой точке. Выберите свободное место на полу.", true);
        }
        _assisted = true;
        return _console.reply(status());
    }

    const bool capture = verb == "capture" || verb == u8"запись";
    std::string spec;
    if ((verb == "scene" || verb == u8"сцена") && !first.empty() && second.empty())
    {
        spec = first;
    }
    else if ((verb == "checkpoint" || verb == u8"точка") && second.empty() &&
             (first == "heinrich" || first == "golem"))
    {
        spec = "1:" + first;
    }
    else if ((verb == "retry" || verb == u8"повтор") && first.empty() && _stateStack.game())
    {
        const auto level = _playerInfo.getLevelNumber();
        if (const auto checkpoint = _stateStack.game()->checkpoint())
        {
            spec = checkpoint;
        }
        else if (!_selectedScene.empty() && std::stoul(_selectedScene) == level)
        {
            spec = _selectedScene;
        }
        else
        {
            spec = std::to_string(level);
        }
    }
    else if (capture && !first.empty() && second.empty())
    {
        if (_selectedScene.empty())
        {
            return _console.reply(L"Сначала выберите старт командой scene или checkpoint.", true);
        }
        if (first.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
            != std::string::npos)
        {
            return _console.reply(L"Для имени папки используйте A-Z, a-z, 0-9, дефис или подчёркивание.", true);
        }
        spec = _selectedScene;
    }
    else
    {
        return _console.reply(L"Неизвестная команда или неверные аргументы. Введите help.", true);
    }

    std::optional<replay::Scene> scene;
    try
    {
        scene.emplace(spec);
        World::validateScene(*scene);
    }
    catch (const std::runtime_error& error)
    {
        std::cerr << "Cannot start the scene. " << error.what() << '\n';
        return _console.reply(L"Не удалось загрузить карту. Проверьте файлы игры.", true);
    }
    catch (const std::out_of_range&)
    {
        return _console.reply(L"Значение в карте вне допустимого диапазона. Проверьте файл карты.", true);
    }
    catch (const std::invalid_argument&)
    {
        return _console.reply(L"Проверьте карту, объект и место посадки. Пример команды   scene 2:object:3987", true);
    }
    if (capture)
    {
        try
        {
            beginCapture(first);
        }
        catch (const std::runtime_error& error)
        {
            std::cerr << "Cannot start the recording. " << error.what() << '\n';
            return _console.reply(L"Не удалось начать запись. Выберите новое имя и проверьте доступ к папке.", true);
        }
    }

    _stateStack.resetForScene();
    if (capture)
    {
        _stateStack.startTrace();
    }
    _playerInfo.resetForScene(capture);
    utils::seedRandom(_seed);
    _tick = 0;
    _assisted = true;
    _selectedScene = spec;
    startScene(*scene);
    _console.reply(status());
}

bool WorldContext::blocksLanding(const sf::FloatRect& target) const
{
    const auto overlaps = [&](const Entity& actor)
    {
        return actor.mLife && actor.getRect().intersects(target);
    };
    return (_golemBoss.mGolem && overlaps(*_golemBoss.mGolem)) ||
           (_shadowBoss.mShadow && overlaps(*_shadowBoss.mShadow)) ||
           std::any_of(_shadowBoss.mTentacles.begin(), _shadowBoss.mTentacles.end(), overlaps) ||
           std::any_of(_shadowBoss.mTentaclesStatic.begin(), _shadowBoss.mTentaclesStatic.end(), overlaps);
}

void World::teleport(const replay::Scene& point)
{
    const sf::Vector2f size(static_cast<float>(_playerHero->mWidth), static_cast<float>(_playerHero->mHeight));
    const auto target = point.landing(*_level, {}, size);
    const auto overlaps = [&](const auto& actor)
    {
        return actor->mLife && actor->getRect().intersects({target, size});
    };
    if (_worldContext.blocksLanding({target, size}) ||
        std::any_of(_entities.begin(), _entities.end(), overlaps) ||
        std::any_of(_guidedProjectiles.begin(), _guidedProjectiles.end(), overlaps))
    {
        throw std::invalid_argument("An actor occupies the requested position.");
    }
    _playerHero->teleport(target);
    _playerInfo.setPlayer(_playerHero.get());
    _playerInfo.contacts.clear();
    _playerInfo.actorContacts.clear();
    updateDoorContact();
    setPlayerCoordinateForView(target.x, target.y);
}

void Player::teleport(sf::Vector2f position)
{
    x = position.x;
    y = position.y;
    dx = dy = mSpeed = mOnPlatform = 0.f;
    _beforeJump = _afterJump = _fallingHeight = 0.f;
    mOnGround = true;
    mIsJumped = mDoubleJump = mCanDoubleJump = mPressJump = false;
    mDialogNumber = 0;
    mSprite.setPosition(x + mWidth / 2.f - 13.f, y + mHeight / 2.f - 10.f);
}
