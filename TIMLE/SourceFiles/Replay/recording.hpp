#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "Mechanics/game_input.hpp"


class PlayerInfo;
class StateStack;

namespace replay
{
    class Recording
    {
        public:
            Recording(const std::filesystem::path& output, std::uint32_t seed,
                      sf::Int64 step, const std::string& scene, const std::string& mapIds);
            void writeInput(const GameInput& input, bool live);
            std::string writeState(std::uint64_t tick, const PlayerInfo& player,
                                   StateStack& states, const GameInput& input, bool live);
            void finish(std::uint64_t ticks);

        private:
            std::ofstream _meta;
            std::ofstream _input;
            std::ofstream _trace;
    };
}
