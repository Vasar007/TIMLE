#include <catch2/catch_test_macros.hpp>

#include "Enemies/melee.hpp"


TEST_CASE("Turning at impact puts the same melee attacker in front or behind")
{
    using Facing = Player::State;
    CHECK(melee::damage(30, Facing::Left, 100.f, 99.5f) == 30);
    CHECK(melee::damage(30, Facing::Right, 100.f, 99.5f) == 45);
    CHECK(melee::damage(50, Facing::Left, 100.f, 100.5f) == 75);
    CHECK(melee::damage(50, Facing::Right, 100.f, 100.5f) == 50);
}

TEST_CASE("The idle hero faces right and a centered melee hit has no bonus")
{
    using Facing = Player::State;
    CHECK(melee::damage(20, Facing::Idle, 100.f, 99.f) == 30);
    CHECK(melee::damage(20, Facing::Idle, 100.f, 101.f) == 20);
    for (auto facing : {Facing::Left, Facing::Right, Facing::Idle})
    {
        CAPTURE(facing);
        CHECK(melee::damage(150, facing, 100.5f, 100.5f) == 150);
    }
}
