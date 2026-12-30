#include <catch2/catch_test_macros.hpp>

#include "Enemies/teleport.hpp"


namespace
{
    object obstacle(const char* name, float x, float y, float width, float height)
    {
        object obj;
        obj.name = name;
        obj.rect = {x, y, width, height};
        return obj;
    }

    const sf::FloatRect hero(500, 300, 20, 30);
    const sf::FloatRect soldier(490, 300, 20, 30);
    const sf::Vector2u bounds(1000, 500);
}

TEST_CASE("A soldier needs 30 updates after contact and cannot fire again until separation")
{
    teleport::Charge charge;
    for (int tick = 1; tick < 30; ++tick)
    {
        REQUIRE_FALSE(charge.advance(true));
    }
    REQUIRE_FALSE(charge.advance(false));
    for (int tick = 1; tick <= 90; ++tick)
    {
        CAPTURE(tick);
        CHECK(charge.advance(true) == (tick == 30));
    }
    REQUIRE_FALSE(charge.advance(false));
    for (int tick = 1; tick <= 60; ++tick)
    {
        CHECK_FALSE(charge.advance(true));
    }
    REQUIRE_FALSE(charge.advance(false));
    REQUIRE_FALSE(charge.advance(false));
    for (int tick = 1; tick <= 60; ++tick)
    {
        CAPTURE(tick);
        CHECK(charge.advance(true) == (tick == 30));
    }
}

TEST_CASE("Teleport range starts at the hero and stops at the map edge")
{
    const std::vector<object> floor{obstacle("solid", 0, 330, 1000, 10)};
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {}) == 660);
    CHECK(teleport::destination(hero, {510, 300, 20, 30}, bounds, floor, {}, {}) == 340);
    CHECK(teleport::destination(hero, soldier, {600, 500}, floor, {}, {}) == 580);
    CHECK(teleport::destination(hero, soldier, {600, 329}, floor, {}, {}) == 500);
}

TEST_CASE("The entire teleport path needs continuous support at the original height")
{
    std::vector<object> floor{obstacle("solid", 560, 330, 200, 8),
                              obstacle("solid", 540, 330, 20, 8),
                              obstacle("solid", 450, 330, 92, 8)};
    REQUIRE(teleport::destination(hero, soldier, bounds, floor, {}, {}) == 660);
    floor[1].rect.width -= 1;
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {}) == 539);
    floor[1].rect.top += 1;
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {}) == 522);
    floor[2].rect.width = 69;
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {}) == 450);
}

TEST_CASE("A hero over a pit can retreat onto one continuous floor")
{
    const auto floor = obstacle("solid", 508, 330, 100, 8);
    const auto opposite = obstacle("solid", 420, 330, 87, 8);
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {}, {}) == 588);
    CHECK(teleport::destination(hero, soldier, bounds, {floor, opposite}, {}, {}) == hero.left);
    CHECK(teleport::destination(hero, soldier, bounds, {opposite, floor}, {}, {}) == hero.left);
    CHECK(teleport::destination(hero, soldier, bounds,
                                {obstacle("solid", 520, 330, 88, 8)}, {}, {}) == hero.left);
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {{515, 300, 4, 30}}, {})
          == hero.left);
    CHECK(teleport::destination(hero, soldier, bounds, {obstacle("solid", 518, 330, 90, 8)},
                                {}, {{537, 300, 71, 30}})
          == hero.left);
}

TEST_CASE("A soldier needs a full tile of travel even when the other side is clear")
{
    const auto floor = obstacle("solid", 440, 330, 96, 8);
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {}, {}) == 516);
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {}, {{535, 300, 20, 30}})
          == 440);
    CHECK(teleport::destination(hero, soldier, bounds,
                                {obstacle("solid", 440, 330, 81, 8)}, {}, {}) == 440);
}

TEST_CASE("Short patrol floors can block both landings")
{
    const auto narrow = obstacle("solid", 490, 330, 32, 8);
    CHECK(teleport::destination(hero, soldier, bounds, {narrow}, {}, {}) == hero.left);
    const auto ledge = obstacle("solid", 480, 330, 48, 8);
    CHECK(teleport::destination(hero, {488, 300, 20, 30}, bounds, {ledge}, {}, {}) == hero.left);
    CHECK(teleport::destination(hero, {501, 300, 20, 30}, bounds, {ledge}, {}, {}) == 480);
}

TEST_CASE("A teleport cannot skip a low ceiling, step, hazard or moving gate")
{
    const object floor = obstacle("solid", 0, 330, 1000, 10);
    for (const auto& block : {obstacle("solid", 570, 280, 5, 21),
                              obstacle("solid", 570, 328, 4, 10),
                              obstacle("rock", 570, 300, 16, 16),
                              obstacle("door", 570, 300, 16, 16),
                              obstacle("dialogMessage", 570, 300, 16, 16),
                              obstacle("death", 570, 300, 1, 30),
                              obstacle("death", 570, 330, 1, 30)})
    {
        CAPTURE(block.name, block.rect.top);
        CHECK(teleport::destination(hero, soldier, bounds, {floor, block}, {}, {}) == 550);
    }
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {{570, 290, 16, 40}}, {}) == 550);
    CHECK(teleport::destination(hero, soldier, bounds, {floor}, {{570, 260, 16, 40}}, {}) == 660);
}

TEST_CASE("A landing must clear the attacker and the other enemies")
{
    const std::vector<object> floor{obstacle("solid", 440, 330, 130, 10)};
    const sf::FloatRect guard(540, 300, 30, 30);
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {guard}) == 520);
    const sf::FloatRect crowd(529, 300, 41, 30);
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {crowd}) == 440);
    CHECK(teleport::destination(hero, soldier, bounds, floor, {}, {crowd, {440, 300, 50, 30}})
          == hero.left);
    CHECK(teleport::destination(hero, soldier, bounds,
                                {obstacle("solid", 490, 330, 39, 10)}, {}, {}) == hero.left);
}
