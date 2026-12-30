#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <stdexcept>
#include <string>

#include "Replay/tape.hpp"


namespace
{
    void checkEvent(const sf::Event& event, sf::Event::EventType type, sf::Keyboard::Key key)
    {
        REQUIRE(event.type == type);
        CHECK(event.key.code == key);
    }
}

TEST_CASE("A script changes held keys in keyboard order before it taps the listed keys")
{
    std::istringstream source("timle.input 1 42\r\n1 Right,Space -\r\n2 Space,Left Return,Escape\r\n1 - -");
    replay::Tape tape(source);
    CHECK(tape.seed() == 42);
    GameInput input;

    REQUIRE(tape.next(input));
    REQUIRE(input.events.size() == 2);
    checkEvent(input.events[0], sf::Event::KeyPressed, sf::Keyboard::Space);
    checkEvent(input.events[1], sf::Event::KeyPressed, sf::Keyboard::Right);

    REQUIRE(tape.next(input));
    REQUIRE(input.events.size() == 6);
    checkEvent(input.events[0], sf::Event::KeyPressed, sf::Keyboard::Left);
    checkEvent(input.events[1], sf::Event::KeyReleased, sf::Keyboard::Right);
    checkEvent(input.events[2], sf::Event::KeyPressed, sf::Keyboard::Return);
    checkEvent(input.events[3], sf::Event::KeyReleased, sf::Keyboard::Return);
    checkEvent(input.events[4], sf::Event::KeyPressed, sf::Keyboard::Escape);
    checkEvent(input.events[5], sf::Event::KeyReleased, sf::Keyboard::Escape);

    REQUIRE(tape.next(input));
    CHECK(input.held.count() == 2);
    CHECK(input.held.test(sf::Keyboard::Space));
    CHECK(input.held.test(sf::Keyboard::Left));
    CHECK(input.events.empty());

    REQUIRE(tape.next(input));
    CHECK(input.held.none());
    REQUIRE(input.events.size() == 2);
    checkEvent(input.events[0], sf::Event::KeyReleased, sf::Keyboard::Space);
    checkEvent(input.events[1], sf::Event::KeyReleased, sf::Keyboard::Left);
    CHECK_FALSE(tape.next(input));
}

TEST_CASE("A recording preserves repeated events independently of held keys and writes one row per tick")
{
    std::istringstream source("timle.tape 1 4294967295\n2 A,Up -Return,+B,+B,-B\n1 - -\n");
    replay::Tape tape(source);
    CHECK(tape.seed() == 4294967295u);
    std::ostringstream saved;
    replay::writeHeader(saved, tape.seed());
    GameInput input;

    REQUIRE(tape.next(input));
    REQUIRE(input.events.size() == 4);
    checkEvent(input.events[0], sf::Event::KeyReleased, sf::Keyboard::Return);
    checkEvent(input.events[1], sf::Event::KeyPressed, sf::Keyboard::B);
    checkEvent(input.events[2], sf::Event::KeyPressed, sf::Keyboard::B);
    checkEvent(input.events[3], sf::Event::KeyReleased, sf::Keyboard::B);
    replay::writeFrame(saved, input);

    REQUIRE(tape.next(input));
    CHECK(input.events.empty());
    replay::writeFrame(saved, input);
    REQUIRE(tape.next(input));
    CHECK(input.events.empty());
    replay::writeFrame(saved, input);
    CHECK_FALSE(tape.next(input));

    CHECK(saved.str() == "timle.tape 1 4294967295\n1 A,Up -Return,+B,+B,-B\n1 A,Up -\n1 - -\n");
}

TEST_CASE("A missing or invalid header cannot start a replay with the wrong seed")
{
    for (const auto* header : {"", "timle.input 1", "timle.foo 1 42", "timle.tape 2 42",
                               "timle.input 1 -1", "timle.tape 1 4294967296", "timle.input 1 42x",
                               "timle.tape 1 42 extra"})
    {
        CAPTURE(header);
        std::istringstream source(header);
        CHECK_THROWS_AS(replay::Tape{source}, std::runtime_error);
    }
}

TEST_CASE("Invalid rows fail before playback can use part of a tick")
{
    for (const auto* row : {"\n", "0 - -", "-1 - -", "4294967296 - -", "1x - -", "1 -", "1 - - extra",
                            "1  -", "1 - ", "1 Bogus -", "1 A,A -", "1 A, -", "1 - Return,,A", "1 - +Return"})
    {
        CAPTURE(row);
        std::istringstream source(std::string("timle.input 1 0\n1 Up -\n") + row);
        replay::Tape tape(source);
        GameInput input;
        REQUIRE(tape.next(input));
        CHECK_THROWS_AS(tape.next(input), std::runtime_error);
        CHECK(input.held.test(sf::Keyboard::Up));
    }

    for (const auto* events : {"Return", "+", "+A,-Bogus", "-A,", "+A,,+B"})
    {
        CAPTURE(events);
        std::istringstream source(std::string("timle.tape 1 0\n1 - ") + events);
        replay::Tape tape(source);
        GameInput input;
        CHECK_THROWS_AS(tape.next(input), std::runtime_error);
    }
}

TEST_CASE("A recorder rejects unsupported input before it writes any part of the tick")
{
    std::ostringstream saved;
    GameInput input;
    sf::Event event{};
    event.type = sf::Event::KeyPressed;
    event.key = {};
    event.key.code = sf::Keyboard::A;
    input.events.push_back(event);

    event.key.code = sf::Keyboard::Unknown;
    input.events.push_back(event);
    CHECK_THROWS_AS(replay::writeFrame(saved, input), std::runtime_error);
    CHECK(saved.str().empty());

    input.events.back().key.code = sf::Keyboard::A;
    input.events.back().type = sf::Event::Closed;
    CHECK_THROWS_AS(replay::writeFrame(saved, input), std::runtime_error);
    CHECK(saved.str().empty());
}

TEST_CASE("A stream failure cannot silently end playback or lose a recorded tick")
{
    std::istringstream source("timle.tape 1 0\n1 - -\n");
    replay::Tape tape(source);
    source.setstate(std::ios::badbit | std::ios::eofbit);
    GameInput input;
    CHECK_THROWS_AS(tape.next(input), std::runtime_error);

    std::ostringstream saved;
    saved.setstate(std::ios::badbit);
    CHECK_THROWS_AS(replay::writeHeader(saved, 42), std::runtime_error);
    CHECK_THROWS_AS(replay::writeFrame(saved, input), std::runtime_error);
}
