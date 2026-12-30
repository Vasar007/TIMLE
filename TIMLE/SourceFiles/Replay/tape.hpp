#pragma once

#include <cstdint>
#include <iosfwd>

#include "Mechanics/game_input.hpp"


namespace replay
{
    class Tape
    {
        public:
            explicit Tape(std::istream& source);
            std::uint32_t seed() const noexcept;
            bool next(GameInput& input);

        private:
            std::istream& _source;
            std::uint32_t _seed;
            bool _script;
            std::uint32_t _remaining = 0;
            GameInput _current;
    };

    void writeHeader(std::ostream& out, std::uint32_t seed);
    void writeFrame(std::ostream& out, const GameInput& input);
}
