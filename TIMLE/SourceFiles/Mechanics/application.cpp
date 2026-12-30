#include <algorithm>

#ifdef TIMLE_DEVELOPER
#include <ctime>
#endif
#include <SFML/Graphics/RectangleShape.hpp>

#include "Interface/layout.hpp"
#include "Mechanics/texts.hpp"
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


namespace
{
    // SFML uses the initial title as the X11 window class.
    constexpr char windowClass[] = "TIMLE";
}

const sf::Time Application::TimePerFrame = sf::seconds(1.f / 60.f);

const std::vector<sf::Color> Application::mColorConstants{ sf::Color(85, 170, 255), 
                                                           sf::Color(86, 97, 104)   };

Application::Application()
: _windowTitle(texts::ui("window.title"))
, _window(sf::VideoMode(1280, 720), windowClass, sf::Style::Default)
, _currentSettings(_window.getSize(), State::WindowStyle::Default, 100.f,
                   Fonts::ID::Main, State::ActualLanguage::Russian, State::DebugMode::DebugOff)
, _stateStack(State::Context(_window, _textures, _fonts, _sounds, _audio, _playerInfo,
                            _currentSettings, _pendingLevel))
, _statisticsNumFrames(0)
{
    const auto desktop = sf::VideoMode::getDesktopMode();
    _currentSettings.mDesktopSize = {desktop.width, desktop.height};

    _fonts.load(Fonts::ID::Main, utils::dataPath("Media/Other/Noto Serif.ttf"));

    _textures.load(Textures::ID::TitleScreen,    utils::dataPath("Media/Textures/Menu/Back.png"));
    const sf::IntRect rider(1086, 675, 240, 240);
    const auto& title = _textures.get(Textures::ID::TitleScreen);
    if (title.getSize().x >= static_cast<unsigned>(rider.left + rider.width) &&
        title.getSize().y >= static_cast<unsigned>(rider.top + rider.height))
    {
        _windowIcon.create(rider.width, rider.height);
        _windowIcon.copy(title.copyToImage(), 0, 0, rider);
    }
    configureWindow();

    _textures.load(Textures::ID::ButtonNormal,   utils::dataPath("Media/Textures/Menu/ButtonNormal.png"));
    _textures.load(Textures::ID::ButtonSelected, utils::dataPath("Media/Textures/Menu/ButtonSelected.png"));
    _textures.load(Textures::ID::ButtonPressed,  utils::dataPath("Media/Textures/Menu/ButtonPressed.png"));
    _textures.load(Textures::ID::DialogBox,      utils::dataPath("Media/Textures/Interface/DialogBox.png"));

    _sounds.load(Sounds::ID::ButtonCLick, utils::dataPath("Media/Sounds/MenuSelectionClick.wav"));

    _statisticsText.setFont(_fonts.get(Fonts::ID::Main));
    _statisticsText.setPosition(5.f, 5.f);
    _statisticsText.setCharacterSize(10);

    registerStates();
    _stateStack.pushState(States::ID::Title);
}

