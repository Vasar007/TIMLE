#include <charconv>
#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>

#include "Interface/level.hpp"


namespace
{
    [[noreturn]] void fail(const TiXmlNode& node, const std::string& reason)
    {
        throw std::runtime_error(std::string("Failed to build ") + node.GetDocument()->Value() +
                                 ". " + reason + ". Line " + std::to_string(node.Row()) + ".");
    }

    const char* required(const TiXmlElement& element, const char* name)
    {
        const auto* value = element.Attribute(name);
        if (!value || !*value)
        {
            fail(element, std::string("Missing ") + element.Value() + " " + name);
        }
        return value;
    }

    int positive(const TiXmlElement& element, const char* name)
    {
        const std::string_view text = required(element, name);
        const auto end = text.data() + text.size();
        int value = 0;
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || value <= 0)
        {
            fail(element, std::string("Invalid ") + element.Value() + " " + name +
                          ". Use a positive integer");
        }
        return value;
    }

    int pixels(const TiXmlElement& element, const char* name)
    {
        // Keep the original integer part of fractional Tiled coordinates and sizes.
        const std::string_view text = required(element, name);
        const auto end = text.data() + text.size();
        int value = 0;
        const auto parsed = std::from_chars(text.data(), end, value);
        const std::string_view suffix(parsed.ptr, end - parsed.ptr);
        const bool fraction = suffix.size() > 1 && suffix.front() == '.' &&
                              suffix.find_first_not_of("0123456789", 1) == std::string_view::npos;
        if (parsed.ec != std::errc{} || (!suffix.empty() && !fraction))
        {
            fail(element, std::string("Invalid object ") + name);
        }
        return value;
    }

    const sf::IntRect* tileRect(const TiXmlElement& element, unsigned first,
                                const std::vector<sf::IntRect>& sheet)
    {
        const auto* attribute = element.Attribute("gid");
        if (!attribute)
        {
            return nullptr;
        }
        const std::string_view text = attribute;
        const auto end = text.data() + text.size();
        unsigned id = 0;
        const auto parsed = std::from_chars(text.data(), end, id);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
        {
            fail(element, "Invalid tile ID");
        }
        if (id == 0)
        {
            return nullptr;
        }
        if (id & 0xf0000000u)
        {
            fail(element, "Unsupported tile flags in ID " + std::to_string(id));
        }
        if (id < first || id - first >= sheet.size())
        {
            fail(element, "Unknown tile ID " + std::to_string(id));
        }
        return &sheet[id - first];
    }

    const TiXmlElement& layerData(const TiXmlElement& layer, unsigned width, unsigned height)
    {
        const unsigned columns = positive(layer, "width");
        const unsigned rows = positive(layer, "height");
        if (columns != width || rows != height)
        {
            fail(layer, "Layer dimensions must match the map");
        }
        const auto* data = layer.FirstChildElement("data");
        if (!data || data->Attribute("encoding"))
        {
            fail(layer, "Expected XML tile data");
        }

        // Count before allocating the layer so a wrong grid size cannot drive the allocation.
        const auto expected = static_cast<std::size_t>(width) * height;
        std::size_t count = 0;
        for (auto* tile = data->FirstChildElement(); tile; tile = tile->NextSiblingElement())
        {
            if (std::string_view(tile->Value()) != "tile")
            {
                fail(*tile, "Expected an XML tile");
            }
            ++count;
        }
        if (count != expected)
        {
            fail(layer, std::string(count < expected ? "Too few tiles" : "Too many tiles") +
                        " in the layer. Expected " + std::to_string(expected) +
                        " and found " + std::to_string(count));
        }
        return *data;
    }
}

level::level()
: _width(0)
, _height(0)
, _tile_width(0)
, _tile_height(0)
, _first_tile_id(0)
, level_number(0)
{
}

