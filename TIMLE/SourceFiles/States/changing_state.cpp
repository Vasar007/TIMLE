#include <algorithm>
#include <vector>

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include "Interface/button.hpp"
#include "Interface/layout.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Utils/utility.hpp"

#include "States/changing_state.hpp"


ChanginState::ChanginState(StateStack& stack, Context context)
: State(stack, context)
, _textNumber(0)
, _playerInfo(*context.mPlayerInfo)
, _currentSettings(context.mCurrentSettings)
{
    // Define some variables for convenience.
    const auto& windowSize = GUI::logicalSize;
    const auto& windowCenter = GUI::logicalCenter;

    _sound.setBuffer(context.mSounds->get(Sounds::ID::ButtonCLick));

    _text.setFont(context.mFonts->get(Fonts::ID::Main));
    _text.setCharacterSize(24);
    _text.setFillColor(sf::Color::White);

    // Create a GUI with dependencies from pressed button.
    switch(_currentSettings->mPressedButton)
    {
        // Pressed button "Change Window Size".
        case 0:
        {
            addText(L"Выберите размер окна:");

            const auto desktop = sf::VideoMode::getDesktopMode();
            const auto& modes = sf::VideoMode::getFullscreenModes();
            std::vector<sf::Vector2u> sizes = {
                {3840, 2160}, {2560, 1440}, {1920, 1080}, {1600, 900},
                {1366, 768}, {1280, 1024}, {1280, 720}, {1024, 768}
            };

            const sf::Vector2u native(desktop.width, desktop.height);
            if (native.x && native.y && std::find(sizes.begin(), sizes.end(), native) == sizes.end())
            {
                sizes.insert(sizes.begin(), native);
            }

            float y = 150.f;
            for (const auto size : sizes)
            {
                if (_currentSettings->mWindowStyle == State::WindowStyle::Fullscreen)
                {
                    if (std::none_of(modes.begin(), modes.end(), [size](const sf::VideoMode& mode)
                    {
                        return mode.width == size.x && mode.height == size.y;
                    }))
                    {
                        continue;
                    }
                }
                else if (size.x > desktop.width || size.y > desktop.height)
                {
                    continue;
                }

                auto button = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                            *context.mSounds);
                button->setPosition(windowCenter.x - 100.f, y);
                button->setText(utils::toString(size.x) + " x " + utils::toString(size.y));
                button->setCallback([this, size]()
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mSizeSelected = true;
                    _currentSettings->mWindowSize = size;
                    requestStackPop();
                });
                _guiContainer.pack(button);
                y += 50.f;
            }
            break;
        }
        // Pressed button "Change Window Style".
        case 1:
        {
            addText(L"Выберите режим окна:");

            auto selectButton1 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                               *context.mSounds);
            selectButton1->setPosition(windowCenter.x - 100.f, 
                                       windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 1.f);
            selectButton1->setText(L"На полный экран");
            selectButton1->setCallback([this]()
            {
                if (_currentSettings->mWindowStyle != State::WindowStyle::Fullscreen)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mWindowStyle = State::WindowStyle::Fullscreen;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton1);

            auto selectButton2 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures, 
                                                               *context.mSounds);
            selectButton2->setPosition(windowCenter.x - 100.f, 
                                       windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 2.f);
            selectButton2->setText(L"Оконный");
            selectButton2->setCallback([this]()
            {
                if (_currentSettings->mWindowStyle != State::WindowStyle::Default)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mWindowStyle = State::WindowStyle::Default;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton2);
            break;
        }
        // Pressed button "Change Music Volume".
        case 2:
        {
            addText(L"Выберите громкость музыки:");

            auto selectButton100 = std::make_shared<GUI::Button>(*context.mFonts, 
                                                                 *context.mTextures, 
                                                                 *context.mSounds);
            selectButton100->setPosition(windowCenter.x - 100.f, 
                                         windowCenter.y - (windowSize.y / 2.f) + 100.f +
                                            50.f * 1.f);
            selectButton100->setText("100");
            selectButton100->setCallback([this]()
            {
                if (_currentSettings->mMusicVolume != 100.f)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mMusicVolume = 100.f;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton100);

            auto selectButton75 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                                *context.mSounds);
            selectButton75->setPosition(windowCenter.x - 100.f, 
                                        windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 2.f);
            selectButton75->setText("75");
            selectButton75->setCallback([this]()
            {
                if (_currentSettings->mMusicVolume != 75.f)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mMusicVolume = 75.f;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton75);

            auto selectButton50 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                                *context.mSounds);
            selectButton50->setPosition(windowCenter.x - 100.f, 
                                        windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 3.f);
            selectButton50->setText("50");
            selectButton50->setCallback([this]()
            {
                if (_currentSettings->mMusicVolume != 50.f)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mMusicVolume = 50.f;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton50);

            auto selectButton25 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                                *context.mSounds);
            selectButton25->setPosition(windowCenter.x - 100.f, 
                                        windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 4.f);
            selectButton25->setText("25");
            selectButton25->setCallback([this]()
            {
                if (_currentSettings->mMusicVolume != 25.f)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mMusicVolume = 25.f;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton25);

            auto selectButton0 = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                               *context.mSounds);
            selectButton0->setPosition(windowCenter.x - 100.f, 
                                       windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 5.f);
            selectButton0->setText("0");
            selectButton0->setCallback([this]()
            {
                if (_currentSettings->mMusicVolume != 0.f)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mMusicVolume = 0.f;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton0);
            break;
        }
        // Pressed button "Change Font Type".
        case 3:
        {
            addText(L"Выберите шрифт:");

            auto selectButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                              *context.mSounds);
            selectButton->setPosition(windowCenter.x - 100.f, 
                                      windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 1.f);
            selectButton->setText("Noto Serif");
            selectButton->setCallback([this]()
            {
                if (_currentSettings->mFontType != Fonts::ID::Main)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mFontType = Fonts::ID::Main;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton);
            break;
        }
        // Pressed button "Change Language".
        case 4:
        {
            addText(L"Выберите язык:");

            auto selectButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                              *context.mSounds);
            selectButton->setPosition(windowCenter.x - 100.f, 
                                      windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 1.f);
            selectButton->setText("Russian");
            selectButton->setCallback([this]()
            {
                if (_currentSettings->mLanguage != State::ActualLanguage::Russian)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mLanguage = State::ActualLanguage::Russian;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButton);
            break;
        }
        // Pressed button "Change Debug mode".
        case 5:
        {
            addText(L"Выберите режим работы:");

            auto selectButtonOn = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                              *context.mSounds);
            selectButtonOn->setPosition(windowCenter.x - 100.f,
                                      windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 1.f);
            selectButtonOn->setText(L"Включить");
            selectButtonOn->setCallback([this]()
            {
                if (_currentSettings->mDebugMode != State::DebugMode::DebugOn)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mDebugMode = State::DebugMode::DebugOn;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButtonOn);

            auto selectButtonOff = std::make_shared<GUI::Button>(*context.mFonts, 
                                                                 *context.mTextures, 
                                                                 *context.mSounds);
            selectButtonOff->setPosition(windowCenter.x - 100.f,
                                        windowCenter.y - (windowSize.y / 2.f) + 100.f + 50.f * 2.f);
            selectButtonOff->setText(L"Выключить");
            selectButtonOff->setCallback([this]()
            {
                if (_currentSettings->mDebugMode != State::DebugMode::DebugOff)
                {
                    _currentSettings->mHasAnyChanges = true;
                    _currentSettings->mDebugMode = State::DebugMode::DebugOff;
                }
                requestStackPop();
            });
            _guiContainer.pack(selectButtonOff);
            break;
        }
        // Pressed unknown button.
        default:
            addText("Invalid changing type. Unknown button.");
            break;
    }

    // Creates return button.
    auto backButton = std::make_shared<GUI::Button>(*context.mFonts, *context.mTextures,
                                                    *context.mSounds);
    backButton->setPosition(windowCenter.x - 100.f, windowCenter.y + (windowSize.y / 2.f) - 100.f);
    backButton->setText(L"Вернуться в меню");
    backButton->setCallback(std::bind(&ChanginState::requestStackPop, this));

    _guiContainer.pack(backButton);

    setText(_textNumber);
}

