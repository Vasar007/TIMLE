#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Interface/button.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Mechanics/texts.hpp"
#include "Utils/utility.hpp"

#include "States/menu_state.hpp"


MenuState::MenuState(StateStack& stack, Context context)
: State(stack, context)
{
    // Define some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    if (getContext().mAudio->isPlaying())
    {
        getContext().mAudio->stopAllMusics();
    }
    getContext().mAudio->setMusic(Music::ID::MainMenuTheme);
    
    _backgroundSprite.setTexture(context.mTextures->get(Textures::ID::TitleScreen));

    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    // Create the buttons for main menu.
    auto playButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                    *context.mSounds);
    playButton->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                            windowCenter.y - (windowSize.y / 2.f) + 300.f);
    playButton->setText(texts::ui("menu.play"));
    playButton->setCallback([this] ()
    {
        if (getContext().mAudio->isPlaying())
        {
            getContext().mAudio->stopAllMusics();
        }
        requestStackPop();
        requestStackPush(States::ID::Loading);
    });

    auto settingsButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                        *context.mSounds);
    settingsButton->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                                windowCenter.y - (windowSize.y / 2.f) + 350.f);
    settingsButton->setText(texts::ui("menu.settings"));
    settingsButton->setCallback([this] ()
    {
        requestStackPush(States::ID::Settings);
    });

    auto titreButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                     *context.mSounds);
    titreButton->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                             windowCenter.y - (windowSize.y / 2.f) + 400.f);
    titreButton->setText(texts::ui("menu.credits"));
    titreButton->setCallback([this]()
    {
        requestStackPop();
        requestStackPush(States::ID::Titre);
    });

    auto exitButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                    *context.mSounds);
    exitButton->setPosition(windowCenter.x - (windowSize.x / 2.f) + 100.f, 
                            windowCenter.y - (windowSize.y / 2.f) + 450.f);
    exitButton->setText(texts::ui("menu.exit"));
    exitButton->setCallback([this] ()
    {
        requestStackPop();
    });

    _guiContainer.pack(playButton);
    _guiContainer.pack(settingsButton);
    _guiContainer.pack(titreButton);
    _guiContainer.pack(exitButton);
}

void MenuState::draw()
{
    auto& window = *getContext().mWindow;

    GUI::drawBackground(window, _backgroundSprite);
    window.draw(_guiContainer);
}

bool MenuState::update(const sf::Time) noexcept
{
    return true;
}

bool MenuState::handleEvent(const sf::Event& event)
{
    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Return)
    {
        _sound.play();
    }
    
    _guiContainer.handleEvent(event, *getContext().mWindow);
    return false;
}
