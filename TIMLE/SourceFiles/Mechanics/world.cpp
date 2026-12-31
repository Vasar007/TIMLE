#include <algorithm>
#include <iostream>
#include <limits>
#include <string>
#include <utility>

#include <SFML/Graphics/RenderWindow.hpp>

#ifdef TIMLE_DEVELOPER
#include "States/parallel_task.hpp"
#endif

#include "Effects/bloodsplat.hpp"
#include "Enemies/dark_archer.hpp"
#include "Enemies/dark_soldier.hpp"
#include "Enemies/dwarf.hpp"
#include "Enemies/ghost.hpp"
#include "Enemies/golem.hpp"
#include "Enemies/goblin.hpp"
#include "Enemies/melee.hpp"
#include "Enemies/minotaur_mage.hpp"
#include "Enemies/reactions.hpp"
#include "Enemies/tentacle.hpp"
#include "Objects/dead_man.hpp"
#include "Objects/dialog_person.hpp"
#include "Objects/gate.hpp"
#include "Objects/moving_platform.hpp"
#include "Objects/rock.hpp"
#include "Projectiles/bullet.hpp"
#include "Projectiles/flamestrike.hpp"
#include "Projectiles/magic_arrow.hpp"
#include "Projectiles/projectile.hpp"
#include "Bosses/shadow.hpp"
#include "Utils/utility.hpp"

#include "Interface/layout.hpp"
#include "Mechanics/texts.hpp"
#include "Mechanics/world.hpp"


World::World(sf::RenderWindow& window, TextureHolder& textures, FontHolder& fonts,
             SoundBufferHolder& sounds, PlayerInfo& playerInfo, AudioManager& audioManager, 
             const State::DebugMode debugMode, std::unique_ptr<level> loadedLevel)
: _window(window)
, _worldView(GUI::logicalCenter, GUI::logicalSize)
, _textures(textures)
, _fonts(fonts)
, _sounds(sounds)
, _audioManager(audioManager)
, _level(std::move(loadedLevel))
, _currentLevelNumber(_level->level_number)
, _playerHero(nullptr)
, _playerInfo(playerInfo)
#ifndef TIMLE_DEVELOPER
, _checkpointVisits(checkpoints::playerFile(), playerInfo)
#endif
, _lifeBar(nullptr)
, _debug(debugMode == State::DebugMode::DebugOn)
, _worldContext(textures, fonts, _currentLevelNumber, *_level, _debug)
{
    _sound.setBuffer(sounds.get(Sounds::ID::Bullet));

    audioManager.setMusic(Music::ID::FirstMainMusic);

    _worldView.zoom(0.5f);
    buildScene();
}

namespace
{
    constexpr int HeroWidth = 20;
    constexpr int HeroHeight = 30;
}

#ifdef TIMLE_DEVELOPER
void World::validateScene(const replay::Scene& scene)
{
    PlayerInfo candidate;
    scene.start(candidate);
    const auto map = ParallelTask::sceneMap(candidate.getLevelNumber());
    const auto start = map->get_object("player").rect;
    scene.landing(*map, {start.left, start.top}, {HeroWidth, HeroHeight});
}
#endif

std::size_t World::getLevelNumber() const noexcept
{
    return _currentLevelNumber;
}

void World::update(sf::Time dt)
{
    _debugRectsToDraw.clear();
    if (_playerInfo.mDoorPressed && nearLever())
    {
        _playerInfo.mQuests.at(PlayerInfo::Quest::PulledLever) = true;
    }
    // Pass the coordinates of the player in the camera control feature.
    setPlayerCoordinateForView(_playerHero->x, _playerHero->y);
    if (_currentLevelNumber == 1)
    {
        _worldContext.processGolemDarkEvents(_worldView, _entities);
    }

    int facing = 0;
    if (_playerHero->mLife && _playerHero->mHitpoints > 0)
    {
        // The idle sprite faces right before the first movement key.
        facing = _playerHero->mState == Player::State::Left ? -1 : 1;
    }
    for (auto it = _entities.begin(); it != _entities.end();)
    {
        if (auto* enemy = dynamic_cast<Enemy*>(it->get()))
        {
            enemy->pursue(_playerHero->getRect(), facing);
        }
        // Call the update function for objects.
        (*it)->update(static_cast<float>(dt.asMilliseconds()));
        if ((*it)->mLife)
        {
            ++it;
        }
        else
        {
            it = _entities.erase(it);
        }
    }

    for (auto it = _effects.begin(); it != _effects.end();)
    {
        (*it)->update(static_cast<float>(dt.asMilliseconds()));
        if ((*it)->alive)
        {
            ++it;
        }
        else
        {
            it = _effects.erase(it);
        }
    }

    for (auto it = _guidedProjectiles.begin(); it != _guidedProjectiles.end();)
    {
        (*it)->update(static_cast<float>(dt.asMilliseconds()));
        if ((*it)->mLife)
        {
            ++it;
        }
        else
        {
            it = _guidedProjectiles.erase(it);
        }
    }

    if (_playerHero->mIsShoot && !_playerHero->mShooted)
    {
        _playerHero->mIsShoot = false;
        _playerHero->mShooted = true;
    }
    else if (_playerHero->mIsShooting)
    {
        _playerHero->mIsShooting = false;
        auto arrow = std::make_unique<Bullet>(
            Type::ID::AlliedBullet, _textures, _fonts, *_level,
            _playerHero->x + (_playerHero->mWidth / 2.f),
            _playerHero->y + 6.f, 7, 7, static_cast<int>(_playerHero->mState));
        // A shot from outside can arrive just after the next arena entry.
        arrow->mCanHitBoss = _currentLevelNumber != 1 || _playerInfo.isFigthWithBoss();
        _entities.emplace_back(std::move(arrow));
        if (_playerInfo.mQuests.at(PlayerInfo::Quest::GolemRune))
        {
            _entities.back()->mDamage += 10;
        }
        if (_playerInfo.mQuests.at(PlayerInfo::Quest::FinalRune))
        {
            _entities.back()->mDamage += 10;
        }
        // Play bullet's sound.
        _sound.play();
    }

    // Process player's transition.
    if (_playerInfo.mNeedTransit)
    {
        _playerInfo.mDoTransit = true;
        _playerInfo.mNeedTransit = false;

        object otherDoor;
        for (const auto& door : _doors)
        {
            if (door.id != _playerInfo.mNumberOfDoor.first &&
                door.type == _playerInfo.mNumberOfDoor.second)
            {
                otherDoor = door;
                break;
            }
        }
        _playerInfo.mTransitPos = { otherDoor.rect.left, otherDoor.rect.top };
        _playerInfo.mTransiting = true;
    }

    _worldContext.update(dt);

    // Updates player's lifebar.
    _lifeBar->update(_playerHero->mHitpoints);

#ifndef TIMLE_DEVELOPER
    const bool respawning = _playerInfo.mCanRessurect;
    const bool finishedHeinrich = _currentLevelNumber == 1 && _playerInfo.mDialogNumber == 6;
#endif
    _playerHero->update(static_cast<float>(dt.asMilliseconds()));
    if (_currentLevelNumber == 3 && _playerHero->y >= _level->pixelSize().y)
    {
        _playerHero->mHitpoints = 0;
    }

    // Checks collision between different objects.
    handleCollisions(static_cast<float>(dt.asMilliseconds()));
    guideMissiles();

    _playerInfo.mDialogNumber = 0;
    if (_playerHero->mDialogNumber != 0 && _playerHero->mHitpoints > 0 &&
        (_currentLevelNumber != 3 || !_playerInfo.mDoTransit))
    {
        _playerInfo.visitTrigger(_playerHero->mDialogNumber);
        _playerInfo.showDialog(texts::catalog().select(_playerInfo, _playerHero->mDialogNumber));
    }

#ifndef TIMLE_DEVELOPER
    int contact = _playerHero->mCheckpointContact;
    if (_currentLevelNumber == 1)
    {
        // The pedestal is inside the arena. Wait for the teleport back to the surface.
        if (_playerHero->atGolemLanding())
        {
            contact = checkpoints::Golem;
        }
        else if (finishedHeinrich)
        {
            contact = checkpoints::Heinrich;
        }
        if (contact == _playerInfo.mCheckpoint)
        {
            contact = 0;
        }
    }
    if (_playerHero->mHitpoints <= 0 || _playerInfo.mDialogNumber || _playerInfo.mDoTransit ||
        _playerInfo.mNeedTransit || _playerHero->mIsRichedEnd)
    {
        contact = 0;
    }
    if (respawning)
    {
        _checkpointVisits.respawn();
    }
    else
    {
        _checkpointVisits.update(contact);
    }
#endif
}

