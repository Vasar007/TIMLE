#include <algorithm>
#include <cmath>

#include "Interface/tile_layer.hpp"


tile_layer::tile_layer(const sf::Texture& tileset, const sf::Vector2u tile_size,
                       const unsigned int level_width, const unsigned int level_height)
: _tile_size(tile_size)
, _level_width(level_width)
, _level_height(level_height)
, _vertices(sf::Quads, level_width * level_height * k_points_number) // Resize the vertex array to fit the level size.
, _drawing_vertices()
, _tileset(tileset)
{
}

void tile_layer::add_tile(const sf::IntRect& textRect, const int x, const int y,
                          const sf::Color color)
{
    // Populate the vertex array, with one quad per tile.

    // Check that left_index of point is not out of range.
    const auto index = get_index_in_array(x, y);
    if (index + 4 > _vertices.getVertexCount()) return;

    // Get a pointer to the current tile's quad.
    sf::Vertex* const quad = &_vertices[index];

    // Define its 4 corners.
    quad[0].position = sf::Vector2f(static_cast<float>(x * _tile_size.x),       static_cast<float>(y * _tile_size.y));
    quad[1].position = sf::Vector2f(static_cast<float>((x + 1) * _tile_size.x), static_cast<float>(y * _tile_size.y));
    quad[2].position = sf::Vector2f(static_cast<float>((x + 1) * _tile_size.x), static_cast<float>((y + 1) * _tile_size.y));
    quad[3].position = sf::Vector2f(static_cast<float>(x * _tile_size.x),       static_cast<float>((y + 1) * _tile_size.y));

    // Define its 4 texture coordinates.
    quad[0].texCoords = sf::Vector2f(static_cast<float>(textRect.left),                  static_cast<float>(textRect.top));
    quad[1].texCoords = sf::Vector2f(static_cast<float>(textRect.left + textRect.width), static_cast<float>(textRect.top));
    quad[2].texCoords = sf::Vector2f(static_cast<float>(textRect.left + textRect.width), static_cast<float>(textRect.top + textRect.height));
    quad[3].texCoords = sf::Vector2f(static_cast<float>(textRect.left),                  static_cast<float>(textRect.top + textRect.height));

    // Define its color.
    quad[0].color = color;
    quad[1].color = color;
    quad[2].color = color;
    quad[3].color = color;
}

void tile_layer::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    // Apply the transform.
    states.transform *= getTransform();

    // Apply the tileset texture.
    states.texture = &_tileset;

    // Draw the vertex array.
    target.draw(_vertices, states);
}

constexpr std::size_t tile_layer::get_index_in_array(const int x, const int y,
                                                     const int offset) const noexcept
{
    return (x + (y + offset) * _level_width) * k_points_number;
}

sf::IntRect tile_layer::visible_tiles(sf::FloatRect view, sf::Vector2u tile_size, sf::Vector2u grid)
{
    const sf::FloatRect map(0.f, 0.f, static_cast<float>(grid.x * tile_size.x),
                           static_cast<float>(grid.y * tile_size.y));
    sf::FloatRect clipped;
    if (!map.intersects(view, clipped))
    {
        return {};
    }

    const int left = static_cast<int>(clipped.left / tile_size.x);
    const int top = static_cast<int>(clipped.top / tile_size.y);
    const int right = static_cast<int>(std::ceil(std::min(view.left + view.width, map.width) / tile_size.x));
    const int bottom = static_cast<int>(std::ceil(std::min(view.top + view.height, map.height) / tile_size.y));
    return {left, top, right - left, bottom - top};
}

void tile_layer::draw_rect(sf::RenderTarget& target, const sf::FloatRect drawing_bounds,
                           sf::RenderStates states) const
{
    const auto tiles = visible_tiles(drawing_bounds, _tile_size, {_level_width, _level_height});
    if (tiles.width <= 0 || tiles.height <= 0)
    {
        return;
    }

    _drawing_vertices.clear();
    const auto row_size = static_cast<std::size_t>(tiles.width) * k_points_number;
    _drawing_vertices.reserve(row_size * tiles.height);
    for (int row = 0; row < tiles.height; ++row)
    {
        const auto first = get_index_in_array(tiles.left, tiles.top, row);
        const auto* begin = &_vertices[first];
        _drawing_vertices.insert(_drawing_vertices.end(), begin, begin + row_size);
    }

    // Apply the transform.
    states.transform *= getTransform();

    // Apply the tileset texture.
    states.texture = &_tileset;

    // Draw the vertex array.
    target.draw(&_drawing_vertices.front(), _drawing_vertices.size(), sf::Quads, states);
}
