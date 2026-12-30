#include "Utils/utility.hpp"

#include "Enemies/enemy.hpp"
#include "Enemies/reactions.hpp"


namespace
{
    const std::map<Type::ID, EntityData> ENEMY_TABLE = initializeEnemyData();
}

Enemy::Enemy(const Type::ID id, const TextureHolder&, const FontHolder&, const level& lvl,
             const float X, const float Y, const int width, const int height, 
             const std::string& type)
: Entity(id, X, Y, width, height, ENEMY_TABLE.at(id).mSpeed, ENEMY_TABLE.at(id).mHitpoints,
         ENEMY_TABLE.at(id).mDamage, type, ENEMY_TABLE.at(id).mCalcBodyRect)
, mMap(&lvl)
, mCounter(0)
, mIsTurned(false)
{
    // Инициализируем.получаем нужные объекты для взаимодействия врага с картой
    for (const auto& object : lvl.get_objects("enemyBorder"))
    {
        if (object.type == type)
        {
            mLevelObjects.push_back(object);
        }
    }
    utils::append(mLevelObjects, lvl.get_objects("death"));
}

bool Enemy::canReact() const
{
    if (!mLife || mHitpoints <= 0)
    {
        return false;
    }
    switch (mTypeID)
    {
        case Type::ID::Golem:
        case Type::ID::Dwarf:
        case Type::ID::DwarfArcher:
        case Type::ID::DwarvenCommander:
            return mIsEnd;
        case Type::ID::Ghost:
        case Type::ID::Goblin:
        case Type::ID::DarkSoldier:
        case Type::ID::DarkArcher:
        case Type::ID::MinotaurMage:
            return true;
        default:
            return false;
    }
}

void Enemy::face(float targetX)
{
    mIsTurned = false;
    mMoveTimer = 0.f;
    const float center = getCenter().x;
    if ((targetX - center) * dx >= 0.f)
    {
        return;
    }
    dx = -dx;

    // Hits arrive after animation. Mirror the current frame around the same pivot.
    float offset;
    switch (mTypeID)
    {
        case Type::ID::Dwarf:
        case Type::ID::DwarfArcher:
        case Type::ID::DwarvenCommander:
            offset = 10.f;
            break;
        case Type::ID::DarkArcher:
            offset = -10.f;
            break;
        case Type::ID::MinotaurMage:
            offset = -12.f;
            break;
        case Type::ID::Ghost:
            offset = 15.f;
            break;
        default:
            // Goblins, golems and soldiers select a sprite row from dx.
            return;
    }
    mSprite.scale(-1.f, 1.f);
    mSprite.setPosition(center + (dx > 0.f ? offset : -offset), mSprite.getPosition().y);
}

void Enemy::pursue(const sf::FloatRect& hero, int facing)
{
    mPursuing = false;
    if (mTypeID != Type::ID::Goblin && mTypeID != Type::ID::Golem &&
        mTypeID != Type::ID::Dwarf && mTypeID != Type::ID::DwarvenCommander &&
        mTypeID != Type::ID::Ghost)
    {
        return;
    }

    const float targetX = hero.left + hero.width / 2.f;
    if (canReact() && !mIsAttacked && mOnGround && (targetX - getCenter().x) * facing > 0.f &&
        !getRect().intersects(hero) && (mTerrain.empty() || reactions::canStartChase(getRect(), mTerrain)) &&
        reactions::nearby(getRect(), hero, mMap->objects))
    {
        face(targetX);
        mPursuing = true;
    }
}

float Enemy::stride(float dt) const
{
    return dx * dt * (mPursuing ? 1.5f : 1.f);
}

void Enemy::fall(float dt, float gravity)
{
    if (mRise > 0.f)
    {
        dy = 0.f;
        return;
    }
    dy += gravity * dt;
    y += dy * dt;
    checkCollisionWithMap(0.f, dy);
}

void Enemy::loadTerrain(float floor)
{
    // Only keep solids in this patrol. A landed rock or closed gate adds a map object.
    mObjectCount = mMap->objects.size();
    mTerrain.clear();
    for (const auto& border : mLevelObjects)
    {
        const auto& zone = border.rect;
        if (border.name != "enemyBorder" || zone.top != floor ||
            !zone.contains(getCenter().x, floor))
        {
            continue;
        }
        for (const auto& obstacle : mMap->objects)
        {
            const auto& rect = obstacle.rect;
            if (obstacle.name != "solid" || rect.left >= zone.left + zone.width ||
                rect.left + rect.width <= zone.left || rect.top > floor + 1.f)
            {
                continue;
            }
            mTerrain.push_back(rect);
        }
        // Patrols 5 and 100 in level 2 differ from the terrain by one pixel.
        if (std::none_of(mTerrain.begin(), mTerrain.end(), [floor](const auto& rect)
            { return rect.top == floor; }))
        {
            for (auto& rect : mTerrain)
            {
                if (std::abs(rect.top - floor) == 1.f)
                {
                    rect.top = floor;
                }
            }
        }
        // Archer 3396 starts over empty space. Keep its original border-only patrol.
        if (mRise == 0.f && std::none_of(mTerrain.begin(), mTerrain.end(), [&](const auto& rect)
            { return rect.top == floor && rect.left < x + mWidth && rect.left + rect.width > x; }))
        {
            mTerrain.clear();
        }
        std::sort(mTerrain.begin(), mTerrain.end(), [](const auto& a, const auto& b)
        {
            return a.left < b.left;
        });
        break;
    }
}

void Enemy::walk(float dt)
{
    const auto body = getRect();
    const float floor = body.top + body.height + mRise;
    if (!mIsAttacked && !mIsTurned)
    {
        if (mOnGround && dy == 0.f && mObjectCount != mMap->objects.size())
        {
            loadTerrain(floor);
        }
        x += stride(dt);
    }

    // Clip the move before testing the tread. A step never extends a patrol.
    checkCollisionWithMap(dx, 0.f);
    if (x == body.left || !mOnGround || dy != 0.f || mTerrain.empty())
    {
        return;
    }
    const auto feet = reactions::nextFeet(body, x, floor, static_cast<float>(mMap->get_tile_size().y),
                                          mTerrain);
    if (feet)
    {
        const float top = std::min(body.top, *feet - body.height);
        const sf::FloatRect raised(std::min(x, body.left), top,
                                   body.width + std::abs(x - body.left), floor - top);
        if (std::none_of(mLevelObjects.begin(), mLevelObjects.end(), [&](const object& obstacle)
            { return raised.intersects(obstacle.rect); }))
        {
            mRise = floor - *feet;
            y = *feet - body.height;
            return;
        }
    }

    // Existing patrol borders can span a stairwell or a gap in the player floor.
    // A chase or a raised step still needs continuous support.
    if (mPursuing || mRise > 0.f)
    {
        x = body.left;
        mIsTurned = true;
    }
}