bool World::nearLever() const
{
    if (_currentLevelNumber != 3 || _playerHero->mHitpoints <= 0 ||
        _playerInfo.mQuests.at(PlayerInfo::Quest::PulledLever))
    {
        return false;
    }
    auto reach = _lever.getGlobalBounds();
    reach.left -= 16.f;
    reach.width += 32.f;
    return reach.intersects(_playerHero->getRect());
}

void World::drawThroneObjects()
{
    for (const auto& seal : _seals)
    {
        if (_playerInfo.sealClosed(seal.type))
        {
            _window.draw(seal.sprite);
        }
    }

    auto lever = _lever;
    if (_playerInfo.mQuests.at(PlayerInfo::Quest::PulledLever))
    {
        // The next tile on the sheet shows the handle tipped the other way.
        auto tile = lever.getTextureRect();
        tile.left += tile.width;
        lever.setTextureRect(tile);
    }
    else
    {
        for (const auto& door : _doors)
        {
            if (door.type == "1")
            {
                sf::Sprite bars(_textures.get(Textures::ID::GateDarkRock), {0, 0, 16, 39});
                bars.setPosition(door.rect.left, door.rect.top);
                bars.setScale(door.rect.width / 16.f, door.rect.height / 39.f);
                _window.draw(bars);
            }
        }
    }
    _window.draw(lever);

    if (_runeGuardBar && _playerInfo.mQuests.at(PlayerInfo::Quest::FightRuneGuard))
    {
        _runeGuardBar->draw(_window);
    }

    if (nearLever())
    {
        const auto key = _playerInfo.getAssignedKey(PlayerInfo::Action::UseDoor);
        sf::Text prompt(texts::ui("key." + utils::toString(key)) + "  " + texts::ui("lever.pull"),
                        _fonts.get(Fonts::ID::Main), 14);
        prompt.setOutlineThickness(1.5f);
        prompt.setOutlineColor(sf::Color::Black);
        utils::centerOrigin(prompt);
        prompt.setPosition(lever.getPosition() + sf::Vector2f(8.f, -32.f));
        _window.draw(prompt);
    }
}

void World::draw()
{
    _worldView.setViewport(GUI::uiView(_window.getSize()).getViewport());
    _window.setView(_worldView);

    // Draw a level.
    _level->draw(_window);

    const auto& center = _window.getView().getCenter();
    const auto& size = _window.getView().getSize();

    auto viewRect = sf::FloatRect(center.x - (size.x / 2.f) - 100.f,
                                  center.y - (size.y / 2.f) - 100.f, 
                                  size.x + 100.f, size.y + 100.f);

    for (const auto& entity : _entities)
    {
        if (_debug)
        {
            switch (entity->mTypeID)
            {
                case Type::ID::Ghost:
                    [[fallthrough]];
                case Type::ID::Golem:
                    [[fallthrough]];
                case Type::ID::DarkSoldier:
                    [[fallthrough]];
                case Type::ID::Goblin:
                    [[fallthrough]];
                case Type::ID::MinotaurMage:
                    [[fallthrough]];
                case Type::ID::Dwarf:
                    [[fallthrough]];
                case Type::ID::DwarfArcher:
                    [[fallthrough]];
                case Type::ID::DwarvenCommander:
                    [[fallthrough]];
                case Type::ID::Tentacle:
                    [[fallthrough]];
                case Type::ID::DarkArcher:
                {
                    const auto shape = utils::buildBorderLines(
                        entity->getRect(), sf::Color::Transparent, sf::Color::Red, 1.f
                    );
                    _window.draw(shape);

                    const auto bodyShape = utils::buildBorderLines(
                        entity->getBodyRect(), sf::Color::Transparent, sf::Color::Black, 1.f
                    );
                    _window.draw(bodyShape);
                    if (entity->mTypeID == Type::ID::MinotaurMage && entity->mHitpoints > 0)
                    {
                        sf::CircleShape sight(reactions::mageRadius);
                        sight.setOrigin(reactions::mageRadius, reactions::mageRadius);
                        sight.setPosition(entity->getCenter());
                        sight.setFillColor(sf::Color::Transparent);
                        sight.setOutlineColor(sf::Color::Black);
                        sight.setOutlineThickness(1.f);
                        _window.draw(sight);
                    }
                    break;
                }

                case Type::ID::Rock:
                    [[fallthrough]];
                case Type::ID::OpeningGate:
                    [[fallthrough]];
                case Type::ID::ClosingGate:
                    [[fallthrough]];
                case Type::ID::OpenClosingGate:
                {
                    const auto shape = utils::buildBorderLines(
                        entity->getRect(), sf::Color::Transparent, sf::Color::Yellow, 1.f
                    );
                    _window.draw(shape);
                    break;
                }

                case Type::ID::Oswald:
                    [[fallthrough]];
                case Type::ID::Heinrich:
                    [[fallthrough]];
                case Type::ID::MovingPlatform:
                    [[fallthrough]];
                case Type::ID::DeadJuggernaut:
                    [[fallthrough]];
                case Type::ID::DeadDwarf:
                {
                    const auto shape = utils::buildBorderLines(
                        entity->getRect(), sf::Color::Transparent, sf::Color::Magenta, 1.f
                    );
                    _window.draw(shape);
                    break;
                }

                case Type::ID::AlliedBullet:
                    [[fallthrough]];
                case Type::ID::EnemyBullet:
                    [[fallthrough]];
                case Type::ID::Flamestrike:
                {
                    const auto shape = utils::buildBorderLines(
                        entity->getRect(), sf::Color::Transparent, sf::Color::Red, 1.f
                    );
                    _window.draw(shape);
                    break;
                }

                default:
                {
                    const auto shape = utils::buildBorderLines(
                        entity->getRect(), sf::Color::Transparent, sf::Color::White, 1.f
                    );
                    _window.draw(shape);
                    break;
                }
            }
        }
        
        if (viewRect.contains(entity->x, entity->y))
        {
            entity->draw(_window);
        }
    }

    for (const auto& effect : _effects)
    {
        if (_debug)
        {
            const auto shape = utils::buildBorderLines(
                effect->get_rect(), sf::Color::Transparent, sf::Color::White, 1.f
            );
            _window.draw(shape);
        }

        if (viewRect.contains(effect->x, effect->y))
        {
            effect->draw(_window);
        }
    }

    for (const auto& missile : _guidedProjectiles)
    {
        if (_debug)
        {
            const auto shape = utils::buildBorderLines(
                missile->getRect(), sf::Color::Transparent, sf::Color::Red, 1.f);
            _window.draw(shape);
        }

        if (viewRect.contains(missile->x, missile->y))
        {
            missile->draw(_window);
        }
    }

    _worldContext.draw(_window);
    
    if (_debug)
    {
        for (const auto& object : _objects)
        {
            if (object.name == "solid")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Black, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "enemyBorder")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Red, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "death")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Magenta, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "end")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::White, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "boss")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Red, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "dialogMessage")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Blue, 1.f
                );
                _window.draw(shape);
            }
            else if (object.name == "door")
            {
                const auto shape = utils::buildBorderLines(
                    object.rect, sf::Color::Transparent, sf::Color::Cyan, 1.f
                );
                _window.draw(shape);
            }
        }

        const auto shape = utils::buildBorderLines(
            _playerHero->getRect(), sf::Color::Transparent, sf::Color::Green, 1.f
        );
        _window.draw(shape);
    }

    if (_debug)
    {
        for (const auto& rect : _debugRectsToDraw)
        {
            _window.draw(rect);
        }
    }
    
    _lifeBar->draw(_window);

    _playerHero->draw(_window);
    if (_currentLevelNumber == 3)
    {
        drawThroneObjects();
    }
}

