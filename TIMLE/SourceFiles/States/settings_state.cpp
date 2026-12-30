#include <SFML/Graphics/RenderWindow.hpp>

#include "Interface/layout.hpp"
#include "Mechanics/texts.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Utils/utility.hpp"

#include "States/settings_state.hpp"


SettingsState::SettingsState(StateStack& stack, Context context)
: State(stack, context)
, _currentSettings(context.mCurrentSettings)
{
    // Define some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    _backgroundSprite.setTexture(context.mTextures->get(Textures::ID::TitleScreen));
    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    const float border = windowCenter.y - (windowSize.y / 2.f);
    
    // Build key binding buttons and labels.
    addButtonLabel(PlayerInfo::Action::MoveLeft,      border + 100.f, texts::ui("controls.left"), context);
    addButtonLabel(PlayerInfo::Action::MoveRight,     border + 150.f, texts::ui("controls.right"), context);
    addButtonLabel(PlayerInfo::Action::MoveUp,        border + 200.f, texts::ui("controls.jump"), context);
    addButtonLabel(PlayerInfo::Action::MoveDown,      border + 250.f, texts::ui("controls.down"), context);
    addButtonLabel(PlayerInfo::Action::Fire,          border + 300.f, texts::ui("controls.attack"), context);
    addButtonLabel(PlayerInfo::Action::LaunchMissile, border + 350.f, texts::ui("controls.special"), context);
    addButtonLabel(PlayerInfo::Action::UseDoor,       border + 400.f, texts::ui("controls.interact"), context);

    addButtonLabel(SettingsState::Setting::WindowSize,  border + 100.f, texts::ui("settings.size"), context);
    addButtonLabel(SettingsState::Setting::WindowStyle, border + 150.f, texts::ui("settings.mode"), context);
    addButtonLabel(SettingsState::Setting::MusicVolume, border + 200.f, texts::ui("settings.volume"), context);
    addButtonLabel(SettingsState::Setting::FontType,    border + 250.f, texts::ui("settings.font"), context);
    addButtonLabel(SettingsState::Setting::Language,    border + 300.f, texts::ui("settings.language"), context);
    addButtonLabel(SettingsState::Setting::DebugMode,   border + 350.f, texts::ui("settings.debug"), context);

    updateLabels();

    // Button for changing settings.
    auto changeWindowSize = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                          *context.mSounds);
    changeWindowSize->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                                  windowCenter.y + (windowSize.y / 2.f) - 150.f);
    changeWindowSize->setText(texts::ui("settings.apply"));
    changeWindowSize->setCallback([this]()
    {
        if (_currentSettings->mHasAnyChanges || _currentSettings->mSizeSelected ||
            _currentSettings->mWindowStyle != _currentSettings->mAppliedWindowStyle)
        {
            _currentSettings->mApplyWindow = true;
            _currentSettings->mHasAnyChanges = false;
            getContext().mAudio->setMusicVolume(_currentSettings->mMusicVolume);
        }

        std::cout << "Settings were changed!\n";
    });

    // Create return button.
    auto backButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                    *context.mSounds);
    backButton->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                            windowCenter.y + (windowSize.y / 2.f) - 100.f);
    backButton->setText(texts::ui("settings.back"));
    backButton->setCallback([this]()
    {
        if (!_currentSettings->mApplyWindow)
        {
            _currentSettings->mSizeSelected = false;
            _currentSettings->mWindowSize = getContext().mWindow->getSize();
            _currentSettings->mWindowStyle = _currentSettings->mAppliedWindowStyle;
        }
        requestStackPop();
    });

    _guiContainer.pack(changeWindowSize);
    _guiContainer.pack(backButton);
}

void SettingsState::draw()
{
    auto& window = *getContext().mWindow;

    if (_shownSize != _currentSettings->mWindowSize || _shownStyle != _currentSettings->mWindowStyle)
    {
        updateLabels();
    }
    GUI::drawBackground(window, _backgroundSprite);
    window.draw(_guiContainer);
}

bool SettingsState::update(sf::Time)
{
    if (_currentSettings->mHasAnyChanges)
    {
        updateLabels();
    }

    return true;
}

