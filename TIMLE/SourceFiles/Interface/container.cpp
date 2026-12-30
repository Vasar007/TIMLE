#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include "Interface/container.hpp"
#include "Interface/layout.hpp"


namespace GUI
{

Container::Container()
: _selectedChild(-1)
{
}

void Container::pack(const Component::ShPtr& component)
{
    _children.push_back(component);

    if (!hasSelection() && component->isSelectable())
    {
        selectChild(_children.size() - 1);
    }
}

bool Container::isSelectable() const
{
    return false;
}

void Container::handleEvent(const sf::Event& event, const sf::RenderTarget& target)
{
    const bool move = event.type == sf::Event::MouseMoved;
    const bool button = event.type == sf::Event::MouseButtonPressed ||
                        event.type == sf::Event::MouseButtonReleased;
    if (!move && !(button && event.mouseButton.button == sf::Mouse::Left))
    {
        handleEvent(event);
        return;
    }

    const sf::Vector2i pixel = move ? sf::Vector2i(event.mouseMove.x, event.mouseMove.y)
                                    : sf::Vector2i(event.mouseButton.x, event.mouseButton.y);
    const auto point = uiPoint(target, pixel);
    int hit = -1;
    if (point)
    {
        const auto local = getInverseTransform().transformPoint(*point);
        for (std::size_t i = 0; i < _children.size(); ++i)
        {
            if (_children[i]->isSelectable() && _children[i]->contains(local))
            {
                hit = static_cast<int>(i);
                break;
            }
        }
    }

    if (hit >= 0 && hit != _selectedChild)
    {
        selectChild(hit);
    }
    if (event.type == sf::Event::MouseButtonPressed)
    {
        _pressedChild = hit;
    }
    else if (event.type == sf::Event::MouseButtonReleased)
    {
        const bool activate = hit >= 0 && hit == _pressedChild;
        _pressedChild = -1;
        if (activate)
        {
            _children[hit]->activate();
        }
    }
}

void Container::handleEvent(const sf::Event& event)
{
    if (event.type == sf::Event::LostFocus || event.type == sf::Event::Resized ||
        event.type == sf::Event::MouseLeft || event.type == sf::Event::KeyPressed ||
        event.type == sf::Event::KeyReleased)
    {
        _pressedChild = -1;
    }

    // If we have selected a child then give it events.
    if (hasSelection() && _children[_selectedChild]->isActive())
    {
        _children[_selectedChild]->handleEvent(event);
    }
    else if (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::Return)
    {
        _returnChild = _selectedChild;
    }
    else if (event.type == sf::Event::KeyReleased)
    {
        if (event.key.code == sf::Keyboard::W || event.key.code == sf::Keyboard::Up)
        {
            selectPrevious();
        }
        else if (event.key.code == sf::Keyboard::S || event.key.code == sf::Keyboard::Down)
        {
            selectNext();
        }
        else if (event.key.code == sf::Keyboard::Return)
        {
            const bool sameButton = !_returnChild || *_returnChild == _selectedChild;
            _returnChild.reset();
            if (hasSelection() && sameButton)
            {
                _children[_selectedChild]->activate();
            }
        }
    }
}

void Container::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    states.transform *= getTransform();

    for (const auto& child : _children)
    {
        target.draw(*child, states);
    }
}

bool Container::hasSelection() const
{
    return _selectedChild >= 0;
}

void Container::selectChild(const std::size_t index)
{
    if (_children[index]->isSelectable())
    {
        if (hasSelection())
        {
            _children[_selectedChild]->deselect();
        }

        _children[index]->select();
        _selectedChild = static_cast<int>(index);
    }
}

void Container::selectNext()
{
    if (!hasSelection())
    {
        return;
    }

    // Search next component that is selectable, wrap around if necessary.
    std::size_t next = _selectedChild;
    do
    {
        next = (next + 1) % _children.size();
    }
    while (!_children[next]->isSelectable());

    // Select that component.
    selectChild(next);
}

void Container::selectPrevious()
{
    if (!hasSelection())
    {
        return;
    }

    // Search previous component that is selectable, wrap around if necessary.
    std::size_t prev = _selectedChild;
    do
    {
        prev = (prev + _children.size() - 1) % _children.size();
    }
    while (!_children[prev]->isSelectable());

    // Select that component.
    selectChild(prev);
}

}