bool World::hasAlivePlayer() const
{
    return _playerHero->mLife;
}

bool World::hasPlayerReachedEnd() const
{
    return _playerHero->mIsRichedEnd;
}

void World::setPlayerCoordinateForView(const float x, const float y)
{
    float tempX = x;
    float tempY = y;

    switch (_currentLevelNumber)
    {
        case 1:
            if (x < 400.f)
            {
                tempX = 400.f;
            }

            if (y < 100.f)
            {
                tempY = 100.f;
            }

            if (y > 3000.f)
            {
                tempY = 3000.f;
            }

            if (x > 12800.f)
            {
                tempX = 12800.f;
            }
            break;

        case 2:
        case 3:
        {
            const sf::Vector2f size(_level->pixelSize());
            const auto view = _worldView.getSize();
            const auto center = [](float position, float extent, float visible)
            {
                const float margin = std::min(extent, visible) / 2.f;
                return std::clamp(position, margin, extent - margin);
            };
            tempX = center(x, size.x, view.x);
            tempY = center(y, size.y, view.y);
            break;
        }

        case 4:
            if (x < 345.f)
            {
                tempX = 345.f;
            }

            if (y < 225.f)
            {
                tempY = 225.f;
            }

            if (y > 570.f)
            {
                tempY = 570.f;
            }

            if (x > 1240.f)
            {
                tempX = 1240.f;
            }
            break;
        
        case 5:
            if (x < 345.f)
            {
                tempX = 345.f;
            }

            if (y < 225.f)
            {
                tempY = 225.f;
            }

            if (y > 570.f)
            {
                tempY = 570.f;
            }

            if (x > 1240.f)
            {
                tempX = 1240.f;
            }
            break;
        
        default:
            std::cout << "Error! Out of range level.\n";
            throw std::invalid_argument(std::to_string(_currentLevelNumber));
    }

    _worldView.setCenter(tempX, tempY);
}

void World::buildScene()
{
    const auto& catalog = texts::catalog();
    for (const auto& message : _level->get_objects("dialogMessage"))
    {
        catalog.requireTrigger(_currentLevelNumber, message.type, message.id);
    }
    if (_currentLevelNumber == 1)
    {
        // The knights, commander and pedestal supply triggers outside the map.
        for (const auto trigger : {2, 4, 6, 9})
        {
            catalog.select(_playerInfo, trigger);
        }
    }

    if (_currentLevelNumber == 2)
    {
        catalog.select(_playerInfo, 27);
    }
    if (_currentLevelNumber == 3)
    {
        for (const auto trigger : {30, 32, PlayerInfo::Ending})
        {
            catalog.select(_playerInfo, trigger);
        }
        _lever = _level->get_object("lever").sprite;
        // Tiled anchors tile objects at the lower left.
        _lever.move(0.f, -_lever.getLocalBounds().height);
        _seals = _level->get_objects("seal");
        for (auto& seal : _seals)
        {
            const auto texture = seal.type == "shaft" ? Textures::ID::MovingPlatform : Textures::ID::GateDarkRock;
            seal.sprite.setTexture(_textures.get(texture), true);
            const auto bounds = seal.sprite.getLocalBounds();
            seal.sprite.setScale(seal.rect.width / bounds.width, seal.rect.height / bounds.height);
        }
    }

    _worldContext.buildBossData();

    // Add player.
    const auto playerObj = _level->get_object("player");
    _playerHero = std::make_unique<Player>(
        Type::ID::Archer, _textures, _fonts, *_level, playerObj.rect.left, playerObj.rect.top,
        HeroWidth, HeroHeight, _playerInfo
    );

#ifdef TIMLE_DEVELOPER
    if (_playerInfo.scene)
    {
        const auto position = _playerInfo.scene->landing(*_level, {_playerHero->x, _playerHero->y},
            {static_cast<float>(_playerHero->mWidth), static_cast<float>(_playerHero->mHeight)});
        _playerHero->x = position.x;
        _playerHero->y = position.y;
        _playerInfo.scene.reset();
    }
#else
    if (_currentLevelNumber == 1 && _playerInfo.mCheckpoint)
    {
        _playerHero->x = _playerInfo.mLastSavePoint.x;
        _playerHero->y = _playerInfo.mLastSavePoint.y;
        _playerHero->mActivatedGate = _playerInfo.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM);
        _playerHero->mHasTeleported = _playerInfo.mQuests.at(PlayerInfo::Quest::GolemRune);
    }
    else if (_playerInfo.mCheckpoint)
    {
        for (const auto& marker : _level->get_objects("checkpoint"))
        {
            if (marker.id == _playerInfo.mCheckpoint && _playerInfo.canSaveAt(marker.type))
            {
                _playerHero->x = marker.rect.left;
                _playerHero->y = marker.rect.top + marker.rect.height - _playerHero->mHeight;
                break;
            }
        }
    }
#endif
    // A pause can arrive before the first world update, including on Continue.
    _playerHero->mSprite.setPosition(_playerHero->x + HeroWidth / 2.f - 13.f,
                                     _playerHero->y + HeroHeight / 2.f - 10.f);
    setPlayerCoordinateForView(_playerHero->x, _playerHero->y);
    _worldContext.applyScene(_playerInfo);
    _playerInfo.setPlayer(_playerHero.get());

    _lifeBar = std::make_unique<LifeBar>(
        Type::ID::HealthBar, _textures, _fonts, _playerHero->mHitpoints
    );

    _playerInfo.mLastSavePoint.x = _playerHero->x;
    _playerInfo.mLastSavePoint.y = _playerHero->y;

    // Add objects and enemies.
    addObjects();
#ifndef TIMLE_DEVELOPER
    std::clog << "Level " << _currentLevelNumber << " starts at " << _playerHero->x << ','
              << _playerHero->y << '.' << std::endl;
#endif
}

void World::addClosedGate(Entity& gate)
{
    gate.mIsSpawn = true;
    object solid;
    solid.id = -static_cast<int>(_level->objects.size()) - 1;
    solid.name = "solid";
    solid.type = gate.type;
    solid.sprite = gate.mSprite;
    solid.rect = gate.getRect();
    _level->objects.push_back(solid);
    _playerHero->mLevelObjects.emplace_back(std::move(solid));
#ifndef TIMLE_DEVELOPER
    const auto& barrier = _playerHero->mLevelObjects.back();
    std::clog << "Gate " << gate.mMapId << " is " << barrier.name << " at " << barrier.rect.left << ','
              << barrier.rect.top << " (" << barrier.rect.width << 'x' << barrier.rect.height << ").\n";
#endif
}

