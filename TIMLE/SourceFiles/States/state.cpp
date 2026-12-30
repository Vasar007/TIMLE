#include "state_stack.hpp"

#include "States/state.hpp"


State::CurrentSettings::CurrentSettings(const sf::Vector2u windowSize, 
                                        const WindowStyle windowStyle, const float musicVolume, 
                                        const Fonts::ID fontType, const ActualLanguage language,
                                        const DebugMode debugMode)
: mWindowSize(windowSize)
, mWindowStyle(windowStyle)
, mMusicVolume(musicVolume)
, mFontType(fontType)
, mLanguage(language)
, mDebugMode(debugMode)
, mPressedButton()
, mHasAnyChanges(false)
{
}


State::Context::Context(sf::RenderWindow& window, TextureHolder& textures, FontHolder& fonts,
                        SoundBufferHolder& sounds, AudioManager& audio,
                        PlayerInfo& playerInfo, CurrentSettings& currentSettings,
                        std::unique_ptr<level>& pendingLevel)
: mWindow(&window)
, mTextures(&textures)
, mFonts(&fonts)
, mSounds(&sounds)
, mAudio(&audio)
, mPlayerInfo(&playerInfo)
, mCurrentSettings(&currentSettings)
, mPendingLevel(&pendingLevel)
{
}

State::State(StateStack& stack, const Context context)
: _stack(&stack)
, _context(context)
{
}

bool State::handlePauseEvent(const sf::Event& event) const
{
    if (event.type == sf::Event::KeyPressed &&
        (event.key.code == sf::Keyboard::Escape || event.key.code == sf::Keyboard::P))
    {
        requestStackPush(States::ID::Pause);
        return true;
    }
    return false;
}

void State::requestStackPush(const States::ID stateID) const
{
    _stack->pushState(stateID);
}

void State::requestStackPop() const
{
    _stack->popState();
}

void State::requestStateClear() const
{
    _stack->clearStates();
}

State::Context State::getContext() const noexcept
{
    return _context;
}
