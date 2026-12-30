#include <catch2/catch_test_macros.hpp>

#include "Replay/console.hpp"


namespace
{
    using Key = sf::Keyboard;

    sf::Event press(Key::Key key)
    {
        sf::Event event{};
        event.type = sf::Event::KeyPressed;
        event.key.code = key;
        event.key.scancode = Key::Scan::Unknown;
        return event;
    }

    void type(replay::Console& panel, const std::wstring& text)
    {
        sf::Event event{};
        event.type = sf::Event::TextEntered;
        for (auto c : text)
        {
            event.text.unicode = c;
            REQUIRE(panel.consume(event));
        }
    }
}

TEST_CASE("The physical grave key toggles once and its text never prefixes a command")
{
    for (const wchar_t symbol : std::wstring(L"`~ёЁ²^"))
    {
        CAPTURE(static_cast<int>(symbol));
        replay::Console panel;
        auto toggle = press(symbol > 127 ? Key::Unknown : Key::Grave);
        toggle.key.scancode = Key::Scan::Grave;
        toggle.key.shift = symbol == '~' || symbol == L'Ё';
        REQUIRE(panel.consume(toggle));
        REQUIRE(panel.consume(toggle));
        REQUIRE(panel.frozen());
        type(panel, {symbol});
        auto release = toggle;
        release.type = sf::Event::KeyReleased;
        REQUIRE(panel.consume(release));
        type(panel, L"status");
        REQUIRE(panel.consume(press(Key::Enter)));
        CHECK(panel.submitted() == "status");
        CHECK_FALSE(panel.submitted());
        REQUIRE(panel.consume(toggle));
        REQUIRE(panel.consume(release));
        CHECK_FALSE(panel.frozen());
        CHECK_FALSE(panel.consume(press(Key::Right)));
    }
}

TEST_CASE("History restores the draft after editing, focus loss and reopening")
{
    replay::Console panel;
    REQUIRE(panel.consume(press(Key::Grave)));
    REQUIRE(panel.consume(press(Key::S)));
    type(panel, L"sene 12");
    REQUIRE(panel.consume(press(Key::Home)));
    REQUIRE(panel.consume(press(Key::Right)));
    type(panel, L"c");
    REQUIRE(panel.consume(press(Key::End)));
    REQUIRE(panel.consume(press(Key::Backspace)));
    REQUIRE(panel.consume(press(Key::Enter)));
    REQUIRE(panel.submitted() == "scene 1");

    type(panel, L"discard");
    REQUIRE(panel.consume(press(Key::Delete)));
    type(panel, L"step");
    REQUIRE(panel.consume(press(Key::Up)));
    sf::Event event{};
    event.type = sf::Event::LostFocus;
    CHECK_FALSE(panel.consume(event));
    event.type = sf::Event::GainedFocus;
    CHECK_FALSE(panel.consume(event));
    REQUIRE(panel.frozen());
    REQUIRE(panel.consume(press(Key::Down)));
    REQUIRE(panel.consume(press(Key::Enter)));
    CHECK(panel.submitted() == "step");
    type(panel, L"cancel");
    REQUIRE(panel.consume(press(Key::Escape)));
    REQUIRE_FALSE(panel.frozen());
    REQUIRE(panel.consume(press(Key::Grave)));
    REQUIRE(panel.consume(press(Key::Up)));
    REQUIRE(panel.consume(press(Key::Up)));
    REQUIRE(panel.consume(press(Key::Enter)));
    CHECK(panel.submitted() == "scene 1");
    event.type = sf::Event::Closed;
    CHECK_FALSE(panel.consume(event));
}

TEST_CASE("Closing the panel keeps an explicit pause and a recording blocks console input")
{
    replay::Console panel;
    panel.paused = true;
    REQUIRE(panel.consume(press(Key::Grave)));
    REQUIRE(panel.consume(press(Key::Escape)));
    CHECK(panel.frozen());
    CHECK(panel.consume(press(Key::Right)));

    replay::Console recorder;
    recorder.recording = true;
    CHECK(recorder.consume(press(Key::Grave)));
    CHECK_FALSE(recorder.frozen());
    CHECK_FALSE(recorder.consume(press(Key::Enter)));
    CHECK_FALSE(recorder.submitted());
    CHECK_FALSE(recorder.consume(press(Key::F10)));
}