void World::addObjects()
{
    // All objects, which contains tmx-file, program read into temporary vector.
    // Add all objects with current name to list of objects.
    for (const auto& object : _level->get_objects("enemyGhost"))
    {
        _entities.emplace_back(
            std::make_unique<Ghost>(Type::ID::Ghost, _textures, _fonts, *_level,
                                    object.rect.left, object.rect.top, 
                                    static_cast<int>(object.rect.width), 
                                    static_cast<int>(object.rect.height), object.type)
        );
    }

    for (const auto& object : _level->get_objects("enemyGolem"))
    {
        _entities.emplace_back(
            std::make_unique<Golem>(Type::ID::Golem, _textures, _fonts, *_level,
                                    object.rect.left, object.rect.top, 
                                    static_cast<int>(object.rect.width),
                                    static_cast<int>(object.rect.height), object.type)
        );
    }

    for (const auto& object : _level->get_objects("enemyDarkSoldier"))
    {
        if (_playerInfo.guardDefeated(object.id))
        {
            continue;
        }
        _entities.emplace_back(
            std::make_unique<DarkSoldier>(Type::ID::DarkSoldier,  _textures, _fonts, *_level,
                                          object.rect.left, object.rect.top, 
                                          static_cast<int>(object.rect.width),
                                          static_cast<int>(object.rect.height), object.type)
        );
        _entities.back()->mMapId = object.id;
    }

    for (const auto& object : _level->get_objects("enemyGoblin"))
    {
        _entities.emplace_back(
            std::make_unique<Goblin>(Type::ID::Goblin,  _textures, _fonts, *_level,
                                     object.rect.left, object.rect.top, 
                                     static_cast<int>(object.rect.width),
                                     static_cast<int>(object.rect.height), object.type)
        );
    }

    for (const auto& object : _level->get_objects("enemyMinotaurMage"))
    {
        _entities.emplace_back(
            std::make_unique<MinotaurMage>(Type::ID::MinotaurMage, _textures, _fonts, *_level,
                                            object.rect.left, object.rect.top, 
                                            static_cast<int>(object.rect.width),
                                            static_cast<int>(object.rect.height), object.type)
        );
    }

    for (const auto& object : _level->get_objects("enemyDwarf"))
    {
        _entities.emplace_back(
            std::make_unique<Dwarf>(Type::ID::Dwarf, _textures, _fonts, *_level,
                                    object.rect.left, object.rect.top, 
                                    static_cast<int>(object.rect.width),
                                    static_cast<int>(object.rect.height), object.type,
                                    Dwarf::DwarfType::Dwarf)
        );
    }

    for (const auto& object : _level->get_objects("enemyDwarvenArcher"))
    {
        _entities.emplace_back(
            std::make_unique<Dwarf>(Type::ID::DwarfArcher, _textures, _fonts, *_level,
                                    object.rect.left, object.rect.top, 
                                    static_cast<int>(object.rect.width),
                                    static_cast<int>(object.rect.height), object.type,
                                    Dwarf::DwarfType::DwarvenArcher)
        );
    }

    for (const auto& object : _level->get_objects("enemyDwarvenCommander"))
    {
        _entities.emplace_back(
            std::make_unique<Dwarf>(Type::ID::DwarvenCommander, _textures, _fonts, *_level,
                                    object.rect.left, object.rect.top, 
                                    static_cast<int>(object.rect.width),
                                    static_cast<int>(object.rect.height), object.type,
                                    Dwarf::DwarfType::DwarvenCommander)
        );
    }

    for (const auto& object : _level->get_objects("enemyDwarfA"))
    {
        std::unique_ptr<Entity> dwarf = std::make_unique<Dwarf>(
            Type::ID::Dwarf, _textures, _fonts, *_level,
            object.rect.left, object.rect.top, 
            static_cast<int>(object.rect.width),
            static_cast<int>(object.rect.height), object.type, Dwarf::DwarfType::Dwarf
        );
        dwarf->mIsStarted = true;
        _entities.emplace_back(std::move(dwarf));
    }

    for (const auto& object : _level->get_objects("enemyDwarvenArcherA"))
    {
        std::unique_ptr<Entity> dwarf = std::make_unique<Dwarf>(
            Type::ID::DwarfArcher, _textures, _fonts, *_level,
            object.rect.left, object.rect.top, 
            static_cast<int>(object.rect.width),
            static_cast<int>(object.rect.height), object.type, Dwarf::DwarfType::DwarvenArcher
        );
        dwarf->mIsStarted = true;
        _entities.emplace_back(std::move(dwarf));
    }

    for (const auto& object : _level->get_objects("enemyDwarvenCommanderA"))
    {
        std::unique_ptr<Entity> dwarf = std::make_unique<Dwarf>(
            Type::ID::DwarvenCommander, _textures, _fonts, *_level,
            object.rect.left, object.rect.top, 
            static_cast<int>(object.rect.width),
            static_cast<int>(object.rect.height), object.type, Dwarf::DwarfType::DwarvenCommander
        );
        dwarf->mIsStarted = true;
        _entities.emplace_back(std::move(dwarf));
    }

    for (const auto& object : _level->get_objects("enemyDwarvenCommanderM"))
    {
        if (_currentLevelNumber == 1 && _playerInfo.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM))
        {
            continue;
        }
        std::unique_ptr<Entity> dwarf = std::make_unique<Dwarf>(
            Type::ID::DwarvenCommander, _textures, _fonts, *_level,
            object.rect.left, object.rect.top, 
            static_cast<int>(object.rect.width),
            static_cast<int>(object.rect.height), object.type, Dwarf::DwarfType::DwarvenCommander
        );
        dwarf->mIsEnabling = true;
        _entities.emplace_back(std::move(dwarf));
    }

    for (const auto& object : _level->get_objects("enemyTentacle"))
    {
        _entities.emplace_back(
            std::make_unique<Tentacle>(Type::ID::Tentacle, _textures, _fonts, *_level,
                                       object.rect.left, object.rect.top, 
                                       static_cast<int>(object.rect.width),
                                       static_cast<int>(object.rect.height), object.type)
        );
    }

    for (const auto& object : _level->get_objects("enemyDarkArcher"))
    {
        if (_playerInfo.guardDefeated(object.id))
        {
            continue;
        }
        _entities.emplace_back(
            std::make_unique<DarkArcher>(Type::ID::DarkArcher, _textures, _fonts, *_level,
                                         object.rect.left, object.rect.top,
                                         static_cast<int>(object.rect.width),
                                         static_cast<int>(object.rect.height), object.type)
        );
        _entities.back()->mMapId = object.id;
        if (_currentLevelNumber == 3 && object.id == PlayerInfo::RuneGuard)
        {
            auto& guard = *_entities.back();
            guard.mHitpoints *= 2;
            _runeGuardBar = std::make_unique<LifeBar>(
                Type::ID::GolemDarkBossBar, _textures, _fonts, guard.mHitpoints
            );
        }
    }

    // Add falling rocks, not enemy.
    for (const auto& object : _level->get_objects("rock"))
    {
        _entities.emplace_back(
            std::make_unique<Rock>(Type::ID::Rock, _textures, _fonts, *_level,
                                   object.rect.left, object.rect.top, 16, object.type)
        );
    }

    // Add opening gates, not enemy.
    for (const auto& object : _level->get_objects("gateO"))
    {
        _entities.emplace_back(
            std::make_unique<Gate>(Type::ID::OpeningGate, _textures, _fonts, *_level,
                                   object.rect.left, object.rect.top, 16, object.type)
        );
        _entities.back()->mMapId = object.id;
    }

    // Add closing gates, not enemy.
    for (const auto& object : _level->get_objects("gateC"))
    {
        auto gate = std::make_unique<Gate>(Type::ID::ClosingGate, _textures, _fonts, *_level,
                                           object.rect.left, object.rect.top, 16, object.type);
        gate->mMapId = object.id;
        if (_currentLevelNumber == 1 && object.id == PlayerInfo::GolemEntrance && _playerHero->mHasTeleported)
        {
            gate->close();
            gate->y = gate->mWaySizeDown;
            gate->update(0.f);
            addClosedGate(*gate);
        }
        _entities.emplace_back(std::move(gate));
    }

    // Add open-closing gates, not enemy.
    for (const auto& object : _level->get_objects("gateOC"))
    {
        _entities.emplace_back(
            std::make_unique<Gate>(Type::ID::OpenClosingGate, _textures, _fonts, *_level,
                                   object.rect.left, object.rect.top, 16, object.type)
        );
    }

    // Add dialog persons, not enemy.
    for (const auto& object : _level->get_objects("dialogPerson"))
    {
        switch(std::stoi(object.type))
        {
            case 1:
                _entities.emplace_back(
                    std::make_unique<DialogPerson>(Type::ID::Oswald, _textures, _fonts, *_level,
                                                   object.rect.left, object.rect.top, 
                                                   static_cast<int>(object.rect.width),
                                                   static_cast<int>(object.rect.height), "2")
                );
                break;

            case 2:
                _entities.emplace_back(
                    std::make_unique<DialogPerson>(Type::ID::Heinrich, _textures, _fonts, *_level,
                                                   object.rect.left, object.rect.top, 
                                                   static_cast<int>(object.rect.width),
                                                   static_cast<int>(object.rect.height), "6")
                );
                break;
            
            default:
                std::cout << "Invalid type dialog person\n";
                break;
        }
    }

    // Add moving platforms, not enemy.
    for (const auto& object : _level->get_objects("movingPlatform"))
    {
        _entities.emplace_back(
            std::make_unique<MovingPlatform>(Type::ID::MovingPlatform, _textures, _fonts, *_level,
                                             object.rect.left, object.rect.top, 
                                             static_cast<int>(object.rect.width),
                                             static_cast<int>(object.rect.height), object.type)
        );
    }

    // Add dead men, not enemy.
    for (const auto& object : _level->get_objects("deadMan"))
    {
        switch (std::stoi(object.type))
        {
            case 1:
                _entities.emplace_back(
                    std::make_unique<DeadMan>(Type::ID::DeadJuggernaut, _textures, _fonts, 
                                              *_level, object.rect.left, object.rect.top, 
                                              static_cast<int>(object.rect.width),
                                              static_cast<int>(object.rect.height),
                                              object.type)
                );
                break;
            
            case 2:
                _entities.emplace_back(
                    std::make_unique<DeadMan>(Type::ID::DeadDwarf, _textures, _fonts, *_level,
                                              object.rect.left, object.rect.top, 
                                              static_cast<int>(object.rect.width),
                                              static_cast<int>(object.rect.height),
                                              object.type)
                );
                break;
            
            default:
                std::cout << "Invalid type dead person\n";
                break;
        }
    }

    // Add interaction objects, not enemy.
    utils::append(_objects, _level->get_objects("solid"));
    utils::append(_objects, _level->get_objects("enemyBorder"));  
    utils::append(_objects, _level->get_objects("death"));
    utils::append(_objects, _level->get_objects("end"));
    utils::append(_objects, _level->get_objects("boss"));
    utils::append(_objects, _level->get_objects("dialogMessage"));
    utils::append(_objects, _level->get_objects("door"));
    _doors = _level->get_objects("door");
    updateDoorContact();
}

