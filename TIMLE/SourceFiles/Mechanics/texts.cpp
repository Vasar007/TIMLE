#include "Mechanics/texts.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>

#include "TinyXML/tinyxml.h"
#include "Utils/utility.hpp"


namespace texts
{
namespace
{
    using Element = TiXmlElement;
    using Flag = Condition::Flag;
    using Solution = PlayerInfo::Solution;

    std::string read(const std::string& path)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input)
        {
            throw std::runtime_error("Cannot open " + path);
        }
        return {std::istreambuf_iterator<char>(input), {}};
    }

    [[noreturn]] void fail(const TiXmlNode& node, const std::string& message)
    {
        throw std::runtime_error(std::string(node.GetDocument()->Value()) + ":" +
                                 std::to_string(node.Row()) + ": " + message);
    }

    // SFML 2 accepts malformed sequences. Reject them before TinyXML reads the bytes.
    void requireUtf8(std::string_view bytes, const std::string& file)
    {
        std::size_t row = 1;
        for (std::size_t i = 0; i < bytes.size();)
        {
            const unsigned char first = bytes[i++];
            if (first == '\n')
            {
                ++row;
            }
            if (first > 0 && first < 0x80)
            {
                continue;
            }

            const unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
            bool valid = first >= 0xc2 && first <= 0xf4 && count <= bytes.size() - i;
            for (unsigned j = 0; valid && j < count; ++j)
            {
                const unsigned char next = bytes[i++];
                valid = next >= 0x80 && next <= 0xbf;
                if (j == 0)
                {
                    valid = valid && !(first == 0xe0 && next < 0xa0) &&
                            !(first == 0xed && next >= 0xa0) &&
                            !(first == 0xf0 && next < 0x90) && !(first == 0xf4 && next > 0x8f);
                }
            }
            if (!valid)
            {
                throw std::runtime_error(file + ":" + std::to_string(row) + ": Invalid UTF-8 or NUL");
            }
        }
    }

    void attributes(const Element& element, std::initializer_list<std::string_view> allowed)
    {
        for (auto* a = element.FirstAttribute(); a; a = a->Next())
        {
            if (std::find(allowed.begin(), allowed.end(), a->Name()) == allowed.end())
            {
                fail(element, std::string("Unknown attribute ") + a->Name());
            }
        }
    }

    const Element& parse(TiXmlDocument& doc, const std::string& bytes, std::string_view root)
    {
        requireUtf8(bytes, doc.Value());
        const auto* tail = doc.Parse(bytes.c_str(), nullptr, TIXML_ENCODING_UTF8);
        if (doc.Error())
        {
            throw std::runtime_error(std::string(doc.Value()) + ":" +
                                     std::to_string(doc.ErrorRow()) + ": " + doc.ErrorDesc());
        }
        for (auto* node = doc.FirstChild(); node; node = node->NextSibling())
        {
            if (const auto* declaration = node->ToDeclaration())
            {
                const std::string encoding = declaration->Encoding();
                if (!encoding.empty() && encoding != "UTF-8" && encoding != "utf-8")
                {
                    fail(*node, "Expected UTF-8 encoding");
                }
            }
        }
        const auto* element = doc.RootElement();
        if (!element || element->Value() != root || element->NextSiblingElement() || (tail && *tail))
        {
            fail(doc, "Expected one root element named " + std::string(root));
        }
        attributes(*element, {});
        return *element;
    }

    std::string required(const Element& element, const char* name)
    {
        const auto* value = element.Attribute(name);
        if (!value || !*value)
        {
            fail(element, std::string("Missing ") + name + " on " + element.Value());
        }
        return value;
    }

    bool positive(std::string_view text, std::size_t& value)
    {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end && value != 0;
    }

    std::size_t number(const Element& element, const char* name)
    {
        const auto text = required(element, name);
        std::size_t value;
        if (!positive(text, value))
        {
            fail(element, std::string("Invalid ") + name + ": " + text);
        }
        return value;
    }

    sf::String decode(const Element& element, std::string_view text)
    {
        if (text.find_first_not_of(" \t\r\n") == std::string_view::npos)
        {
            fail(element, std::string("Empty text in ") + element.Value());
        }
        return sf::String::fromUtf8(text.begin(), text.end());
    }

    sf::String content(const Element& element)
    {
        if (!element.GetText() || element.FirstChild() != element.LastChild())
        {
            fail(element, std::string("Expected plain text in ") + element.Value());
        }
        return decode(element, element.GetText());
    }

    Condition condition(const Element& element)
    {
        if (!element.Attribute("if"))
        {
            return {};
        }
        const auto term = required(element, "if");
        if (term == "commander_key")
        {
            return {Flag::CommanderKey};
        }
        if (term == "met_heinrich") return {Flag::MetHeinrich};
        if (term == "freed_heinrich") return {Flag::FreedHeinrich};
        if (term == "golem_rune") return {Flag::GolemRune};
        if (term == "missing_golem_rune") return {Flag::MissingGolemRune};
        if (term == "tower_rune") return {Flag::TowerRune};
        if (term == "fire_hall_open") return {Flag::FireHallOpen};
        const auto flag = term.substr(0, term.size() - 1);
        if (flag == "loot=" && term.back() >= '0' && term.back() <= '2')
        {
            return {Flag::Loot, static_cast<std::size_t>(term.back() - '0')};
        }
        if (flag == "golem=" && term.back() >= '0' && term.back() <= '3')
        {
            return {Flag::Golem, static_cast<std::size_t>(term.back() - '0')};
        }
        fail(element, "Unknown condition " + term);
    }

    Choice readChoice(const Element& element)
    {
        attributes(element, {"id", "question"});
        const auto id = number(element, "id");
        if (id > 2)
        {
            fail(element, "Unknown choice " + std::to_string(id));
        }
        Choice choice{id, id == 1 ? Solution::LootKnightAndDwarven : Solution::InteractWithGolem,
                      decode(element, required(element, "question")), {}};
        bool unconditional = false;
        for (auto* item = element.FirstChildElement(); item; item = item->NextSiblingElement())
        {
            attributes(*item, {"value", "if"});
            const auto value = number(*item, "value");
            if (std::string_view(item->Value()) != "option" || value != choice.options.size() + 1)
            {
                fail(*item, "Expected options numbered from 1 in order");
            }
            const auto test = condition(*item);
            unconditional |= test.flag == Flag::Always;
            choice.options.push_back({value, content(*item), test});
        }
        if (choice.options.size() != (id == 1 ? 2u : 3u) || !unconditional)
        {
            fail(element, "Missing or invalid options for choice " + std::to_string(id));
        }
        return choice;
    }

    Dialog readDialog(const Element& item, const std::map<std::string, sf::String>& speakers,
                      const std::map<std::size_t, Choice>& choices)
    {
        Dialog dialog;
        for (auto* step = item.FirstChildElement(); step; step = step->NextSiblingElement())
        {
            const std::string kind = step->Value();
            if (kind == "line")
            {
                attributes(*step, {"speaker", "if"});
                const auto speaker = required(*step, "speaker");
                const auto found = speakers.find(speaker);
                if (found == speakers.end())
                {
                    fail(*step, "Unknown speaker " + speaker);
                }
                dialog.steps.emplace_back(Line{speaker, found->second, content(*step), condition(*step)});
            }
            else if (kind == "ask")
            {
                attributes(*step, {"choice"});
                const auto choiceId = number(*step, "choice");
                if (!choices.count(choiceId) || step->FirstChild())
                {
                    fail(*step, "Invalid reference to choice " + std::to_string(choiceId));
                }
                dialog.steps.emplace_back(choices.at(choiceId));
            }
            else
            {
                fail(*step, "Unknown step " + kind);
            }
        }
        if (dialog.steps.empty() || !std::holds_alternative<Line>(dialog.steps.front()) ||
            std::get<Line>(dialog.steps.front()).condition.flag != Flag::Always)
        {
            fail(item, "Dialog " + required(item, "id") + " needs an unconditional first line");
        }
        return dialog;
    }
}

