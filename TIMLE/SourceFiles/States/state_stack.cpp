#include <cassert>
#include <SFML/Window/Event.hpp>

#include "States/state_stack.hpp"


StateStack::StateStack(const State::Context context)
: _context(context)
{
}

void StateStack::update(const sf::Time dt)
{
    // Iterate from top to bottom, stop as soon as update() returns false.
    for (auto itr = _stack.rbegin(); itr != _stack.rend(); ++itr)
    {
        if (!itr->state->update(dt))
        {
            break;
        }
    }

    applyPendingChanges();
}

void StateStack::draw()
{
    // Draw all active states from bottom to top.
    for (auto& entry : _stack)
    {
        entry.state->draw();
    }
}

void StateStack::handleEvent(const sf::Event& event)
{
    // A button acts on release. The press must belong to this screen, even after Resume.
    const auto screen = top();
    if (screen == States::ID::Pause || screen == States::ID::Dialog || screen == States::ID::Choosing ||
        screen == States::ID::Menu || screen == States::ID::Settings || screen == States::ID::ChangingSettings)
    {
        if (event.type == sf::Event::KeyPressed || event.type == sf::Event::KeyReleased)
        {
            const auto key = event.key.code;
            if (key < 0 || key >= sf::Keyboard::KeyCount)
            {
                return;
            }
            if (event.type == sf::Event::KeyReleased && !_pressedHere.test(key))
            {
                return;
            }
            _pressedHere.set(key, event.type == sf::Event::KeyPressed);
        }
    }

    // Iterate from top to bottom, stop as soon as handleEvent() returns false.
    for (auto itr = _stack.rbegin(); itr != _stack.rend(); ++itr)
    {
        if (!itr->state->handleEvent(event))
        {
            break;
        }
    }

    applyPendingChanges();
}

void StateStack::pushState(const States::ID stateID)
{
    _pendingList.emplace_back(Action::Push, stateID);
}

void StateStack::popState()
{
    _pendingList.emplace_back(Action::Pop);
}

void StateStack::clearStates()
{
    _pendingList.emplace_back(Action::Clear);
}

bool StateStack::isEmpty() const noexcept
{
    return _stack.empty();
}

State::unPtr StateStack::createState(const States::ID stateID)
{
    auto found = _factories.find(stateID);
    assert(found != _factories.end());

    return found->second();
}

void StateStack::applyPendingChanges()
{
    for (const auto& change : _pendingList)
    {
        _pressedHere.reset();
#ifdef TIMLE_DEVELOPER
        if (_changes)
        {
            const auto id = change.mAction == Action::Pop ? _stack.back().id : change.mStateID;
            _changes->emplace_back(change.mAction, id);
        }
#endif
        switch (change.mAction)
        {
            case Action::Push:
                _stack.push_back({change.mStateID, createState(change.mStateID)});
                break;

            case Action::Pop:
                _stack.pop_back();
                break;

            case Action::Clear:
                _stack.clear();
                break;
        }
    }

    _pendingList.clear();
}

StateStack::PendingChange::PendingChange(const Action action, const States::ID stateID)
: mAction(action)
, mStateID(stateID)
{
}

States::ID StateStack::top() const noexcept
{
    return _stack.empty() ? States::ID::None : _stack.back().id;
}
