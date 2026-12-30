#pragma once

#include <map>
#include <string>
#include <variant>
#include <vector>

#include <SFML/System/String.hpp>

#include "Player/player_info.hpp"


namespace texts
{
    struct Condition
    {
        enum class Flag
        {
            Always, CommanderKey, Loot, Golem, MetHeinrich, FreedHeinrich,
            GolemRune, MissingGolemRune, TowerRune, FireHallOpen
        };
        Flag flag = Flag::Always;
        std::size_t value = 0;

        bool matches(const PlayerInfo& player) const;
    };

    struct Option
    {
        std::size_t value;
        sf::String label;
        Condition condition;
    };

    struct Choice
    {
        std::size_t id;
        PlayerInfo::Solution solution;
        sf::String question;
        std::vector<Option> options;

        std::vector<Option> available(const PlayerInfo& player) const;
    };

    struct Line
    {
        std::string speaker;
        sf::String name;
        sf::String text;
        Condition condition;
    };

    struct Dialog
    {
        std::vector<std::variant<Line, Choice>> steps;
    };

    class Conversation
    {
    public:
        explicit Conversation(const Dialog& dialog);
        const Line& line() const;
        std::size_t lineNumber() const;
        enum class Result { Line, Choice, End };
        Result advance(PlayerInfo& player, bool skip);

    private:
        const Dialog& _dialog;
        std::size_t _step = 0;
        std::size_t _lineNumber = 0;
    };

    class Catalog
    {
    public:
        static Catalog load(const std::string& directory);
        Catalog(const std::string& interfaceXml, const std::string& dialogsXml);

        const sf::String& label(const std::string& id) const;
        const Choice& choice(std::size_t id) const;
        const Dialog& dialog(std::size_t level, std::size_t id) const;
        std::size_t select(const PlayerInfo& player, std::size_t trigger) const;
        void requireTrigger(std::size_t level, const std::string& type, int objectId) const;

    private:
        using Key = std::pair<std::size_t, std::size_t>;
        struct Rule
        {
            Condition condition;
            std::size_t id;
        };
        std::map<std::string, sf::String> _labels;
        std::map<std::size_t, Choice> _choices;
        std::map<Key, Dialog> _dialogs;
        std::map<Key, std::vector<Rule>> _triggers;
    };

    const Catalog& catalog();
    const sf::String& ui(const std::string& id);
}