Catalog Catalog::load(const std::string& directory)
{
    Catalog data(read(directory + "/interface.xml"), read(directory + "/dialogs.xml"));
    for (const auto* id : {
        "window.title", "fps", "continue", "loading",
        "menu.play", "menu.continue", "menu.settings", "menu.credits", "menu.exit",
        "credits.studio", "credits.authors", "credits.first", "credits.second", "credits.third",
        "pause.title", "pause.resume", "pause.menu", "end.game", "end.level",
        "boss.shadow", "boss.golem", "dialog.next", "dialog.skip",
        "boss.king", "lever.pull",
        "controls.left", "controls.right", "controls.jump", "controls.down", "controls.attack",
        "controls.special", "controls.interact",
        "settings.size", "settings.mode", "settings.volume", "settings.font", "settings.language",
        "settings.debug", "settings.apply", "settings.back",
        "value.window", "value.fullscreen", "value.font", "value.russian", "value.english",
        "value.enabled", "value.disabled", "value.by",
        "select.size", "select.mode", "select.volume", "select.font", "select.language",
        "select.debug", "select.fullscreen", "select.window", "select.enable", "select.disable",
        "select.error", "volume.100", "volume.75", "volume.50", "volume.25", "volume.0"})
    {
        data.label(id);
    }
    for (int key = sf::Keyboard::Unknown; key < sf::Keyboard::KeyCount; ++key)
    {
        data.label("key." + utils::toString(static_cast<sf::Keyboard::Key>(key)));
    }
    return data;
}

