#pragma once

#include <bitset>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include <SFML/System/NonCopyable.hpp>
#include <SFML/System/Time.hpp>
#include <SFML/Window/Keyboard.hpp>

#include "States/state.hpp"
#include "States/state_identifiers.hpp"


namespace sf
{
    class Event;
    class RenderWindow;
}

#ifdef TIMLE_DEVELOPER
class GameState;
#endif

class StateStack : private sf::NonCopyable
{
    private:
        enum class Action
        {
            Push,
            Pop,
            Clear,
        };

        struct PendingChange
        {
            explicit   PendingChange(Action action, States::ID stateID = States::ID::None);
    
            Action     mAction;
            States::ID mStateID;
        };
    
    
    private:
        struct Entry
        {
            States::ID id;
            State::unPtr state;
        };

        std::vector<Entry>                                  _stack;
        std::bitset<sf::Keyboard::KeyCount>                 _pressedHere;
        std::vector<PendingChange>                          _pendingList;
#ifdef TIMLE_DEVELOPER
        std::optional<std::vector<PendingChange>>           _changes;
#endif
    
        State::Context                                      _context;
        std::map<States::ID, std::function<State::unPtr()>> _factories;


    private:
        State::unPtr createState(const States::ID stateID);
        void         applyPendingChanges();


    public:        
        explicit     StateStack(const State::Context context);
        virtual      ~StateStack() = default;

                     StateStack(const StateStack& other) = delete;

                     StateStack(StateStack&& other) = delete;

        StateStack&  operator=(const StateStack& other) = delete;

        StateStack&  operator=(StateStack&& other) = delete;

        template <class T>
        void         registerState(const States::ID stateID);

        virtual void update(const sf::Time dt);
        void         draw();
        void         handleEvent(const sf::Event& event);

        void         pushState(const States::ID stateID);
        void         popState();
        void         clearStates();

        bool         isEmpty() const noexcept;
        States::ID   top() const noexcept;
#ifdef TIMLE_DEVELOPER
        void         startTrace() { _changes.emplace(); }
        void         resetForScene();
        GameState*   game() const;
        void         writeTrace(std::ostream& out);
#endif
};


template <class T >
void StateStack::registerState(const States::ID stateID)
{
    _factories[stateID] = [this] ()
    {
        return State::unPtr(std::make_unique<T>(*this, _context));
    };
}