void Application::run()
{
#ifdef TIMLE_DEVELOPER
    _seed = static_cast<std::uint32_t>(std::time(nullptr));
    utils::seedRandom(_seed);
#endif
    _focused = _window.hasFocus();
    _frameClock.restart();
    const auto maxElapsed = TimePerFrame * sf::Int64{6};
    sf::Time timeSinceLastUpdate = sf::Time::Zero;

    while (_window.isOpen())
    {
        const auto dt = _frameClock.restart();
        // A window drag can block event processing for several seconds.
        timeSinceLastUpdate += std::min(dt, maxElapsed);
        while (timeSinceLastUpdate > TimePerFrame)
        {
            timeSinceLastUpdate -= TimePerFrame;

#ifdef TIMLE_DEVELOPER
            advanceLive(readInput());
#else
            advance(readInput());
#endif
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
    _window.setTitle(_windowTitle);
    _pressedKeys.reset();
    const auto size = _windowIcon.getSize();
    if (size.x && size.y)
    {
        _window.setIcon(size.x, size.y, _windowIcon.getPixelsPtr());
    }
    _window.setKeyRepeatEnabled(false);
    _window.setVerticalSyncEnabled(_verticalSync);
    _window.setView(GUI::uiView(_window.getSize()));
    _frameClock.restart();
}

void Application::applyWindowSettings()
{
    auto& settings = _currentSettings;
    const auto current = _window.getSize();
    const bool fullscreen = settings.mWindowStyle == State::WindowStyle::Fullscreen;
    if (fullscreen && (!_windowedSize || settings.mSizeSelected))
    {
        const auto& modes = sf::VideoMode::getFullscreenModes();
        auto mode = std::find(modes.begin(), modes.end(), sf::VideoMode::getDesktopMode());
        if (settings.mSizeSelected)
        {
            mode = std::find_if(modes.begin(), modes.end(), [&](const sf::VideoMode& candidate)
            {
                return candidate.width == settings.mWindowSize.x && candidate.height == settings.mWindowSize.y;
            });
        }
        else if (mode == modes.end())
        {
            mode = modes.begin();
        }

        if (mode != modes.end())
        {
            if (!_windowedSize)
            {
                _windowedSize = current;
                _windowedPosition = _window.getPosition();
            }
            _window.create(*mode, windowClass, sf::Style::Fullscreen);
            configureWindow();
        }
    }
    else if (!fullscreen && (_windowedSize || (settings.mSizeSelected && settings.mWindowSize != current)))
    {
        const auto size = settings.mSizeSelected ? settings.mWindowSize : _windowedSize.value();
        _window.create(sf::VideoMode(size.x, size.y), windowClass, sf::Style::Default);
        if (_windowedSize && size == *_windowedSize)
        {
            _window.setPosition(_windowedPosition);
        }
        _windowedSize.reset();
        configureWindow();
    }

    settings.mApplyWindow = false;
    settings.mSizeSelected = false;
    settings.mWindowSize = _window.getSize();
    settings.mWindowStyle = _windowedSize ? State::WindowStyle::Fullscreen : State::WindowStyle::Default;
    settings.mAppliedWindowStyle = settings.mWindowStyle;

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
#ifdef TIMLE_DEVELOPER
        if (event.type == sf::Event::Closed)
        {
            input.events.push_back(event);
            break;
        }
        if ((_focused || event.type == sf::Event::GainedFocus) && _console.consume(event))
        {
            if (_console.frozen())
            {
                _pressedKeys.reset();
                input = {};
            }
            if (auto line = _console.submitted())
            {
                command(*line);
            }
            continue;
        }
#endif
        if (event.type == sf::Event::LostFocus || event.type == sf::Event::GainedFocus)
        {
            // A key held across a focus change needs a fresh press in this window.
            _focused = event.type == sf::Event::GainedFocus;
            _pressedKeys.reset();
        }
        else if (event.type == sf::Event::Resized)
        {
            _frameClock.restart();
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
                const bool choosingSize = _stateStack.top() == States::ID::ChangingSettings &&
                                          _currentSettings.mPressedButton == SettingsState::Setting::WindowSize;
                if (!pressed && !choosingSize)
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
#ifdef TIMLE_DEVELOPER
        // Another event in this update can start a new game from this menu.
        if (_stateStack.top() == States::ID::Menu)
        {
            _selectedScene.clear();
        }
#endif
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
#ifdef TIMLE_DEVELOPER
    if (_stateStack.top() == States::ID::Menu)
    {
        _selectedScene.clear();
    }
#endif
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
    _window.clear(sf::Color::Black);
    const auto ui = GUI::uiView(_window.getSize());
    _window.setView(ui);
    sf::RectangleShape background(GUI::logicalSize);
    background.setFillColor(mColorConstants.at(_playerInfo.getLevelNumber() == 2 ? 1 : 0));
    _window.draw(background);

    _stateStack.draw();

    _window.setView(ui);
    _window.draw(_statisticsText);
#ifdef TIMLE_DEVELOPER
    _console.draw(_window, _fonts.get(Fonts::ID::Main), _assisted);
#endif
}

void Application::updateStatistics(const sf::Time dt)
{
    _statisticsUpdateTime += dt;
    _statisticsNumFrames += 1;
    if (_statisticsUpdateTime >= sf::seconds(1.0f))
    {
        _statisticsText.setString(texts::ui("fps") + " " + utils::toString(_statisticsNumFrames));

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