Catalog::Catalog(const std::string& interfaceXml, const std::string& dialogsXml)
{
    TiXmlDocument uiDoc("interface.xml");
    const auto& labels = parse(uiDoc, interfaceXml, "texts");
    for (auto* item = labels.FirstChildElement(); item; item = item->NextSiblingElement())
    {
        attributes(*item, {"id"});
        const auto id = required(*item, "id");
        if (std::string_view(item->Value()) != "text" || !_labels.emplace(id, content(*item)).second)
        {
            fail(*item, "Invalid or duplicate text " + id);
        }
    }

    std::map<std::string, sf::String> speakers;
    TiXmlDocument doc("dialogs.xml");
    const auto& root = parse(doc, dialogsXml, "dialogs");
    for (auto* item = root.FirstChildElement(); item; item = item->NextSiblingElement())
    {
        const std::string tag = item->Value();
        if (tag == "speaker")
        {
            attributes(*item, {"id"});
            const auto id = required(*item, "id");
            if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789") != std::string::npos ||
                !speakers.emplace(id, content(*item)).second)
            {
                fail(*item, "Invalid or duplicate speaker " + id);
            }
            continue;
        }
        if (tag == "choice")
        {
            auto question = readChoice(*item);
            if (!_choices.emplace(question.id, std::move(question)).second)
            {
                fail(*item, "Duplicate choice");
            }
            continue;
        }
        if (tag != "dialog")
        {
            fail(*item, "Unknown element " + tag);
        }
        attributes(*item, {"level", "id", "trigger", "if"});
        const auto level = number(*item, "level");
        const auto id = number(*item, "id");
        const auto trigger = item->Attribute("trigger") ? number(*item, "trigger") : id;
        if (_dialogs.count({level, id}))
        {
            fail(*item, "Duplicate dialog " + std::to_string(id));
        }
        auto& rules = _triggers[{level, trigger}];
        if (!rules.empty() && rules.back().condition.flag == Flag::Always)
        {
            fail(*item, "Unreachable dialog for trigger " + std::to_string(trigger));
        }
        rules.push_back({condition(*item), id});

        _dialogs.emplace(Key{level, id}, readDialog(*item, speakers, _choices));
    }
    for (const auto& [key, rules] : _triggers)
    {
        if (rules.back().condition.flag != Flag::Always)
        {
            fail(root, "Missing fallback for trigger " + std::to_string(key.second));
        }
    }
    if (_dialogs.empty())
    {
        fail(root, "No dialogs");
    }
}

const sf::String& Catalog::label(const std::string& id) const
{
    const auto it = _labels.find(id);
    if (it == _labels.end())
    {
        throw std::runtime_error("interface.xml: Missing text " + id);
    }
    return it->second;
}