bool level::load_from_document(const TiXmlDocument& level_file, const std::string& tile_sheet_path)
{
    const auto* map = level_file.RootElement();
    if (!map || std::string_view(map->Value()) != "map" || map->NextSiblingElement())
    {
        fail(level_file, "Expected a map root element");
    }
    _width = positive(*map, "width");
    _height = positive(*map, "height");
    _tile_width = positive(*map, "tilewidth");
    _tile_height = positive(*map, "tileheight");

    // Берем описание тайлсета и идентификатор первого тайла
    const TiXmlElement* const tileset_element = map->FirstChildElement("tileset");
    if (!tileset_element)
    {
        fail(*map, "Missing tileset");
    }
    if (tileset_element->NextSiblingElement("tileset"))
    {
        fail(*map, "Use one embedded tileset");
    }
    _first_tile_id = positive(*tileset_element, "firstgid");

    // source - путь до картинки в контейнере image
    const TiXmlElement* const image = tileset_element->FirstChildElement("image");

    if (!image)
    {
        fail(*tileset_element, "Missing image in the tileset");
    }
    const std::string imagepath = tile_sheet_path + required(*image, "source");

    // Пытаемся загрузить тайлсет
    sf::Image img;

    if (!img.loadFromFile(imagepath))
    {
        fail(*image, "Failed to load " + imagepath);
    }

    // Для маски цвета
    img.createMaskFromColor(sf::Color(152, 172, 226));
    if (!_tileset.loadFromImage(img))
    {
        fail(*image, "Failed to upload " + imagepath);
    }
    //Сглаживание
    _tileset.setSmooth(false);

    // Получаем количество столбцов и строк тайлсета
    const int columns = _tileset.getSize().x / _tile_width;
    const int rows = _tileset.getSize().y / _tile_height;
    if (!columns || !rows)
    {
        fail(*image, "The image cannot fit one tile");
    }

    // Вектор из прямоугольников изображений (TextureRect)
    std::vector<sf::IntRect> sub_rects;
    sub_rects.reserve(rows * columns);
    for (int j = 0; j < rows; ++j)
    {
        for (int i = 0; i < columns; ++i)
        {
            // Rect: left, top, width, height.
            sub_rects.emplace_back(i * _tile_width, j * _tile_height, _tile_width, _tile_height);
        }
    }

    const auto tile_size = get_tile_size();

    // Работа со слоями
    const TiXmlElement* layer_element = map->FirstChildElement("layer");
    if (!layer_element)
    {
        fail(*map, "Missing tile layer");
    }
    while (layer_element)
    {
        const auto& data = layerData(*layer_element, _width, _height);
        layer one_layer(_tileset, tile_size, _width, _height);

        // Если присутствует opacity, то задаем прозрачность слоя, иначе он полностью непрозрачен
        if (layer_element->Attribute("opacity") != nullptr)
        {
            const auto opacity = static_cast<float>(strtod(layer_element->Attribute("opacity"),
                                                           nullptr));
            one_layer.opacity = static_cast<int>(255 * opacity);
        }
        else
        {
            one_layer.opacity = 255;
        }

        unsigned int x = 0;
        unsigned int y = 0;

        for (auto* tile = data.FirstChildElement(); tile; tile = tile->NextSiblingElement())
        {
            if (const auto* rect = tileRect(*tile, _first_tile_id, sub_rects))
            {
                const sf::Color color(255, 255, 255, static_cast<sf::Uint8>(one_layer.opacity));
                one_layer.tiles.add_tile(*rect, x, y, color);
            }
            ++x;
            if (x >= _width)
            {
                x = 0;
                ++y;
            }
        }

        _layers.push_back(std::move(one_layer));

        layer_element = layer_element->NextSiblingElement("layer");
    }


    std::map<std::string, std::vector<int>> doorIds;
    if (map->FirstChildElement("objectgroup") != nullptr)
    {
        // Работа с объектами
        const TiXmlElement* object_group_element = map->FirstChildElement("objectgroup");
        while (object_group_element)
        {
            // Контейнер <object>
            const TiXmlElement* object_element = object_group_element->FirstChildElement("object");

            while (object_element)
            {
                // Получаем все данные - тип, имя, позиция, и тд
                std::string objectType;
                if (object_element->Attribute("type") != nullptr)
                {
                    objectType = object_element->Attribute("type");
                }
                std::string objectName;
                if (object_element->Attribute("name") != nullptr)
                {
                    objectName = object_element->Attribute("name");
                }
                const int object_id = positive(*object_element, "id");
                const int x = pixels(*object_element, "x");
                const int y = pixels(*object_element, "y");
                if (objectName == "door")
                {
                    if (objectType.empty())
                    {
                        fail(*object_element, "Missing type for door " + std::to_string(object_id));
                    }
                    doorIds[objectType].push_back(object_id);
                }

                sf::Sprite sprite; // TOOD: check if we need this sprite in object section.
                sprite.setTexture(_tileset);
                sprite.setTextureRect(sf::IntRect(0, 0, 0, 0));
                sprite.setPosition(static_cast<float>(x), static_cast<float>(y));

                int width;
                int height;
                const auto* tile = tileRect(*object_element, _first_tile_id, sub_rects);
                if (object_element->Attribute("width") || object_element->Attribute("height"))
                {
                    width = pixels(*object_element, "width");
                    height = pixels(*object_element, "height");
                }
                else if (tile)
                {
                    width = tile->width;
                    height = tile->height;
                    sprite.setTextureRect(*tile);
                }
                else
                {
                    fail(*object_element, "Object " + std::to_string(object_id) +
                                          " needs width and height or a tile ID");
                }

                // Экземпляр объекта [
                object object;
                object.id = object_id;
                object.name = objectName;
                object.type = objectType;
                object.sprite = sprite;

                object.rect = sf::FloatRect(static_cast<float>(x), static_cast<float>(y),
                                             static_cast<float>(width), static_cast<float>(height));

                // Tiled moves the origin to the bottom right on a half turn.
                double angle = 0;
                if (object.name == "solid" &&
                    object_element->QueryDoubleAttribute("rotation", &angle) == TIXML_SUCCESS &&
                    (angle == 180.0 || angle == -180.0))
                {
                    object.rect.left -= object.rect.width;
                    object.rect.top -= object.rect.height;
                    object.sprite.setPosition(object.rect.left, object.rect.top);
                }

                // "Переменные" объекта [
                const TiXmlElement* const properties = object_element->FirstChildElement("properties");
                if (properties != nullptr)
                {
                    for (auto* prop = properties->FirstChildElement("property"); prop;
                         prop = prop->NextSiblingElement("property"))
                    {
                        const auto* name = required(*prop, "name");
                        const auto* value = prop->Attribute("value");
                        if (!value)
                        {
                            fail(*prop, std::string("Missing value for property ") + name);
                        }
                        object.properties[name] = value;
                    }
                }

                objects.push_back(std::move(object));
                object_element = object_element->NextSiblingElement("object");
            }
            object_group_element = object_group_element->NextSiblingElement("objectgroup");
        }
    }
    else
    {
        std::cerr << "No object layers found...\n";
    }

    for (const auto& [type, ids] : doorIds)
    {
        if (ids.size() != 2)
        {
            fail(*map, "Door type " + type + " has " + std::to_string(ids.size()) +
                       (ids.size() == 1 ? " door" : " doors") + ". First door ID " +
                       std::to_string(ids.front()) + ". Each type needs exactly two doors");
        }
        if (ids.front() == ids.back())
        {
            fail(*map, "Door type " + type + " needs two distinct IDs. Both use " + std::to_string(ids.front()));
        }
    }
    return true;
}

