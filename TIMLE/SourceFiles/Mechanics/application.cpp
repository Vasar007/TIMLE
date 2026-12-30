#include <algorithm>

#include "Interface/layout.hpp"
#include "States/changing_state.hpp"
#include "States/choosing_state.hpp"
#include "States/dialog_state.hpp"
#include "States/game_over_state.hpp"
#include "States/game_state.hpp"
#include "States/loading_state.hpp"
#include "States/menu_state.hpp"
#include "States/pause_state.hpp"
#include "States/state.hpp"
#include "States/state_identifiers.hpp"
#include "States/settings_state.hpp"
#include "States/title_state.hpp"
#include "States/titre_state.hpp"
#include "States/transition_state.hpp"
#include "Utils/utility.hpp"

#include "Mechanics/application.hpp"


const sf::Time Application::TimePerFrame = sf::seconds(1.f / 60.f);

const std::vector<sf::Color> Application::mColorConstants{ sf::Color(85, 170, 255), 
                                                           sf::Color(86, 97, 104)   };

Application::Application()
: _window(sf::VideoMode(1280, 720), "TIMLE", sf::Style::Default)
, _currentSettings(_window.getSize(), State::WindowStyle::Default, 100.f,
                   Fonts::ID::Main, State::ActualLanguage::Russian, State::DebugMode::DebugOff)
, _stateStack(State::Context(_window, _textures, _fonts, _sounds, _audio, _playerInfo, _currentSettings))
, _statisticsNumFrames(0)
{
    configureWindow();

    _fonts.load(Fonts::ID::Main,                 "Media/Other/Noto Serif.ttf");

    _textures.load(Textures::ID::TitleScreen,    "Media/Textures/Menu/Back.png");
    _textures.load(Textures::ID::ButtonNormal,   "Media/Textures/Menu/ButtonNormal.png");
    _textures.load(Textures::ID::ButtonSelected, "Media/Textures/Menu/ButtonSelected.png");
    _textures.load(Textures::ID::ButtonPressed,  "Media/Textures/Menu/ButtonPressed.png");
    _textures.load(Textures::ID::DialogBox,      "Media/Textures/Interface/DialogBox.png");

    _sounds.load(Sounds::ID::ButtonCLick,        "Media/Sounds/MenuSelectionClick.wav");

    _statisticsText.setFont(_fonts.get(Fonts::ID::Main));
    _statisticsText.setPosition(5.f, 5.f);
    _statisticsText.setCharacterSize(10);

    registerStates();
    _stateStack.pushState(States::ID::Title);
}

void Application::run()
{
    _focused = _window.hasFocus();
    sf::Clock clock;
    sf::Time timeSinceLastUpdate = sf::Time::Zero;

    while (_window.isOpen())
    {
        sf::Time dt = clock.restart();
        timeSinceLastUpdate += dt;
        while (timeSinceLastUpdate > TimePerFrame)
        {
            timeSinceLastUpdate -= TimePerFrame;

            advance(readInput());
            if (!_window.isOpen())
            {
                return;
            }
        }

        updateStatistics(dt);
        drawFrame();
        _window.display();
    }
}

void Application::configureWindow()
{
    _pressedKeys.reset();
    _window.setKeyRepeatEnabled(false);
    _window.setVerticalSyncEnabled(_verticalSync);
    _window.setView(GUI::uiView(_window.getSize()));
}

void Application::applyWindowSettings()
{
    auto& settings = _currentSettings;
    const auto current = _window.getSize();
    const bool fullscreen = settings.mWindowStyle == State::WindowStyle::Fullscreen;
    if (fullscreen && (!_windowedSize || settings.mSizeSelected))
    {
        auto mode = sf::VideoMode::getDesktopMode();
        const auto& modes = sf::VideoMode::getFullscreenModes();
        if (settings.mSizeSelected)
        {
            const auto selected = std::find_if(modes.begin(), modes.end(), [&](sf::VideoMode candidate)
            {
                return candidate.width == settings.mWindowSize.x && candidate.height == settings.mWindowSize.y;
            });
            if (selected != modes.end())
            {
                mode = *selected;
            }
        }

        if (!modes.empty())
        {
            if (!_windowedSize)
            {
                _windowedSize = current;
            }
            _window.create(mode.isValid() ? mode : modes.front(), "TIMLE", sf::Style::Fullscreen);
            configureWindow();
        }
    }
    else if (!fullscreen && (_windowedSize || (settings.mSizeSelected && settings.mWindowSize != current)))
    {
        const auto size = settings.mSizeSelected ? settings.mWindowSize : _windowedSize.value();
        _window.create(sf::VideoMode(size.x, size.y), "TIMLE", sf::Style::Default);
        _windowedSize.reset();
        configureWindow();
    }

    settings.mApplyWindow = false;
    settings.mSizeSelected = false;
    settings.mWindowSize = _window.getSize();
    settings.mWindowStyle = _windowedSize ? State::WindowStyle::Fullscreen : State::WindowStyle::Default;

    sf::Event resized{};
    resized.type = sf::Event::Resized;
    resized.size = {settings.mWindowSize.x, settings.mWindowSize.y};
    _stateStack.handleEvent(resized);
}

