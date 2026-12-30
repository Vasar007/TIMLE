#include <catch2/catch_test_macros.hpp>

#include <utility>
#include <vector>

#include "Player/step.hpp"


namespace
{
    object solid(float x, float y, float width, float height)
    {
        object block;
        block.name = "solid";
        block.rect = {x, y, width, height};
        return block;
    }
}

TEST_CASE("A step needs clearance for the full width of the moving hero")
{
    // Step 2273 in level 2, with a ceiling above the trailing edge.
    const sf::FloatRect body(3260, 2993, 20, 30);
    std::vector<object> blocks{solid(3200, 3023, 79, 10), solid(3279, 3021, 4, 10),
                               solid(3259, 2980, 1, 11)};
    REQUIRE(movement::canStepOnto(body, 3259, blocks[1], blocks));
    blocks[2].rect.height += 1;
    CHECK_FALSE(movement::canStepOnto(body, 3259, blocks[1], blocks));
}

TEST_CASE("The hero can walk up a seven-pixel step but not an eight-pixel step")
{
    const sf::FloatRect body(6061, 3842, 20, 30);
    std::vector<object> blocks{solid(6020, 3872, 60, 16), solid(6080, 3865, 4, 8)};
    REQUIRE(movement::canStepOnto(body, 6060, blocks[1], blocks));
    blocks[1].rect.top -= 1;
    CHECK_FALSE(movement::canStepOnto(body, 6060, blocks[1], blocks));
}

TEST_CASE("A one-pixel rise cannot bridge a fourteen-pixel gap")
{
    const sf::FloatRect body(4859, 1825, 20, 30);
    std::vector<object> blocks{solid(4720, 1855, 144, 49), solid(4878, 1854, 18, 18)};
    CHECK_FALSE(movement::canStepOnto(body, 4858, blocks[1], blocks));
    blocks[0].rect.width += 14;
    CHECK(movement::canStepOnto(body, 4858, blocks[1], blocks));
}

TEST_CASE("A one-way tread supports the next step only across a continuous floor")
{
    const sf::FloatRect body(2407, 953, 20, 30);
    std::vector<object> blocks{solid(2408, 983, 4, 10), solid(2404, 979, 4, 18)};
    blocks[0].name = "stair";
    blocks[0].type = "left";
    REQUIRE(movement::canStepOnto(body, 2408, blocks[1], blocks));

    SECTION("A one-pixel gap stops the climb")
    {
        blocks[0].rect.left += 1;
        CHECK_FALSE(movement::canStepOnto(body, 2408, blocks[1], blocks));
    }

    SECTION("A solid ceiling blocks the raised body")
    {
        blocks.push_back(solid(2427, 945, 4, 5));
        CHECK_FALSE(movement::canStepOnto(body, 2408, blocks[1], blocks));
    }
}

TEST_CASE("Overlapping parts of the same landing work in either map order")
{
    // Tread 1229 meets step 1218 and the overlapping landing 2872 in level 2.
    const sf::FloatRect body(5042.56f, 1781, 20, 30);
    std::vector<object> blocks{solid(5044, 1811, 4, 18), solid(5039, 1807, 5, 18),
                               solid(4877, 1807, 166, 17)};
    REQUIRE(movement::canStepOnto(body, 5044, blocks[1], blocks));
    std::swap(blocks[1], blocks[2]);
    CHECK(movement::canStepOnto(body, 5044, blocks[1], blocks));
}

TEST_CASE("An adjacent stair or landing can recover a turn inside an uphill tread")
{
    const sf::FloatRect body(2436, 985, 20, 30);
    std::vector<object> blocks{solid(2440, 1015, 4, 10), solid(2436, 1011, 4, 10)};
    for (auto& block : blocks)
    {
        block.name = "stair";
        block.type = "left";
    }
    REQUIRE(movement::canStepOnto(body, 2437.8f, blocks[1], blocks));
    blocks[0].rect.left += 1;
    CHECK_FALSE(movement::canStepOnto(body, 2437.8f, blocks[1], blocks));
    blocks[0].rect.left -= 1;
    blocks[0].name = "solid";
    CHECK_FALSE(movement::canStepOnto(body, 2437.8f, blocks[1], blocks));
    blocks[0].rect.width = body.width;
    CHECK(movement::canStepOnto(body, 2437.8f, blocks[1], blocks));
}