const Choice& Catalog::choice(std::size_t id) const
{
    const auto it = _choices.find(id);
    if (it == _choices.end())
    {
        throw std::runtime_error("dialogs.xml: Missing choice " + std::to_string(id));
    }
    return it->second;
}

const Dialog& Catalog::dialog(std::size_t level, std::size_t id) const
{
    const auto it = _dialogs.find({level, id});
    if (it == _dialogs.end())
    {
        throw std::runtime_error("dialogs.xml: Missing dialog " + std::to_string(id) +
                                 " for level " + std::to_string(level));
    }
    return it->second;
}

void Catalog::requireTrigger(std::size_t level, const std::string& type, int objectId) const
{
    std::size_t trigger;
    if (!positive(type, trigger) || !_triggers.count({level, trigger}))
    {
        throw std::runtime_error("dialogs.xml: Invalid or missing trigger '" + type +
                                 "' for level " + std::to_string(level) +
                                 ", object " + std::to_string(objectId));
    }
}

std::size_t Catalog::select(const PlayerInfo& player, std::size_t trigger) const
{
    const auto level = player.getLevelNumber();
    const auto it = _triggers.find({level, trigger});
    if (it != _triggers.end())
    {
        for (const auto& rule : it->second)
        {
            if (rule.condition.matches(player))
            {
                return rule.id;
            }
        }
    }
    throw std::runtime_error("dialogs.xml: Missing trigger " + std::to_string(trigger) +
                             " for level " + std::to_string(level));
}

bool Condition::matches(const PlayerInfo& player) const
{
    switch (flag)
    {
        case Flag::Always: return true;
        case Flag::CommanderKey: return player.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM);
        case Flag::MetHeinrich: return player.mQuests.at(PlayerInfo::Quest::TalkWithHeinrich);
        case Flag::FreedHeinrich: return player.mQuests.at(PlayerInfo::Quest::FreedHeinrich);
        case Flag::GolemRune: return player.mQuests.at(PlayerInfo::Quest::GolemRune);
        case Flag::MissingGolemRune: return !player.mQuests.at(PlayerInfo::Quest::GolemRune);
        case Flag::TowerRune: return player.mQuests.at(PlayerInfo::Quest::TowerRune);
        case Flag::FireHallOpen: return player.canOpenCastleGate(PlayerInfo::FireHallEntrance);
        case Flag::Loot: return player.mChosenSolution.at(Solution::LootKnightAndDwarven) == value;
        case Flag::Golem: return player.mChosenSolution.at(Solution::InteractWithGolem) == value;
    }
    return false;
}

std::vector<Option> Choice::available(const PlayerInfo& player) const
{
    std::vector<Option> result;
    for (const auto& option : options)
    {
        if (option.condition.matches(player))
        {
            result.push_back(option);
        }
    }
    return result;
}

Conversation::Conversation(const Dialog& dialog)
: _dialog(dialog)
{
}

const Line& Conversation::line() const
{
    return std::get<Line>(_dialog.steps.at(_step));
}

std::size_t Conversation::lineNumber() const
{
    return _lineNumber;
}

Conversation::Result Conversation::advance(PlayerInfo& player, bool skip)
{
    for (auto i = _step + 1; i < _dialog.steps.size(); ++i)
    {
        if (const auto* question = std::get_if<Choice>(&_dialog.steps[i]))
        {
            if (!player.mChosenSolution.at(question->solution))
            {
                // Keep the preceding line visible until Next after the answer.
                player.mChoosingNumber = question->id;
                return Result::Choice;
            }
        }
        else if (std::get<Line>(_dialog.steps[i]).condition.matches(player))
        {
            _step = i;
            ++_lineNumber;
            if (!skip)
            {
                return Result::Line;
            }
        }
    }
    return Result::End;
}

const Catalog& catalog()
{
    static const auto data = Catalog::load(utils::dataPath("Media/Texts"));
    return data;
}

const sf::String& ui(const std::string& id)
{
    return catalog().label(id);
}
}
