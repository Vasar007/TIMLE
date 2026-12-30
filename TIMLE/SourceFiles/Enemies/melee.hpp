#pragma once

#include "Player/player.hpp"


namespace melee
{
    constexpr int damage(int base, Player::State facing, float heroCenterX, float attackerCenterX)
    {
        // The idle pose faces right.
        const bool behind = facing == Player::State::Left ? attackerCenterX > heroCenterX
                                                          : attackerCenterX < heroCenterX;
        return behind ? base + base / 2 : base;
    }

    inline int damage(const Player& hero, const Entity& attacker)
    {
        return damage(static_cast<int>(attacker.mDamage), hero.mState,
                      hero.getCenter().x, attacker.getCenter().x);
    }
}