void World::updateDoorContact()
{
    // A level or scene can start in a doorway. Accept input on the first update.
    for (const auto& door : _doors)
    {
        if (_playerInfo.canUseDoor(door.id) && _playerHero->getRect().intersects(door.rect))
        {
            _playerInfo.mCanTransit = true;
            _playerInfo.mNumberOfDoor = {door.id, door.type};
        }
    }
}

void World::addEnemy(const Type::ID type, const float relX, const float relY)
{
    _enemySpawnPoints.emplace_back(type, relX, relY);
}

void World::guideMissiles()
{
    for (const auto& missile : _guidedProjectiles)
    {
        missile->guideTowards(sf::Vector2f(_playerHero->getCenter().x, _playerHero->getCenter().y));
    }
}


void World::spawnEnemies()
{
}

void World::destroyEntitiesOutsideView()
{
}

sf::FloatRect World::getViewBounds() const
{
    return sf::FloatRect(_worldView.getCenter() - _worldView.getSize() / 2.f, _worldView.getSize());
}

sf::FloatRect World::getBattlefieldBounds() const
{
    // Return view bounds + some area at top and left, where enemies can be.
    auto bounds = getViewBounds();
    bounds.top -= 150.f;
    bounds.height += 300.f;
    bounds.left -= 150.f;
    bounds.width += 300.f;

    return bounds;
}

void World::updateArcher(Entity& archer)
{
    if (archer.mHitpoints <= 0 || !_playerHero->mLife || _playerHero->mHitpoints <= 0)
    {
        archer.mIsHitted = false;
        return;
    }

    const bool dark = archer.mTypeID == Type::ID::DarkArcher;
    const auto player = _playerHero->getRect();
    const bool contact = archer.getRect().intersects(player);
    if (!dark && !archer.mIsStarted)
    {
        archer.mIsStarted = contact;
        return;
    }

    // Only acquisition depends on patrol direction. Keep the target through the draw.
    if (!contact && !archer.mIsAttacked && !(dark && archer.mIsStarted))
    {
        auto sight = archer.getRect();
        if (!dark)
        {
            sight.top -= 5.f;
        }
        const int steps = dark ? 15 : 10;
        bool visible = false;
        for (int step = 0; step < steps; ++step)
        {
            if (step > 0)
            {
                sight.left += archer.dx > 0.f ? 30.f : -30.f;
                if (!dark && std::any_of(_objects.begin(), _objects.end(), [&](const object& obstacle)
                    { return obstacle.name == "solid" && sight.intersects(obstacle.rect); }))
                {
                    break;
                }
            }
            if (sight.intersects(player))
            {
                visible = true;
                break;
            }
        }
        if (_debug)
        {
            _debugRectsToDraw.emplace_back(utils::buildBorderLines(
                sight, sf::Color::Transparent, sf::Color::Black, 1.f
            ));
        }
        if (!visible)
        {
            return;
        }
    }

    const auto target = _playerHero->getCenter();
    const auto center = archer.getCenter();
    if ((target.x < center.x && archer.dx > 0.f) || (target.x > center.x && archer.dx < 0.f))
    {
        archer.dx = -archer.dx;
        archer.mSprite.scale(-1.f, 1.f);
        // The animation already positioned this frame using the old facing.
        const float offset = (archer.dx > 0.f) != dark ? 10.f : -10.f;
        archer.mSprite.setPosition(center.x + offset, archer.mSprite.getPosition().y);
    }

    if (!archer.mIsEnd)
    {
        archer.mIsStarted = true;
        return;
    }

    archer.mIsAttacked = true;
    archer.mCurrentFrame = 0.f;
    if (!archer.mIsHitted)
    {
        return;
    }

    if (dark)
    {
        _guidedProjectiles.emplace_back(std::make_unique<MagicArrow>(
            Type::ID::MagicArrow, _textures, _fonts, *_level,
            center.x, center.y - 12.f, 13, 9, target.x, target.y));
    }
    else
    {
        _entities.emplace_back(std::make_unique<Bullet>(
            Type::ID::EnemyBullet, _textures, _fonts, *_level,
            center.x, center.y - 3.f, 7, 7, archer.dx > 0.f ? 1 : 0));
    }
    _sound.play();
    archer.mIsHitted = false;
    std::cout << "Shoot\n";
}

