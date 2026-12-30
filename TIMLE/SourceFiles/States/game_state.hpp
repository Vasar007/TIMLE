#pragma once

#include "Player/player_info.hpp"
#include "Mechanics/world.hpp"
#include "States/state.hpp"


class GameState final : public State
{
    private:
        World       _world;
        PlayerInfo& _playerInfo;
#ifdef TIMLE_DEVELOPER
        const char* _checkpointAtEnd = nullptr;
#endif


    public:
             GameState(StateStack& stack, const Context context);

#ifdef TIMLE_DEVELOPER
        void writeTrace(std::ostream& out) const override;
        const char* checkpoint() const;
        void teleport(const replay::Scene& point) { _world.teleport(point); }
#endif
        void draw() override;
        bool update(const sf::Time dt) override;
        bool handleEvent(const sf::Event& event) override;
};
