#include "Replay/tape.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "Utils/utility.hpp"


namespace
{
    using Key = sf::Keyboard::Key;

    bool readLine(std::istream& source, std::string& line)
    {
        if (!std::getline(source, line))
        {
            if (source.eof() && !source.bad())
                return false;
            throw std::runtime_error("Could not read the replay stream.");
        }
        if (!source.eof() && !line.empty() && line.back() == '\r')
            line.pop_back();
        return true;
    }

    std::array<std::string_view, 3> fields(std::string_view line, const char* expected)
    {
        if (std::count(line.begin(), line.end(), ' ') != 2)
            throw std::runtime_error(expected);

        const auto first = line.find(' ');
        const auto last = line.rfind(' ');
        return {line.substr(0, first), line.substr(first + 1, last - first - 1), line.substr(last + 1)};
    }

    std::uint32_t number(std::string_view text, const char* error)
    {
        std::uint32_t value;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end)
            throw std::runtime_error(error);
        return value;
    }

    Key parseKey(std::string_view name)
    {
        static const auto names = [] {
            std::array<std::string, sf::Keyboard::KeyCount> result;
            for (std::size_t i = 0; i < result.size(); ++i)
                result[i] = utils::toString(static_cast<Key>(i));
            return result;
        }();

        const auto key = std::find(names.begin(), names.end(), name);
        if (name.empty() || key == names.end())
            throw std::runtime_error("Invalid replay key '" + std::string(name) + "'. Use a key name such as Return.");
        return static_cast<Key>(key - names.begin());
    }

    template <class Visitor>
    void forEachToken(std::string_view list, Visitor visit)
    {
        if (list == "-")
            return;

        while (true)
        {
            const auto comma = list.find(',');
            visit(list.substr(0, comma));
            if (comma == std::string_view::npos)
                return;
            list.remove_prefix(comma + 1);
        }
    }

    void addEvent(GameInput& input, Key key, bool pressed)
    {
        sf::Event event{};
        event.type = pressed ? sf::Event::KeyPressed : sf::Event::KeyReleased;
        event.key = {key, sf::Keyboard::Scan::Unknown, false, false, false, false};
        input.events.push_back(event);
    }

    void writeLine(std::ostream& out, const std::string& line)
    {
        if (!out.write(line.data(), static_cast<std::streamsize>(line.size())))
            throw std::runtime_error("Could not write the replay stream.");
    }
}

namespace replay
{
    Tape::Tape(std::istream& source)
        : _source(source)
    {
        const char* expected = "Expected 'timle.input 1 <seed>' or 'timle.tape 1 <seed>'.";
        std::string line;
        if (!readLine(_source, line))
            throw std::runtime_error(expected);

        const auto [format, version, seed] = fields(line, expected);
        _script = format == "timle.input";
        if ((!_script && format != "timle.tape") || version != "1")
            throw std::runtime_error(expected);
        _seed = number(seed, "Use a decimal replay seed from 0 to 4294967295.");
    }

    std::uint32_t Tape::seed() const noexcept
    {
        return _seed;
    }

    bool Tape::next(GameInput& input)
    {
        if (_remaining == 0)
        {
            std::string line;
            if (!readLine(_source, line))
                return false;

            const auto [ticks, held, events] = fields(line,
                "Expected '<ticks> <held keys> <events>'. Use - for an empty list.");
            const char* error = "Use a decimal replay duration from 1 to 4294967295 ticks.";
            const auto duration = number(ticks, error);
            if (duration == 0)
                throw std::runtime_error(error);

            GameInput row;
            forEachToken(held, [&](std::string_view token) {
                const auto key = parseKey(token);
                if (row.held[key])
                    throw std::runtime_error("Repeated held key '" + std::string(token) + "'. List each held key once.");
                row.held.set(key);
            });

            if (_script)
            {
                for (std::size_t i = 0; i < row.held.size(); ++i)
                    if (row.held[i] != _current.held[i])
                        addEvent(row, static_cast<Key>(i), row.held[i]);
            }

            forEachToken(events, [&](std::string_view token) {
                if (_script)
                {
                    const auto key = parseKey(token);
                    addEvent(row, key, true);
                    addEvent(row, key, false);
                }
                else
                {
                    if (token.empty() || (token.front() != '+' && token.front() != '-'))
                        throw std::runtime_error("Prefix each recorded key with + for a press or - for a release.");
                    addEvent(row, parseKey(token.substr(1)), token.front() == '+');
                }
            });
            _current = std::move(row);
            _remaining = duration;
        }

        input = _current;
        _current.events.clear();
        --_remaining;
        return true;
    }

    void writeHeader(std::ostream& out, std::uint32_t seed)
    {
        writeLine(out, "timle.tape 1 " + std::to_string(seed) + "\n");
    }

    void writeFrame(std::ostream& out, const GameInput& input)
    {
        std::string held;
        for (std::size_t i = 0; i < input.held.size(); ++i)
        {
            if (!input.held[i])
                continue;
            if (!held.empty())
                held += ',';
            held += utils::toString(static_cast<Key>(i));
        }

        std::string events;
        for (const auto& event : input.events)
        {
            if (event.type != sf::Event::KeyPressed && event.type != sf::Event::KeyReleased)
                throw std::runtime_error("A replay can record only key presses and releases.");
            if (event.key.code < 0 || event.key.code >= sf::Keyboard::KeyCount)
                throw std::runtime_error("Cannot record an unknown key.");
            if (!events.empty())
                events += ',';
            events += event.type == sf::Event::KeyPressed ? '+' : '-';
            events += utils::toString(event.key.code);
        }

        writeLine(out, "1 " + (held.empty() ? "-" : held) + " " + (events.empty() ? "-" : events) + "\n");
    }
}