void World::handleCollisions(const float dt)
{
    const auto addDwarfBlood = [this](const sf::FloatRect& body)
    {
        // Bloodsplat::update draws the center of its 48 x 24 frame at (x + 14, y + 7).
        _effects.emplace_back(std::make_unique<Bloodsplat>(
            Type::ID::Bloodsplat, _textures.get(Textures::ID::Bloodsplat),
            body.left + body.width / 2.f - 14.f, body.top + body.height / 2.f - 7.f, 48, 24));
    };

    _playerHero->mOnPlatform = 0.f;
    const Entity* teleportingSoldier = nullptr;
#ifdef TIMLE_DEVELOPER
    std::size_t soldierContact = 0;
#endif

    auto playerRect = _playerHero->getRect();
    auto battleRect = getBattlefieldBounds();

    _worldContext.processMainEvents(_playerInfo, _audioManager);

    std::vector<Enemy*> wounded;
    for (auto it = _entities.begin(); it != _entities.end(); ++it)
    {
        if (_currentLevelNumber == 1 && (*it)->mTypeID == Type::ID::ClosingGate &&
            (*it)->mIsAttacked && !(*it)->mIsSpawn)
        {
            // The two arenas have opposite entrances. A retreat cancels a falling gate.
            auto& gate = static_cast<Gate&>(**it);
            if ((gate.mMapId == PlayerInfo::ShadowEntrance && playerRect.left + playerRect.width <= gate.x) ||
                (gate.mMapId == PlayerInfo::GolemEntrance && playerRect.left >= gate.x + gate.mWidth))
            {
                gate.raise();
                // A fatal gate hit can push the body back outside.
                if (_playerHero->mHitpoints > 0)
                {
                    _worldContext.cancelArenaEntry(gate.mMapId, _playerInfo, _audioManager);
                }
            }
        }
        else if (_currentLevelNumber == 2 && (*it)->mTypeID == Type::ID::ClosingGate)
        {
            auto& gate = static_cast<Gate&>(**it);
            // The hero can turn back under a gate before it reaches the floor.
            if (!_playerInfo.castleGateClosed(gate.mMapId) || playerRect.left + playerRect.width <= gate.x)
            {
                if (gate.mIsAttacked)
                {
                    gate.raise();
                }
            }
            else if (playerRect.left >= gate.x + gate.mWidth)
            {
                gate.close();
            }
        }

        if (!battleRect.intersects((*it)->getRect()))
        {
            continue;
        }

#ifdef TIMLE_DEVELOPER
        const int healthBefore = _playerHero->mHitpoints;
#endif
        /// If player collided with MovingPlatform...
        if ((*it)->mTypeID == Type::ID::MovingPlatform && (*it)->getRect().intersects(playerRect))
        {
            // If the player is in a state after the jump, i.e. falls down...
            if (_playerHero->dy > 0.f || !_playerHero->mOnGround)
            {
                // If the player is above the platform, i.e. it's his feet at least 
                // (since we already checked that he was confronted with platform)...
                if (_playerHero->y + _playerHero->mHeight < (*it)->y + (*it)->mHeight)
                {
                    _playerHero->y = (*it)->y - _playerHero->mHeight + 3.f;
                    _playerHero->x += (*it)->dx * dt;
                    _playerHero->dy = 0;
                    _playerHero->mOnPlatform = (*it)->dx;
                    // It pushes the player so that he was standing on the platform.
                    _playerHero->mOnGround = true;
                }
            }
        }

        /// Special attacks enemies.
        /// Special attack of MinotaurMage.
        if ((*it)->mTypeID == Type::ID::MinotaurMage && (*it)->mHitpoints > 0)
        {
            if (_playerHero->mLife && _playerHero->mHitpoints > 0 &&
                reactions::mageSees((*it)->getCenter(), _playerHero->getCenter()))
            {
                static_cast<Enemy&>(**it).face(_playerHero->getCenter().x);
                (*it)->mIsAttacked = true;
            }

            if ((*it)->mIsAttacked)
            {
                (*it)->mCurrentFrame = 0.f;

                if ((*it)->mIsHitted)
                {
                    std::unique_ptr<Entity> flamestrike = std::make_unique<Flamestrike>(
                        Type::ID::Flamestrike, _textures, _fonts, *_level,
                        _playerHero->x + static_cast<float>(_playerHero->mWidth) / 4.f,
                        _playerHero->y - static_cast<float>(_playerHero->mHeight) / 2.f,
                        13, 45
                    );
                    flamestrike->mIsStarted = true;
                    _entities.emplace_back(std::move(flamestrike));

                    (*it)->mIsHitted = false;
                    std::cout << "Hit\n";
                }
            }
        }

        /// The fall of the stones.
        if ((*it)->mTypeID == Type::ID::Rock && !(*it)->mIsAttacked)
        {
            sf::FloatRect findPlayer((*it)->x, (*it)->y, static_cast<float>((*it)->mWidth), 
                                     static_cast<float>((*it)->mHeight) + _playerHero->y);

            if (_debug)
            {
                _debugRectsToDraw.emplace_back(utils::buildBorderLines(
                    findPlayer, sf::Color::Transparent, sf::Color::Black, 1.f
                ));
            }

            std::size_t distance = 0;

            while (distance < 10)
            {
                if (findPlayer.intersects(playerRect) && _playerHero->mLife)
                {
                    (*it)->mIsAttacked = true;
                    break;
                }

                findPlayer.top += 30.f;

                ++distance;
            }
        }

        if (_currentLevelNumber == 1 && (*it)->mTypeID == Type::ID::ClosingGate &&
            !(*it)->mIsAttacked && _playerHero->mLife)
        {
            auto& gate = static_cast<Gate&>(**it);
            auto doorway = gate.getRect();
            doorway.top = gate.mWaySizeDown;
            if (doorway.intersects(playerRect))
            {
                gate.close();
            }
        }

        /// Opening of the gates.
        if ((*it)->mTypeID == Type::ID::OpeningGate && !(*it)->mIsStarted)
        {
            if (_currentLevelNumber == 2)
            {
                (*it)->mIsStarted = _playerInfo.canOpenCastleGate((*it)->mMapId);
            }
            else if ((*it)->type == "3" && _playerInfo.mQuests.at(PlayerInfo::Quest::TalkWithOswald))
            {
                (*it)->mIsStarted = true;
            }
            else if ((*it)->type == "4" && _playerHero->mActivatedGate)
            {
                (*it)->mIsStarted = true;
            }
            else if ((*it)->type == "5" && _playerInfo.mQuests.at(PlayerInfo::Quest::KillShadow))
            {
                (*it)->mIsStarted = true;
            }
        }

        if ((*it)->mTypeID == Type::ID::AlliedBullet && (*it)->mLife &&
            static_cast<const Bullet&>(**it).mCanHitBoss)
        {
            _worldContext.handleCollisions(**it);
        }

        /// If the rectangle of the sprite of the object intersects with the player...
        if ((*it)->getRect().intersects(playerRect))
        {
            /// If faced with Ghost...
            if ((*it)->mTypeID == Type::ID::Ghost)
            {
                if (_playerHero->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                        (*it)->mSprite.scale(-1.f, 1.f);
                    }

                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;

                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        // The player bounces off the enemy.
                        _playerHero->dy = -0.1f;
                        //p.mSpeed = 0.5f * (*it)->dx;
                        //(*it)->isBack = false;
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with Golem...
            if ((*it)->mTypeID == Type::ID::Golem)
            {
                // If the Golem is not activated.
                if (!(*it)->mIsStarted)
                {
                    (*it)->mIsStarted = true;
                }
                else if (_playerHero->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                    }

                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;
            
                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with DarkSoldier...
            if ((*it)->mTypeID == Type::ID::DarkSoldier)
            {
                if (_playerHero->mHitpoints > 0 && (*it)->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                    }

                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;

                    if ((*it)->mIsHitted)
                    {
                        teleportingSoldier = it->get();
                    }
                }
            }

            /// If faced with Goblin...
            if ((*it)->mTypeID == Type::ID::Goblin)
            {
                if (_playerHero->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                    }
                    
                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;
                    
                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with MinotaurMage...
            if ((*it)->mTypeID == Type::ID::MinotaurMage)
            {
                if (_playerHero->mHitpoints > 0)
                {
                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;
                    
                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= (*it)->mDamage;
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with Dwarf...
            if ((*it)->mTypeID == Type::ID::Dwarf)
            {
                // If the Dwarf is not activated.
                if (!(*it)->mIsStarted)
                {
                    (*it)->mIsStarted = true;
                }
                else if (_playerHero->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                        (*it)->mSprite.scale(-1.f, 1.f);
                    }
                    
                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;
                    
                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with DwarvenCommander...
            if ((*it)->mTypeID == Type::ID::DwarvenCommander)
            {
                // If the DwarvenCommander is not activated.
                if (!(*it)->mIsStarted)
                {
                    (*it)->mIsStarted = true;
                    // Next create two more dwarves conventional type, if aggroes dwarven commander.
                    if (!(*it)->mIsSpawn)
                    {
                        // Keep the new targets before arrows already in flight.
                        const auto arrow = std::find_if(it, _entities.end(), [](const auto& actor)
                        {
                            return actor->mTypeID == Type::ID::AlliedBullet;
                        });
                        if (_playerHero->dx >= 0.f)
                        {
                            std::unique_ptr<Entity> first_dwarf = std::make_unique<Dwarf>(
                                Type::ID::Dwarf, _textures, _fonts, *_level,
                                (*it)->x - 30.f, (*it)->y, 40, 27, 
                                (*it)->type, Dwarf::DwarfType::Dwarf
                            );
                            first_dwarf->mIsStarted = true;
                            _entities.insert(arrow, std::move(first_dwarf));

                            std::unique_ptr<Entity> second_dwarf = std::make_unique<Dwarf>(
                                Type::ID::DwarfArcher, _textures, _fonts, *_level,
                                (*it)->x + 30.f, (*it)->y, 40, 27,
                                (*it)->type, Dwarf::DwarfType::DwarvenArcher
                            );
                            second_dwarf->mIsStarted = true;
                            second_dwarf->mIsEnabling = false;
                            second_dwarf->dx *= -1.f;
                            second_dwarf->mSprite.scale(-1.f, 1.f);
                            _entities.insert(arrow, std::move(second_dwarf));
                        }
                        else
                        {
                            std::unique_ptr<Entity> first_dwarf = std::make_unique<Dwarf>(
                                Type::ID::Dwarf, _textures, _fonts, *_level,
                                (*it)->x - 30.f, (*it)->y, 40, 27, 
                                (*it)->type, Dwarf::DwarfType::Dwarf);
                            first_dwarf->mIsStarted = true;
                            first_dwarf->dx *= -1.f;
                            first_dwarf->mSprite.scale(-1.f, 1.f);
                            _entities.insert(arrow, std::move(first_dwarf));

                            std::unique_ptr<Entity> second_dwarf = std::make_unique<Dwarf>(
                                Type::ID::DwarfArcher, _textures, _fonts, *_level,
                                (*it)->x + 30.f, (*it)->y, 40, 27,
                                (*it)->type, Dwarf::DwarfType::DwarvenArcher);
                            second_dwarf->mIsStarted = true;
                            second_dwarf->mIsEnabling = false;
                            _entities.insert(arrow, std::move(second_dwarf));
                        }
                        (*it)->mIsSpawn = true;
                    }
                }
                else if (_playerHero->mHitpoints > 0)
                {
                    if (!(*it)->mIsBack && ((_playerHero->x - (*it)->x > 0.f && (*it)->dx < 0.f) ||
                        (_playerHero->x - (*it)->x < 0.f && (*it)->dx > 0.f)))
                    {
                        (*it)->mIsBack = true;
                        (*it)->dx = -(*it)->dx;
                        (*it)->mSprite.scale(-1.f, 1.f);
                    }

                    (*it)->mIsAttacked = true;
                    (*it)->mCurrentFrame = 0.f;
                    
                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with Tentacle...
            if ((*it)->mTypeID == Type::ID::Tentacle)
            {
                // If the Tentacle is not activated.
                if (!(*it)->mIsStarted)
                {
                    (*it)->mIsStarted = true;
                }
                else if (_playerHero->mHitpoints > 0)
                {
                    (*it)->mIsAttacked = true;

                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= melee::damage(*_playerHero, **it);
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }

            /// If faced with Flamestrike...
            if ((*it)->mTypeID == Type::ID::Flamestrike)
            {
                if (_playerHero->mHitpoints > 0)
                {
                    (*it)->mIsAttacked = true;

                    if ((*it)->mIsHitted)
                    {
                        _playerHero->mHitpoints -= (*it)->mDamage;
                        (*it)->mIsHitted = false;
                        std::cout << "Hit\n";
                    }
                }
            }
        }

        /// If faced two objects: Player and EnemyBullet...
        if (playerRect.intersects((*it)->getRect()) && 
            (*it)->mTypeID == Type::ID::EnemyBullet && _playerHero->mHitpoints > 0)
        {
            _playerHero->mHitpoints -= (*it)->mDamage;
            (*it)->mLife = false;
        }

        /// If faced two objects: Player and Rock...
        if (playerRect.intersects((*it)->getRect()) && (*it)->mTypeID == Type::ID::Rock &&
            (*it)->mIsAttacked && !(*it)->mIsEnd && _playerHero->mHitpoints > 0)
        {
            _playerHero->mHitpoints = 0;
        }

        /// If faced two objects: Player and Gate...
        if (playerRect.intersects((*it)->getRect()) &&
            ((*it)->mTypeID == Type::ID::OpeningGate || (*it)->mTypeID == Type::ID::ClosingGate ||
            (*it)->mTypeID == Type::ID::OpenClosingGate)  && _playerHero->mHitpoints > 0)
        {
            if (((*it)->mTypeID == Type::ID::ClosingGate || (*it)->mTypeID == Type::ID::OpenClosingGate) &&
                (_playerHero->y <= (*it)->y + (*it)->mHeight) &&
                (_playerHero->y + _playerHero->mWidth >= (*it)->y + (*it)->mHeight))
            {
                _playerHero->mHitpoints = 0;
            }

            if (_playerHero->dx > 0.f)
            {
                _playerHero->x = (*it)->x - _playerHero->mWidth;
                _playerHero->dx = 0.f;
            }
            if (_playerHero->dx < 0.f)
            {
                _playerHero->x = (*it)->x + (*it)->mWidth;
                _playerHero->dx = 0.f;
            }
            else
            {
                _playerHero->x = (*it)->x + (_playerHero->mState == Player::State::Right ?
                                             -_playerHero->mWidth : (*it)->mWidth);
                _playerHero->dx = 0.f;
            }
        }

#ifdef TIMLE_DEVELOPER
        if (playerRect.intersects((*it)->getRect()))
        {
            if (it->get() == teleportingSoldier)
            {
                soldierContact = _playerInfo.actorContacts.size();
            }
            _playerInfo.noteContact(**it, healthBefore - _playerHero->mHitpoints);
        }
#endif
        /// If faced two objects: Player and DialogPerson...
#ifndef TIMLE_DEVELOPER
        if (_currentLevelNumber == 1 && (*it)->mTypeID == Type::ID::Heinrich &&
            playerRect.intersects((*it)->getRect()))
        {
            _playerHero->mCheckpointContact = checkpoints::Heinrich;
        }
#endif
        if (_currentLevelNumber == 1 && playerRect.intersects((*it)->getRect()) &&
            ((*it)->mTypeID == Type::ID::Oswald ||
            (*it)->mTypeID == Type::ID::Heinrich) && !(*it)->mIsEnd &&
            _playerHero->mHitpoints > 0)
        {
            (*it)->mIsEnd = true;
            _playerHero->mDialogNumber = std::stoi((*it)->type);

            switch ((*it)->mTypeID)
            {
                case Type::ID::Oswald:
                    _playerInfo.mQuests.at(PlayerInfo::Quest::TalkWithOswald) = true;
                    break;
                case Type::ID::Heinrich:
                    _playerInfo.mQuests.at(PlayerInfo::Quest::TalkWithHeinrich) = true;
                    break;
                default:
                    std::cout << "Invalid dialog person type\n";
                    break;
            }
        }

        const bool mapRock = (*it)->mTypeID == Type::ID::Rock &&
                             !static_cast<const Rock&>(**it).isGolemDrop();
        if (mapRock && (*it)->mIsEnd && !(*it)->mIsSpawn &&
            _playerHero->mHitpoints > 0 && !_worldContext.isGolemDarkActive())
        {
            (*it)->mIsSpawn = true;

            // Temporary object.
            object tempObject;
            tempObject.id = -static_cast<int>(_level->objects.size()) - 1;
            tempObject.name = "solid";
            tempObject.type = (*it)->type;
            tempObject.sprite = (*it)->mSprite;

            tempObject.rect = sf::FloatRect((*it)->x, (*it)->y, static_cast<float>((*it)->mWidth),
                                            static_cast<float>((*it)->mHeight));
            _level->objects.push_back(tempObject);
            _playerHero->mLevelObjects.emplace_back(std::move(tempObject));
        }

        /// Add the closed gate in the solid objects to check collisions.
        if (_currentLevelNumber != 2 && (*it)->mTypeID == Type::ID::ClosingGate &&
            (*it)->mIsEnd && !(*it)->mIsSpawn &&
            _playerHero->mHitpoints > 0)
        {
            addClosedGate(**it);
        }

        /// Collision detection between objects.
        const int beforeImpact = (*it)->mHitpoints;
        for (auto it2 = it; it2 != _entities.end(); ++it2)
        {
            if ((*it2)->mTypeID == Type::ID::AlliedBullet && !(*it2)->mLife)
            {
                continue;
            }

            // This must be different objects.
            if (*it != *it2)
            {
                auto entityRect = (*it)->getRect();
                auto objectRect = (*it2)->getRect();

                auto entityBodyRect = (*it)->getBodyRect();

                /// If faced two objects: Enemy and Rock...
                if (entityRect.intersects(objectRect) &&
                    (*it)->mTypeID != Type::ID::Rock && (*it2)->mTypeID == Type::ID::Rock &&
                    (*it2)->mIsAttacked && !(*it2)->mIsEnd && (*it)->mHitpoints > 0)
                {
                    (*it)->mHitpoints = 0;
                    (*it)->mIsStarted = true;
                    (*it)->mIsEnd = true;
                    (*it)->mIsSpawn = true;
                }

                /// If faced two objects: Bullet and Gate...
                if (entityRect.intersects(objectRect) &&
                    ((*it2)->mTypeID == Type::ID::AlliedBullet ||
                        (*it2)->mTypeID == Type::ID::EnemyBullet) &&
                    ((*it)->mTypeID == Type::ID::OpeningGate ||
                        (*it)->mTypeID == Type::ID::ClosingGate ||
                        (*it)->mTypeID == Type::ID::OpenClosingGate))
                {
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Bullet and Rock...
                if (entityRect.intersects(objectRect) &&
                    ((*it2)->mTypeID == Type::ID::AlliedBullet ||
                        (*it2)->mTypeID == Type::ID::EnemyBullet) &&
                    mapRock && !_worldContext.isGolemDarkActive())
                {
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Ghost and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::Ghost &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Golem and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::Golem &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet &&
                    (*it)->mHitpoints > 0 && (*it)->mIsEnd)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Golem and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::DarkSoldier &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        _playerInfo.defeatCastleGuard((*it)->mMapId);
                    }
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Shadow and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::Shadow &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet &&
                    (*it)->mHitpoints > 0 && (*it)->mIsEnd)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    (*it2)->mLife = false;
                }

                /// If faced two objects: Goblin and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::Goblin &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        _effects.emplace_back(
                            std::make_unique<Bloodsplat>(Type::ID::Bloodsplat,
                                                         _textures.get(Textures::ID::Bloodsplat),
                                                         (*it)->x, (*it)->y, 48, 24)
                        );
                    }

                    (*it2)->mLife = false;
                }

                /// If faced two objects: MinotaurMage and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::MinotaurMage &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        _effects.emplace_back(
                            std::make_unique<Bloodsplat>(Type::ID::Bloodsplat,
                                                         _textures.get(Textures::ID::Bloodsplat),
                                                         (*it)->x + 7.f, (*it)->y + 7.f, 48, 24)
                        );
                    }

                    (*it2)->mLife = false;
                }

                /// If faced two objects: Dwarf and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::Dwarf &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0 &&
                    (*it)->mIsEnd)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        addDwarfBlood(entityBodyRect);
                    }

                    (*it2)->mLife = false;
                }

                /// If faced two objects: DwarfArcher and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::DwarfArcher &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0 &&
                    (*it)->mIsEnd)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        addDwarfBlood(entityBodyRect);
                    }

                    (*it2)->mLife = false;
                }

                /// If faced two objects: DwarvenCommander and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::DwarvenCommander &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0 &&
                    (*it)->mIsEnd)
                {
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if ((*it)->mHitpoints <= 0)
                    {
                        addDwarfBlood(entityBodyRect);
                    }

                    (*it2)->mLife = false;

                    if ((*it)->mIsEnabling && (*it)->mHitpoints <= 0)
                    {
                        _playerInfo.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM) = true;
                        _playerHero->mDialogNumber = 4;
                    }
                }

                /// If faced two objects: DarkArcher and Bullet...
                if (entityBodyRect.intersects(objectRect) &&
                    (*it)->mTypeID == Type::ID::DarkArcher &&
                    (*it2)->mTypeID == Type::ID::AlliedBullet && (*it)->mHitpoints > 0)
                {
                    const bool runeGuard = _currentLevelNumber == 3 && (*it)->mMapId == PlayerInfo::RuneGuard;
                    if (runeGuard && !_playerInfo.mQuests.at(PlayerInfo::Quest::FightRuneGuard))
                    {
                        continue;
                    }
                    (*it)->mHitpoints -= (*it2)->mDamage;
                    if (runeGuard)
                    {
                        _runeGuardBar->update((*it)->mHitpoints);
                    }
                    if ((*it)->mHitpoints <= 0)
                    {
                        _playerInfo.defeatCastleGuard((*it)->mMapId);
                        if (_currentLevelNumber == 2 && (*it)->mMapId == PlayerInfo::RuneBearer)
                        {
                            _playerHero->mDialogNumber = 27;
                        }
                        if (runeGuard)
                        {
                            _playerHero->mDialogNumber = 30;
                        }
                        _effects.emplace_back(
                            std::make_unique<Bloodsplat>(Type::ID::Bloodsplat,
                                                         _textures.get(Textures::ID::Bloodsplat),
                                                         (*it)->x + 11.f, (*it)->y + 22.f, 48, 24)
                        );
                    }

                    (*it2)->mLife = false;
                }
            }
        }

        if ((*it)->mHitpoints < beforeImpact && (*it)->mHitpoints > 0)
        {
            if (auto* enemy = dynamic_cast<Enemy*>(it->get()); enemy && enemy->canReact())
            {
                wounded.push_back(enemy);
            }
        }

        // An incoming hit on the release tick can still kill the archer.
        if ((*it)->mTypeID == Type::ID::DwarfArcher || (*it)->mTypeID == Type::ID::DarkArcher)
        {
            updateArcher(**it);
        }
    }

    // Resolve every impact before a turn can move an ally's hit box or change a death pose.
    if (!wounded.empty() && _playerHero->mLife && _playerHero->mHitpoints > 0)
    {
        for (const auto& actor : _entities)
        {
            auto* enemy = dynamic_cast<Enemy*>(actor.get());
            if (enemy && enemy->canReact() &&
                std::any_of(wounded.begin(), wounded.end(), [&](const Enemy* hurt)
                {
                    return enemy == hurt || reactions::nearby(hurt->getRect(), enemy->getRect(),
                                                              _level->objects);
                }))
            {
                enemy->face(_playerHero->getCenter().x);
            }
        }
    }

    for (const auto& missile : _guidedProjectiles)
    {
        /// If faced two objects: Player and MagicArrow...
        if (playerRect.intersects(missile->getRect()) &&
            missile->mTypeID == Type::ID::MagicArrow && _playerHero->mHitpoints > 0)
        {
#ifdef TIMLE_DEVELOPER
            _playerInfo.noteContact(*missile, static_cast<int>(missile->mDamage));
#endif
            _playerHero->mHitpoints -= missile->mDamage;
            missile->mLife = false;
        }
    }

    // Resolve damage and gate collisions before moving the hero.
    if (teleportingSoldier)
    {
#ifdef TIMLE_DEVELOPER
        const int healthBefore = _playerHero->mHitpoints;
#endif
        teleportPlayer(*teleportingSoldier);
#ifdef TIMLE_DEVELOPER
        _playerInfo.actorContacts.at(soldierContact).damage = healthBefore - _playerHero->mHitpoints;
#endif
    }
}