object level::get_object(const std::string_view name) const
{
    // Только первый объект с заданным именем
    for (const auto& object : objects)
    {
        if (object.name == name)
        {
            return object;
        }
    }

    std::cerr << "Error! Couldn't find object with '"<< name << "' name!\n";
    throw std::invalid_argument(name.data());
}

std::vector<object> level::get_objects(const std::string_view name) const
{
    // Все объекты с заданным именем
    std::vector<object> result;
    for (const auto& object : objects)
    {
        if (object.name == name)
        {
            result.push_back(object);
        }
    }

    return result;
}


std::vector<object> level::get_all_objects() const noexcept
{
    return objects;
}


sf::Vector2u level::get_tile_size() const noexcept
{
    return sf::Vector2u(_tile_width, _tile_height);
}

void level::draw_all(sf::RenderWindow& window) const
{
    // Рисуем все тайлы (объекты не рисуем!)
    for (const auto& one_layer : _layers)
    {
        window.draw(one_layer.tiles);
    }
}

void level::draw(sf::RenderWindow& window)
{
    const auto& center = window.getView().getCenter();
    const auto& size = window.getView().getSize();

    constexpr float offset = 25.f;
    _drawing_bounds = sf::FloatRect(
        center.x - (size.x / 2.f) - offset, center.y - (size.y / 2.f) - offset,
        size.x + offset, size.y + offset
    );

    for (const auto& one_layer : _layers)
    {
        one_layer.tiles.draw_rect(window, _drawing_bounds);
    }
}
