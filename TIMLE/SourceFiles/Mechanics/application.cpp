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
: _window(sf::VideoMode(1280, 720), "TIMLE", sf::Style::Close)
, _currentSettings(_window.getSize(), State::WindowStyle::Close, 100.f, 
                   Fonts::ID::Main, State::ActualLanguage::Russian, State::DebugMode::DebugOff)
, _stateStack(State::Context(_window, _textures, _fonts, _sounds, _audio, _playerInfo, _currentSettings))
, _statisticsNumFrames(0)
{
    _window.setKeyRepeatEnabled(false);
    _window.setVerticalSyncEnabled(true);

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

GameInput Application::readInput()
{
    GameInput input;
    sf::Event event{};
    while (_window.pollEvent(event))
    {
        input.events.push_back(event);
    }
    _playerInfo.pollKeys(input);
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

    _window.setView(_window.getDefaultView());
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