void ChanginState::addText(const sf::String& text)
{
    _dialogText.push_back(text);
}

void ChanginState::setText(const std::size_t number)
{
    auto& text = _dialogText[number];
    /*
     for (std::size_t i = 0; i < text.getSize(); ++i)
    {
        if (i % static_cast<int>(getContext().mWindow.getView().getSize().x /
                (mText.getCharacterSize() - 5.f)) == 0 && i > 0)
            text.insert(i, "\n");
    }
    */
    _text.setString(text);
}

void ChanginState::draw()
{
    auto& window = *getContext().mWindow;
    window.setView(GUI::uiView(window.getSize()));

    const auto& center = window.getView().getCenter();
    const auto& size = window.getView().getSize();

    _text.setPosition(center.x - 150.f, center.y - (size.y / 2.f) + 100.f);

    sf::RectangleShape backgroundShape(window.getView().getSize());
    backgroundShape.setFillColor(sf::Color(0, 0, 0, 150));

    window.draw(backgroundShape);

    window.draw(_text);
    window.draw(_guiContainer);
}

bool ChanginState::update(const sf::Time) noexcept
{
    return false;
}

bool ChanginState::handleEvent(const sf::Event& event)
{
    if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Return)
    {
        _sound.play();
    }

    _guiContainer.handleEvent(event, *getContext().mWindow);
    return false;
}
