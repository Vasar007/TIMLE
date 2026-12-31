#include <catch2/catch_test_macros.hpp>

#include "Enemies/reactions.hpp"


TEST_CASE("A call reaches allies on the same floor until a wall blocks it")
{
    const sf::FloatRect caller(20, 50, 40, 30);
    const sf::FloatRect ally(180, 50, 40, 30);
    object barrier;
    barrier.name = "solid";
    barrier.rect = {0, 80, 240, 16};
    REQUIRE(reactions::nearby(caller, ally, {barrier}));
    CHECK_FALSE(reactions::nearby(caller, {181, 50, 40, 30}, {barrier}));
    CHECK_FALSE(reactions::nearby(caller, {80, 2, 40, 30}, {}));
    barrier.rect = {100, 0, 1, 80};
    CHECK_FALSE(reactions::nearby(caller, ally, {barrier}));
    CHECK_FALSE(reactions::nearby(ally, caller, {barrier}));
}

TEST_CASE("The mage detects the hero in a circle on either side")
{
    const sf::Vector2f mage(500, 300);
    CHECK(reactions::mageSees(mage, {320, 60}));
    CHECK(reactions::mageSees(mage, {680, 540}));
    CHECK_FALSE(reactions::mageSees(mage, {319, 60}));
    CHECK_FALSE(reactions::mageSees(mage, {799, 599}));
}

TEST_CASE("A patrol can climb one tile in either direction and return to the floor")
{
    const sf::FloatRect body(40, 50, 40, 30);
    const std::vector<sf::FloatRect> ground{{0, 64, 40, 16}, {40, 80, 40, 16}, {80, 64, 40, 16}};
    CHECK(reactions::nextFeet(body, 41, 80, 16, ground) == 64.f);
    CHECK(reactions::nextFeet(body, 39, 80, 16, ground) == 64.f);
    CHECK(reactions::nextFeet({41, 34, 40, 30}, 42, 80, 16, ground) == 64.f);
    CHECK(reactions::nextFeet({41, 34, 40, 30}, 40, 80, 16, ground) == 80.f);
    CHECK_FALSE(reactions::nextFeet(body, 41, 80, 15, ground));
}

TEST_CASE("A patrol cannot cross a gap or climb through a ceiling or wall")
{
    const sf::FloatRect body(40, 50, 40, 30);
    std::vector<sf::FloatRect> ground{{0, 80, 80, 16}};
    CHECK_FALSE(reactions::nextFeet(body, 41, 80, 16, ground));
    ground.emplace_back(81.f, 64.f, 50.f, 16.f);
    CHECK_FALSE(reactions::nextFeet(body, 42, 80, 16, ground));
    CHECK_FALSE(reactions::nextFeet({41, 50, 40, 30}, 42, 80, 16, ground));
    ground.back().left = 80;
    REQUIRE(reactions::nextFeet(body, 42, 80, 16, ground) == 64.f);
    ground.insert(ground.begin() + 1, sf::FloatRect(40, 30, 1, 5));
    CHECK_FALSE(reactions::nextFeet(body, 42, 80, 16, ground));
    ground[1] = {80, 10, 1, 70};
    CHECK_FALSE(reactions::nextFeet(body, 42, 80, 16, ground));
    ground[1] = {80, 63, 20, 17};
    CHECK_FALSE(reactions::nextFeet(body, 42, 80, 16, ground));
}

TEST_CASE("A commander above the stairwell keeps patrolling until the floor supports a chase")
{
    const std::vector<sf::FloatRect> ground{{3296, 5055, 4, 18}, {3376, 5055, 60, 17}};
    CHECK_FALSE(reactions::canStartChase({3330, 5028, 40, 27}, ground));
    CHECK_FALSE(reactions::canStartChase({3355, 5028, 40, 27}, ground));
    CHECK(reactions::canStartChase({3356, 5028, 40, 27}, ground));
}
