#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "TinyXML/tinyxml.h"


namespace
{
    std::int64_t attribute(const TiXmlElement& element, const char* name)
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
                    const auto x = attribute(*object, "x");
                    const auto y = attribute(*object, "y");
                    const auto width = attribute(*object, "width");
                    const auto height = attribute(*object, "height");
                    REQUIRE(width > 0);
                    REQUIRE(height > 0);
                    REQUIRE(x >= 0);
                    REQUIRE(y >= 0);
                    REQUIRE(x + width <= attribute(*map, "width") * attribute(*map, "tilewidth"));
                    REQUIRE(y + height <= attribute(*map, "height") * attribute(*map, "tileheight"));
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
    const bool exitPresent = hasExit(TIMLE_LEVELS_DIR "/Level1.tmx");
    CHECK(exitPresent);
}

TEST_CASE("The castle exit lies inside level 2")
{
    const bool exitPresent = hasExit(TIMLE_LEVELS_DIR "/Level2.tmx");
    CHECK(exitPresent);
}

TEST_CASE("The original third map still has no ending")
{
    CHECK_FALSE(hasExit(TIMLE_LEVELS_DIR "/Level3.tmx"));
}
