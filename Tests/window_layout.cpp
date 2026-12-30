#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include "Interface/container.hpp"
#include "Interface/layout.hpp"


namespace
{
    // Use SFML's viewport rounding and coordinate transforms without opening a window.
    class Target final : public sf::RenderTarget
    {
        public:
            explicit Target(sf::Vector2u size) : _size(size) {}
            sf::Vector2u getSize() const override { return _size; }

        private:
            sf::Vector2u _size;
    };

    class Control final : public GUI::Component
    {
        public:
            bool isSelectable() const override { return true; }
            bool contains(sf::Vector2f point) const override
            {
                return sf::FloatRect(getPosition(), {200.f, 50.f}).contains(point);
            }
            void activate() override { ++clicks; }
            void handleEvent(const sf::Event&) override {}
            void draw(sf::RenderTarget&, sf::RenderStates) const override {}

            int clicks = 0;
    };

    sf::Event mouse(sf::Event::EventType type, int x, int y)
    {
        sf::Event event{};
        event.type = type;
        if (type == sf::Event::MouseMoved)
        {
            event.mouseMove = {x, y};
        }
        else
        {
            event.mouseButton = {sf::Mouse::Left, x, y};
        }
        return event;
    }
}

TEST_CASE("The whole interface fits the window and the settings button follows it")
{
    struct Example
    {
        sf::Vector2u size;
        sf::IntRect viewport;
        sf::Vector2i settings;
    };
    const Example examples[] = {
        {{1280, 720}, {0, 0, 1280, 720}, {200, 375}},
        {{1600, 900}, {0, 0, 1600, 900}, {250, 469}},
        {{1920, 1080}, {0, 0, 1920, 1080}, {300, 563}},
        {{2560, 1440}, {0, 0, 2560, 1440}, {400, 750}},
        {{3840, 2160}, {0, 0, 3840, 2160}, {600, 1125}},
        {{3440, 1440}, {440, 0, 2560, 1440}, {840, 750}},
        {{2560, 1080}, {320, 0, 1920, 1080}, {620, 563}},
        {{1024, 768}, {0, 96, 1024, 576}, {160, 396}},
        {{1280, 1024}, {0, 152, 1280, 720}, {200, 527}}
    };

    for (const auto& example : examples)
    {
        CAPTURE(example.size.x, example.size.y);
        Target target(example.size);
        target.setView(sf::View({5000.f, 1500.f}, {640.f, 360.f}));
        const auto ui = GUI::uiView(example.size);
        CHECK(target.getViewport(ui) == example.viewport);
        CHECK(target.mapCoordsToPixel({1280.f, 720.f}, ui) ==
              sf::Vector2i(example.viewport.left + example.viewport.width,
                           example.viewport.top + example.viewport.height));

        const auto point = GUI::uiPoint(target, example.settings);
        REQUIRE(point.has_value());
        CHECK(std::abs(point->x - 200.f) < 0.5f);
        CHECK(std::abs(point->y - 375.f) < 0.5f);
    }
}

TEST_CASE("Background art covers the window with a centered crop")
{
    const sf::Vector2f art(1920.f, 1080.f);
    const auto wide = GUI::backgroundView({2560, 1080}, art);
    CHECK(wide.getCenter() == sf::Vector2f(960.f, 540.f));
    CHECK(wide.getSize() == sf::Vector2f(1920.f, 810.f));
    CHECK(Target({2560, 1080}).getViewport(wide) == sf::IntRect(0, 0, 2560, 1080));

    const auto tall = GUI::backgroundView({1024, 768}, art);
    CHECK(tall.getCenter() == sf::Vector2f(960.f, 540.f));
    CHECK(tall.getSize() == sf::Vector2f(1440.f, 1080.f));
    CHECK(GUI::backgroundView({1280, 720}, art).getSize() == art);
    CHECK(GUI::backgroundView({3840, 2160}, art).getSize() == art);
}

TEST_CASE("Bars and minimized windows never map to a control")
{
    const Target wide({2560, 1080});
    CHECK_FALSE(GUI::uiPoint(wide, {319, 540}));
    CHECK(GUI::uiPoint(wide, {320, 540}));
    CHECK_FALSE(GUI::uiPoint(wide, {2240, 540}));
    CHECK_FALSE(GUI::uiPoint(Target({1024, 768}), {160, 95}));
    CHECK_FALSE(GUI::uiPoint(Target({0, 720}), {0, 10}));
    CHECK_FALSE(GUI::uiPoint(Target({1280, 0}), {10, 0}));
}

