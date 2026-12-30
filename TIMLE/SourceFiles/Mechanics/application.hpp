#pragma once

#include <bitset>
#include <memory>
#include <optional>

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/System/Time.hpp>

#include "Interface/level.hpp"
#include "Mechanics/resource_identifiers.hpp"
#include "Mechanics/audio_manager.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Player/player.hpp"
#include "States/state_stack.hpp"
#ifdef TIMLE_DEVELOPER
#include "Replay/console.hpp"
#include "Replay/recording.hpp"
#endif


/**
 * \brief Main class of this project.
 */
class Application
{
    private:
        /**
         * \brief Constant for time per frame limits.
         */
        static const sf::Time               TimePerFrame;

        /**
         * \brief Array of constant for backgrounds in different levels.
         */
        static const std::vector<sf::Color> mColorConstants;
    
        const sf::String&                   _windowTitle;

        /**
         * \brief Active window to using.
         */
        sf::RenderWindow                    _window;
        sf::Image                           _windowIcon;
        std::optional<sf::Vector2u>         _windowedSize;
        sf::Vector2i                        _windowedPosition;
        sf::Clock                           _frameClock;
        std::bitset<sf::Keyboard::KeyCount> _pressedKeys;
        bool                                _focused = true;
        bool                                _verticalSync = true;

        /**
         * \brief Variable, which contains all textures for this app.
         */
        TextureHolder                       _textures;

        /**
         * \brief Variable, which contains all fonts for this app.
         */
        FontHolder                          _fonts;

        /**
        * \brief Variable, which contains all sounds for this app.
        */
        SoundBufferHolder                   _sounds;
        AudioManager                        _audio;

        /**
         * \brief Variable, which contains all player's data.
         */
        PlayerInfo                          _playerInfo;

        /**
         * \brief Structure for containing all settings.
         */
        State::CurrentSettings              _currentSettings;
    
        /**
         * \brief Loading hands each level to the next game state.
         */
        std::unique_ptr<level>              _pendingLevel;
        // Destroy the states and join their workers before releasing the pending level.
        StateStack                          _stateStack;
#ifdef TIMLE_DEVELOPER
        replay::Console                     _console;
        std::optional<replay::Recording>     _capture;
        std::string                         _selectedScene;
        std::uint32_t                       _seed = 0;
        std::uint64_t                       _tick = 0;
        bool                                _assisted = false;

        void advanceLive(GameInput input);
        void beginCapture(const std::string& directory);
        void startScene(const replay::Scene& scene);
        void command(const std::string& line);
        void printStatus();
        std::wstring status() const;
#endif
    
        /**
         * \brief Text for appearing current FPS of this app.
         */
        sf::Text                            _statisticsText;

        /**
         * \brief Time for updating current FPS of this app.
         */
        sf::Time                            _statisticsUpdateTime;

        /**
         * \brief Number FPS of this app.
         */
        std::size_t                         _statisticsNumFrames;


    private:
        /**
         * \brief App loop that processes all input events.
         */
        GameInput readInput();
        void configureWindow();
        void applyWindowSettings();
        void advance(const GameInput& input);
        
        /**
         * \brief        Update stack of the states.
         * \param[in] dt Delta time parameter.
         */
        void update(const sf::Time dt);
        
        /**
         * \brief Manipulate with window (such as drawing and changing view).
         */
        void drawFrame();
    
        /**
         * \brief        Update statictics information of the app.
         * \param[in] dt Delta time parameter.
         */
        void updateStatistics(const sf::Time dt);
        /**
         * \brief Register states for working with it.
         */
        void registerStates();


    public:
        /**
         * \brief Default constructor.
         */
             Application();

        
        /**
         * \brief Main app loop.
         */
        void run();
#ifdef TIMLE_DEVELOPER
        static void runReplay(int argc, char** argv);
#endif
};
