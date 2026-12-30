#include <catch2/catch_test_macros.hpp>

#include "Interface/tile_layer.hpp"


TEST_CASE("The visible tile range stays inside the grid at every map edge")
{
    const sf::Vector2u tileSize(16, 16);
    const sf::Vector2u grid(470, 350);

    const auto left = tile_layer::visible_tiles({-25, 2900, 665, 385}, tileSize, grid);
    CAPTURE(left.left, left.top, left.width, left.height);
    CHECK(left == sf::IntRect(0, 181, 40, 25));

    const auto corner = tile_layer::visible_tiles({7503.5f, 5583.5f, 665, 385}, tileSize, grid);
    CAPTURE(corner.left, corner.top, corner.width, corner.height);
    CHECK(corner == sf::IntRect(468, 348, 2, 2));

    const auto top = tile_layer::visible_tiles({-25, -25, 41.5f, 41.5f}, tileSize, grid);
    CAPTURE(top.left, top.top, top.width, top.height);
    CHECK(top == sf::IntRect(0, 0, 2, 2));

    const auto outside = tile_layer::visible_tiles({7520, 5600, 640, 360}, tileSize, grid);
    CAPTURE(outside.left, outside.top, outside.width, outside.height);
    CHECK(outside == sf::IntRect());
}
