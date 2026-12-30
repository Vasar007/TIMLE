#pragma once

#include <optional>
#include <string>
#include <vector>

#include <SFML/Window/Event.hpp>


namespace sf
{
    class Font;
    class RenderTarget;
}

namespace replay
{
    class Console
    {
        public:
            bool paused = false;
            bool recording = false;

            bool consume(const sf::Event& event);
            bool frozen() const { return _open || paused; }
            void close();
            std::optional<std::string> submitted();
            void reply(std::wstring text, bool error = false);
            void draw(sf::RenderTarget& target, const sf::Font& font, bool assisted) const;

        private:
            void edit(sf::Keyboard::Key key);
            void clearLine();

            bool _open = false;
            bool _toggleDown = false;
            bool _toggleTextPending = false;
            bool _locked = false;
            bool _error = false;
            std::wstring _reply;
            std::wstring _line;
            std::size_t _cursor = 0;
            std::vector<std::wstring> _history;
            std::size_t _index = 0;
            std::wstring _draft;
            std::optional<std::string> _submitted;
    };
}