TEST_CASE("Only a left press and release on the same visible button activates it")
{
    const Target target({2560, 1080});
    GUI::Container menu;
    menu.setPosition(100.f, 300.f);
    const auto play = std::make_shared<Control>();
    const auto settings = std::make_shared<Control>();
    settings->setPosition(0.f, 50.f);
    menu.pack(play);
    menu.pack(settings);

    const auto press = mouse(sf::Event::MouseButtonPressed, 620, 563);
    const auto release = mouse(sf::Event::MouseButtonReleased, 620, 563);
    menu.handleEvent(mouse(sf::Event::MouseMoved, 620, 563), target);
    CHECK(settings->isSelected());
    CHECK_FALSE(play->isSelected());

    menu.handleEvent(press, target);
    CHECK(settings->clicks == 0);
    menu.handleEvent(release, target);
    menu.handleEvent(release, target);
    CHECK(settings->clicks == 1);

    menu.handleEvent(press, target);
    menu.handleEvent(mouse(sf::Event::MouseButtonReleased, 620, 487), target);
    CHECK(play->clicks == 0);
    CHECK(settings->clicks == 1);
    menu.handleEvent(press, target);
    menu.handleEvent(mouse(sf::Event::MouseButtonReleased, 100, 563), target);
    CHECK(settings->clicks == 1);
    menu.handleEvent(release, target);
    CHECK(settings->clicks == 1);

    auto right = press;
    right.mouseButton.button = sf::Mouse::Right;
    menu.handleEvent(right, target);
    menu.handleEvent(release, target);
    CHECK(settings->clicks == 1);
    for (const auto type : {sf::Event::LostFocus, sf::Event::Resized, sf::Event::MouseLeft})
    {
        CAPTURE(type);
        sf::Event interrupt{};
        interrupt.type = type;
        menu.handleEvent(press, target);
        menu.handleEvent(interrupt, target);
        menu.handleEvent(release, target);
        CHECK(settings->clicks == 1);
        CHECK(play->clicks == 0);
    }
    CHECK(settings->clicks == 1);
    CHECK(play->clicks == 0);

    sf::Event key{};
    key.type = sf::Event::KeyReleased;
    key.key.code = sf::Keyboard::Up;
    menu.handleEvent(key, target);
    key.key.code = sf::Keyboard::Return;
    menu.handleEvent(key, target);
    CHECK(play->clicks == 1);
}

TEST_CASE("Hovering over Exit while holding Enter on Resume cancels the press")
{
    const Target target({1280, 720});
    GUI::Container pause;
    const auto resume = std::make_shared<Control>();
    const auto exitMenu = std::make_shared<Control>();
    resume->setPosition(540.f, 363.f);
    exitMenu->setPosition(540.f, 413.f);
    pause.pack(resume);
    pause.pack(exitMenu);

    sf::Event key{};
    key.type = sf::Event::KeyPressed;
    key.key.code = sf::Keyboard::Return;
    pause.handleEvent(key, target);
    pause.handleEvent(mouse(sf::Event::MouseMoved, 640, 438), target);
    REQUIRE(exitMenu->isSelected());
    key.type = sf::Event::KeyReleased;
    pause.handleEvent(key, target);
    CHECK(exitMenu->clicks == 0);
    CHECK(resume->clicks == 0);

    key.type = sf::Event::KeyPressed;
    pause.handleEvent(key, target);
    key.type = sf::Event::KeyReleased;
    pause.handleEvent(key, target);
    CHECK(exitMenu->clicks == 1);
}

TEST_CASE("The continue prompt consumes a complete click before the menu opens")
{
    const Target target({2560, 1080});
    GUI::ContinuePrompt prompt;
    const auto press = mouse(sf::Event::MouseButtonPressed, 620, 563);
    const auto release = mouse(sf::Event::MouseButtonReleased, 620, 563);
    CHECK_FALSE(prompt.handleEvent(release, target));
    CHECK_FALSE(prompt.handleEvent(press, target));
    CHECK_FALSE(prompt.handleEvent(mouse(sf::Event::MouseButtonReleased, 200, 563), target));
    CHECK_FALSE(prompt.handleEvent(press, target));
    CHECK(prompt.handleEvent(release, target));
    CHECK_FALSE(prompt.handleEvent(release, target));
}
