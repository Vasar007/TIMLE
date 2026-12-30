#include "Replay/scene.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>

#include "Interface/level.hpp"
#include "Player/player_info.hpp"


namespace
{
    int coordinate(std::string_view text)
    {
        int value{};
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || value < 0)
        {
            throw std::invalid_argument("Use a nonnegative integer for the scene coordinate or ID.");
        }
        return value;
    }

    bool safe(const level& map, const sf::FloatRect& player)
    {
        const auto bounds = map.pixelSize();
        const auto feet = player.top + player.height;
        if (player.left < 0 || player.top < 0 || player.left + player.width > bounds.x ||
            feet > bounds.y)
        {
            return false;
        }
        bool floor = false;
        for (const auto& obj : map.objects)
        {
            if (obj.name == "solid" && obj.rect.top == feet &&
                obj.rect.contains(player.left + player.width / 2.f, feet))
            {
                floor = true;
            }
            if (player.intersects(obj.rect) &&
                (obj.name == "solid" || obj.name == "rock" || obj.name == "death" ||
                 obj.name == "end" || obj.name == "boss" || obj.name == "king" ||
                 obj.name == "seal" || obj.name.find("gate") == 0 || obj.name.find("enemy") == 0))
            {
                return false;
            }
        }
        return floor;
    }
}

namespace replay
{
    Scene::Scene(std::string_view spec)
    {
        const auto separator = spec.find(':');
        _level = coordinate(spec.substr(0, separator));
        if (_level < 1 || _level > 3)
        {
            throw std::invalid_argument("Choose level 1, 2 or 3.");
        }
        if (separator == spec.npos)
        {
            return;
        }

        spec.remove_prefix(separator + 1);
        const auto flags = spec.find('+');
        const auto location = spec.substr(0, flags);
        if (location.substr(0, 7) == "object:")
        {
            _object = coordinate(location.substr(7));
        }
        else if (location.substr(0, 3) == "at:")
        {
            const auto comma = location.find(',');
            if (comma == location.npos)
            {
                throw std::invalid_argument("A position needs both x and y.");
            }
            _position = sf::Vector2f(static_cast<float>(coordinate(location.substr(3, comma - 3))),
                                     static_cast<float>(coordinate(location.substr(comma + 1))));
        }
        else if (_level == 1 && (location == "heinrich" || location == "golem"))
        {
            _heinrich = true;
            _commander = true;
            _golem = location == "golem";
            const auto point = _golem ? PlayerInfo::AfterGolem : PlayerInfo::AfterHeinrich;
            _position = sf::Vector2f(point.x, point.y);
        }
        else if (location != "start")
        {
            throw std::invalid_argument("Unknown scene location.");
        }

        if (flags != spec.npos)
        {
            if (_level != 1 || spec.substr(flags) != "+commander")
            {
                throw std::invalid_argument("Unknown quest flag for this level.");
            }
            _commander = true;
        }
    }

    void Scene::start(PlayerInfo& player) const
    {
        player.setLevelNumber(_level);
        using Quest = PlayerInfo::Quest;
        player.mQuests.at(Quest::TalkWithOswald) = _commander;
        player.mQuests.at(Quest::KillDwarvenCommanderM) = _commander;
        player.mQuests.at(Quest::TalkWithHeinrich) = _heinrich;
        player.mQuests.at(Quest::FightGolemDark) = _golem;
        player.mQuests.at(Quest::KillGolemDark) = _golem;
    }

    sf::Vector2f Scene::landing(const level& map, sf::Vector2f start, sf::Vector2f size) const
    {
        auto target = _position.value_or(start);
        if (_object)
        {
            const auto object = std::find_if(map.objects.begin(), map.objects.end(),
                [this](const auto& obj) { return obj.id == *_object; });
            if (object == map.objects.end())
            {
                throw std::invalid_argument("The requested object is missing from this level.");
            }
            target.x = object->rect.left + (object->rect.width - size.x) / 2.f;
            target.y = object->rect.top - size.y;
            if (object->name != "solid")
            {
                target.y += object->rect.height;
            }
        }

        if (safe(map, {target, size}))
        {
            return target;
        }

        // Object markers can overlap an enemy. Look on the same floor to either side.
        if (_object)
        {
            for (float dx = 1.f; dx <= size.x * 2.f; ++dx)
            {
                for (const float x : {target.x - dx, target.x + dx})
                {
                    if (safe(map, {x, target.y, size.x, size.y}))
                    {
                        return {x, target.y};
                    }
                }
            }
        }
        if (!_object && (!_position || _heinrich))
        {
            // The original start and checkpoints can sit just above the floor.
            for (unsigned int dy = 1; dy <= map.get_tile_size().y; ++dy)
            {
                if (safe(map, {target.x, target.y + dy, size.x, size.y}))
                {
                    return {target.x, target.y + dy};
                }
            }
        }
        throw std::invalid_argument("No safe landing at the requested position.");
    }
}
