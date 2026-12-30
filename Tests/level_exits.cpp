#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "TinyXML/tinyxml.h"


namespace
{
    int attribute(const TiXmlElement& element, const char* name)
    {
        CAPTURE(name);
        const char* value = element.Attribute(name);
        REQUIRE(value != nullptr);
        return std::stoi(value);
    }

    bool hasExit(const char* path)
    {
        CAPTURE(path);
        TiXmlDocument document;
        REQUIRE(document.LoadFile(path));
        const auto* map = document.FirstChildElement("map");
        REQUIRE(map != nullptr);

        bool foundPlayer = false;
        bool foundExit = false;
        for (auto* group = map->FirstChildElement("objectgroup"); group;
             group = group->NextSiblingElement("objectgroup"))
        {
            for (auto* object = group->FirstChildElement("object"); object;
                 object = object->NextSiblingElement("object"))
            {
                const char* name = object->Attribute("name");
                if (!name)
                {
                    continue;
                }

                if (std::string_view(name) == "player")
                {
                    foundPlayer = true;
                }

                if (std::string_view(name) == "end")
                {
                    const int x = attribute(*object, "x");
                    const int y = attribute(*object, "y");
                    const int width = attribute(*object, "width");
                    const int height = attribute(*object, "height");
                    REQUIRE(width > 0);
                    REQUIRE(height > 0);
                    REQUIRE(x + width > 0);
                    REQUIRE(y + height > 0);
                    REQUIRE(x < attribute(*map, "width") * attribute(*map, "tilewidth"));
                    REQUIRE(y < attribute(*map, "height") * attribute(*map, "tileheight"));
                    foundExit = true;
                }
            }
        }
        REQUIRE(foundPlayer);
        return foundExit;
    }
}

TEST_CASE("Level 1 has an exit rectangle inside the map")
{
    CHECK(hasExit(TIMLE_LEVELS_DIR "/Level1.tmx"));
}

TEST_CASE("Known gap: Level 2 has no end trigger")
{
    CHECK_FALSE(hasExit(TIMLE_LEVELS_DIR "/Level2.tmx"));
}
