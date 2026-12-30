#include "Replay/console.hpp"

#include <utility>

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Text.hpp>

#include "Interface/layout.hpp"


namespace replay
{
    using Key = sf::Keyboard;

    bool Console::consume(const sf::Event& event)
    {
        if (event.type == sf::Event::LostFocus || event.type == sf::Event::GainedFocus)
        {
            _toggleDown = false;
            _toggleTextPending = false;
            return false;
        }
        if (event.type == sf::Event::Closed || event.type == sf::Event::Resized)
        {
            return false;
        }
        if (event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased)
        {
            const bool pressed = event.type == sf::Event::KeyPressed;
            if (event.key.scancode == Key::Scan::Grave ||
                (event.key.scancode == Key::Scan::Unknown && event.key.code == Key::Grave))
            {
                if (pressed && !_toggleDown)
                {
                    if (recording)
                    {
                        _locked = true;
                    }
                    else if (_open)
                    {
                        close();
                    }
                    else
                    {
                        _open = true;
                        reply(L"help   Список команд      status   Состояние игры");
                    }
                }
                _toggleDown = pressed;
                _toggleTextPending = pressed;
                return true;
            }
            if (_open && pressed)
            {
                _toggleTextPending = false;
                edit(event.key.code);
                return true;
            }
        }
        if (event.type == sf::Event::TextEntered)
        {
            const auto c = event.text.unicode;
            if (_toggleTextPending)
            {
                _toggleTextPending = false;
                return true;
            }
            if (_open && c >= 32 && c != 127 && c <= 0xffff)
            {
                _line.insert(_cursor++, 1, static_cast<wchar_t>(c));
            }
        }
        return frozen();
    }

    void Console::clearLine()
    {
        _line.clear();
        _cursor = 0;
        _index = _history.size();
    }

    void Console::close()
    {
        _open = false;
        clearLine();
    }

    void Console::edit(Key::Key key)
    {
        switch (key)
        {
            case Key::Escape:
                close();
                break;
            case Key::Enter:
                if (_line.find_first_not_of(L' ') != std::wstring::npos)
                {
                    const auto bytes = sf::String(_line).toUtf8();
                    _submitted.emplace(bytes.begin(), bytes.end());
                    _history.push_back(_line);
                }
                clearLine();
                break;
            case Key::Up:
                if (_index)
                {
                    if (_index == _history.size())
                    {
                        _draft = _line;
                    }
                    _line = _history[--_index];
                    _cursor = _line.size();
                }
                break;
            case Key::Down:
                if (_index < _history.size())
                {
                    ++_index;
                    _line = _index == _history.size() ? _draft : _history[_index];
                    _cursor = _line.size();
                }
                break;
            case Key::Left:
                if (_cursor) --_cursor;
                break;
            case Key::Right:
                if (_cursor < _line.size()) ++_cursor;
                break;
            case Key::Home:
                _cursor = 0;
                break;
            case Key::End:
                _cursor = _line.size();
                break;
            case Key::Backspace:
                if (_cursor) _line.erase(--_cursor, 1);
                break;
            case Key::Delete:
                clearLine();
                break;
            default:
                break;
        }
    }

    std::optional<std::string> Console::submitted()
    {
        return std::exchange(_submitted, std::nullopt);
    }

    void Console::reply(std::wstring text, bool error)
    {
        _reply = std::move(text);
        _error = error;
    }

    void Console::draw(sf::RenderTarget& target, const sf::Font& font, bool assisted) const
    {
        if (!_open && !paused && !_locked && !assisted)
        {
            return;
        }

        const sf::Color gold(255, 213, 122);
        const sf::Color paper(245, 242, 231);
        const sf::Color ink(17, 22, 32, 246);
        sf::Text text(L"", font, 21);
        const auto label = [&](const std::wstring& value, float x, float y, sf::Color color)
        {
            text.setString(value);
            text.setFillColor(color);
            text.setPosition(x, y);
            const float width = text.getLocalBounds().width;
            const float available = GUI::logicalSize.x - x - 24.f;
            text.setScale(width > available ? available / width : 1.f, 1.f);
            target.draw(text);
        };

        std::wstring mode = assisted ? L"Вне зачёта кампании" : L"";
        if (recording)
        {
            mode += L"   Запись   F10 завершить";
            if (_locked) mode += L"   Консоль недоступна";
        }
        else if (paused)
        {
            mode += L"   Пауза   Ё затем resume";
        }
        const float height = _open ? 288.f : 43.f;
        const float top = GUI::logicalSize.y - height;
        sf::RectangleShape panel({GUI::logicalSize.x, height});
        panel.setPosition(0, top);
        panel.setFillColor(ink);
        target.draw(panel);
        if (!_open)
        {
            label(mode, 24, top + 6, gold);
            return;
        }
        label(L"Консоль   •   Игра остановлена     " + mode, 24, top + 12, gold);
        label(_reply, 24, top + 55, _error ? sf::Color(255, 156, 140) : paper);
        panel.setSize({GUI::logicalSize.x - 32.f, 42});
        panel.setPosition(16, top + 194);
        panel.setFillColor({39, 49, 64});
        target.draw(panel);
        label(L"> " + _line, 26, top + 199, paper);
        sf::RectangleShape caret({2, 26});
        caret.setPosition(text.findCharacterPos(_cursor + 2).x, top + 202);
        caret.setFillColor(gold);
        target.draw(caret);
        label(L"Enter   Выполнить       Вверх / вниз   История       Delete   Очистить       Esc   Закрыть",
              24, top + 245, {180, 193, 212});
    }
}