GameInput Application::readInput()
{
    GameInput input;
    sf::Event event{};
    while (_window.pollEvent(event))
    {
        if (event.type == sf::Event::LostFocus || event.type == sf::Event::GainedFocus)
        {
            // A key held across a focus change needs a fresh press in this window.
            _focused = event.type == sf::Event::GainedFocus;
            _pressedKeys.reset();
        }
        else if (event.type == sf::Event::Resized)
        {
            if (!_currentSettings.mSizeSelected && event.size.width && event.size.height)
            {
                _currentSettings.mWindowSize = _window.getSize();
            }
        }
        else if (!_focused && event.type != sf::Event::Closed)
        {
            continue;
        }
        else if (event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased)
        {
            const auto key = event.key.code;
            const bool pressed = event.type == sf::Event::KeyPressed;
            if (key == sf::Keyboard::Unknown || (!pressed && !_pressedKeys.test(key)))
            {
                continue;
            }
            _pressedKeys.set(key, pressed);
            if (key == sf::Keyboard::F11)
            {
                if (!pressed)
                {
                    _currentSettings.mWindowStyle = _windowedSize ? State::WindowStyle::Default
                                                                 : State::WindowStyle::Fullscreen;
                    _currentSettings.mSizeSelected = false;
                    _currentSettings.mApplyWindow = true;
                }
                continue;
            }
        }
        input.events.push_back(event);
    }
    if (_focused)
    {
        _playerInfo.pollKeys(input);
        input.held &= _pressedKeys;
    }
    return input;
}

void Application::advance(const GameInput& input)
{
    const auto doorKey = _playerInfo.getAssignedKey(PlayerInfo::Action::UseDoor);
    bool doorDown = _playerInfo.isPressed(PlayerInfo::Action::UseDoor);
    const bool playing = _stateStack.top() == States::ID::Game;
    bool sawDoorPress = false;
    bool pressedInGame = false;
    _playerInfo.applyInput(input);
    for (const auto& event : input.events)
    {
        if (event.type == sf::Event::Closed)
        {
            _window.close();
            return;
        }
        // A single update can resume the game and then receive another key.
        if (doorKey != sf::Keyboard::Unknown &&
            (event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased) &&
            event.key.code == doorKey)
        {
            if (event.type == sf::Event::KeyPressed)
            {
                sawDoorPress = true;
                if (!doorDown && _stateStack.top() == States::ID::Game)
                {
                    pressedInGame = true;
                }
            }
            doorDown = event.type == sf::Event::KeyPressed;
        }
        _stateStack.handleEvent(event);
    }

    if (_currentSettings.mApplyWindow)
    {
        applyWindowSettings();
    }
    if (!_focused)
    {
        return;
    }

    // A release can be followed by a new press between the event queue and the poll.
    const bool polledPress = playing && !sawDoorPress && !doorDown &&
                             _playerInfo.isPressed(PlayerInfo::Action::UseDoor);
    _playerInfo.mDoorPressed = !_playerInfo.mNeedTransit && !_playerInfo.mDoTransit &&
                                (pressedInGame || polledPress);
    update(TimePerFrame);
    if (_stateStack.isEmpty())
    {
        _window.close();
    }
}

void Application::update(const sf::Time dt)
{
    _stateStack.update(dt);
}

void Application::drawFrame()
{
    switch (_playerInfo.getLevelNumber())
    {
        case 1:
            _window.clear(mColorConstants.at(0));
            break;
        case 2:
            _window.clear(mColorConstants.at(1));
            break;
        case 3:
            _window.clear(mColorConstants.at(0));
            break;
        default:
            _window.clear(mColorConstants.at(0));
            break;
    }

    _stateStack.draw();

    _window.setView(GUI::uiView(_window.getSize()));
    _window.draw(_statisticsText);
}

void Application::updateStatistics(const sf::Time dt)
{
    _statisticsUpdateTime += dt;
    _statisticsNumFrames += 1;
    if (_statisticsUpdateTime >= sf::seconds(1.0f))
    {
        _statisticsText.setString("FPS: " + utils::toString(_statisticsNumFrames));

        _statisticsUpdateTime -= sf::seconds(1.0f);
        _statisticsNumFrames = 0;
    }
}

void Application::registerStates()
{
    _stateStack.registerState<TitleState>(States::ID::Title);
    _stateStack.registerState<MenuState>(States::ID::Menu);
    _stateStack.registerState<GameState>(States::ID::Game);
    _stateStack.registerState<LoadingState>(States::ID::Loading);
    _stateStack.registerState<PauseState>(States::ID::Pause);
    _stateStack.registerState<SettingsState>(States::ID::Settings);
    _stateStack.registerState<GameOverState>(States::ID::GameOver);
    _stateStack.registerState<DialogState>(States::ID::Dialog);
    _stateStack.registerState<ChoosingState>(States::ID::Choosing);
    _stateStack.registerState<TitreState>(States::ID::Titre);
    _stateStack.registerState<ChanginState>(States::ID::ChangingSettings);
    _stateStack.registerState<TransitionState>(States::ID::Transit);
}