bool SettingsState::handleEvent(const sf::Event& event)
{
    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Return)
    {
        _sound.play();
    }

    bool isKeyBinding = false;
    
    // Iterate through all key binding buttons to see if they are being pressed,
    // waiting for the user to enter a key.
    const auto actionCount = static_cast<std::size_t>(PlayerInfo::Action::ActionCount);
    for (std::size_t action = 0; action < actionCount; ++action)
    {
        if (_bindingButtons.at(action)->isActive())
        {
            isKeyBinding = true;
            if (event.type == sf::Event::KeyReleased)
            {
                getContext().mPlayerInfo->assignKey(static_cast<PlayerInfo::Action>(action), 
                                                    event.key.code);
                _bindingButtons.at(action)->deactivate();
            }
            break;
        }
    }

    // If pressed button changed key bindings, update labels;
    // otherwise consider other buttons in container.
    if (isKeyBinding)
    {
        updateLabels();
    }
    else
    {
        _guiContainer.handleEvent(event, *getContext().mWindow);
    }

    return false;
}

void SettingsState::updateLabels()
{
    _shownSize = _currentSettings->mWindowSize;
    _shownStyle = _currentSettings->mWindowStyle;
    _settingLabels[Setting::WindowSize]->setText(
        sf::String(utils::toString(_shownSize.x)) + " " + texts::ui("value.by") + " " +
        utils::toString(_shownSize.y));
    _settingLabels[Setting::WindowStyle]->setText(
        _shownStyle == State::WindowStyle::Fullscreen ? texts::ui("value.fullscreen") : texts::ui("value.window"));
    _settingLabels[Setting::MusicVolume]->setText(utils::toString(_currentSettings->mMusicVolume));
    _settingLabels[Setting::FontType]->setText(texts::ui("value.font"));
    _settingLabels[Setting::Language]->setText(
        _currentSettings->mLanguage == State::ActualLanguage::Russian ? texts::ui("value.russian") : texts::ui("value.english"));
    _settingLabels[Setting::DebugMode]->setText(
        _currentSettings->mDebugMode == State::DebugMode::DebugOn ? texts::ui("value.enabled") : texts::ui("value.disabled"));

    auto& player = *getContext().mPlayerInfo;

    const auto actionCount = static_cast<std::size_t>(PlayerInfo::Action::ActionCount);
    for (std::size_t i = 0; i < actionCount; ++i)
    {
        const sf::Keyboard::Key key = player.getAssignedKey(static_cast<PlayerInfo::Action>(i));
        _bindingLabels.at(i)->setText(texts::ui("key." + utils::toString(key)));
    }
}

void SettingsState::addButtonLabel(const PlayerInfo::Action action, const float y,
                                   const sf::String& text, const Context context)
{
    // Defines some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    const auto index = static_cast<std::size_t>(action);
    _bindingButtons.at(index) = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                              *context.mSounds);
    _bindingButtons.at(index)->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, y);
    _bindingButtons.at(index)->setText(text);
    _bindingButtons.at(index)->setToggle(true);

    _bindingLabels.at(index) = std::make_shared<GUI::Label>("", *context.mFonts);
    _bindingLabels.at(index)->setPosition(windowCenter.x - (windowSize.x / 2.f) + 320.f, y + 15.f);

    _guiContainer.pack(_bindingButtons.at(index));
    _guiContainer.pack(_bindingLabels.at(index));
}

void SettingsState::addButtonLabel(const Setting setting, const float y,
                                   const sf::String& text, const Context context)
{
    // Defines some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    _settingButtons.at(setting) = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                                *context.mSounds);
    _settingButtons.at(setting)->setPosition(windowCenter.x - (windowSize.x / 2.f) + 500.f, y);
    _settingButtons.at(setting)->setText(text);
    _settingButtons.at(setting)->setCallback([this, setting]()
    {
        _currentSettings->mPressedButton = setting;
        requestStackPush(States::ID::ChangingSettings);
    });

    _settingLabels.at(setting) = std::make_shared<GUI::Label>("", *context.mFonts);
    _settingLabels.at(setting)->setPosition(windowCenter.x - (windowSize.x / 2.f) + 720.f, y + 15.f);

    _guiContainer.pack(_settingButtons.at(setting));
    _guiContainer.pack(_settingLabels.at(setting));
}
