#include <catch2/catch_test_macros.hpp>

#include "Interface/tile_layer.hpp"


TEST_CASE("The camera draws the first and last tiles without crossing a row")
{
    const sf::Vector2u tileSize(16, 16);
    const sf::Vector2u grid(470, 350);

    const auto left = tile_layer::visible_tiles({-25, 2900, 665, 385}, tileSize, grid);
    CHECK(left == sf::IntRect(0, 181, 40, 25));

    const auto corner = tile_layer::visible_tiles({7503.5f, 5583.5f, 665, 385}, tileSize, grid);
    CHECK(corner == sf::IntRect(468, 348, 2, 2));

    const auto top = tile_layer::visible_tiles({-25, -25, 41.5f, 41.5f}, tileSize, grid);
    CHECK(top == sf::IntRect(0, 0, 2, 2));

    const auto outside = tile_layer::visible_tiles({7520, 5600, 640, 360}, tileSize, grid);
    CHECK(outside == sf::IntRect());
}