void World::teleportPlayer(const Entity& soldier)
{
    const auto body = _playerHero->getRect();
    if (soldier.mHitpoints <= 0 || _playerHero->mHitpoints <= 0 ||
        !_playerHero->mOnGround || _playerHero->dy < 0.f || _playerHero->mOnPlatform != 0.f ||
        !body.intersects(soldier.getRect()))
    {
        return;
    }

    std::vector<sf::FloatRect> barriers;
    std::vector<sf::FloatRect> enemies;
    for (const auto& actor : _entities)
    {
        const auto id = actor->mTypeID;
        if (id == Type::ID::OpeningGate || id == Type::ID::ClosingGate ||
            id == Type::ID::OpenClosingGate || id == Type::ID::Rock ||
            id == Type::ID::MovingPlatform)
        {
            barriers.push_back(actor->getRect());
        }
        else if (actor.get() != &soldier && actor->mHitpoints > 0 &&
                 dynamic_cast<const Enemy*>(actor.get()))
        {
            enemies.push_back(actor->getRect());
        }
    }

    const float x = teleport::destination(body, soldier.getRect(), _level->pixelSize(),
                                          _playerHero->mLevelObjects, barriers, enemies);
    if (x != body.left)
    {
        _playerHero->mSprite.move(x - body.left, 0.f);
        _playerHero->x = x;
    }
    else
    {
        _playerHero->mHitpoints -= static_cast<int>(soldier.mDamage);
    }
}

void World::handleEvent()
{
}
