#include "Interface/layout.hpp"
#include "Mechanics/texts.hpp"
#include "Interface/life_bar.hpp"


LifeBar::LifeBar(const Type::ID id, const TextureHolder& textures, const FontHolder& fonts,
                 const int hitpoints, const char* golemName)
: _max(hitpoints)
, _type(id)
, _bossName("", fonts.get(Fonts::ID::Main))
{
    if (id == Type::ID::ShadowBossBar)
    {
        _bossName.setString(texts::ui("boss.shadow"));
        _texture = textures.get(Textures::ID::BossBar);
        _sprite.setTexture(_texture);
        _spriteEmpty.setTexture(_texture);
        _sprite.setTextureRect(sf::IntRect(0, 0, 334, 24));
        _spriteEmpty.setTextureRect(sf::IntRect(0, 24, 334, 24));
    }
    else if (id == Type::ID::GolemDarkBossBar)
    {
        _bossName.setString(texts::ui(golemName));
        _texture = textures.get(Textures::ID::BossBar);
        _sprite.setTexture(_texture);
        _spriteEmpty.setTexture(_texture);
        _sprite.setTextureRect(sf::IntRect(0, 0, 334, 24));
        _spriteEmpty.setTextureRect(sf::IntRect(0, 24, 334, 24));
    }
    else
    {
        _texture = textures.get(Textures::ID::HealthBar);
        _textureEmpty = textures.get(Textures::ID::EmptyBar);
        _sprite.setTexture(_texture);
        _spriteEmpty.setTexture(_textureEmpty);
    }
}

void LifeBar::update(int points)
{
    if (points < 0)
    {
        points = 0;
    }
    if (points <= _max)
    {
        if ((_type == Type::ID::ShadowBossBar) || (_type == Type::ID::GolemDarkBossBar))
        {
            _sprite.setTextureRect(sf::IntRect(0, 0, static_cast<int>(334 * 
                                   (static_cast<float>(points) / static_cast<float>(_max))), 24));
        }
        else
        {
            _sprite.setTextureRect(sf::IntRect(0, 0, static_cast<int>(206 * 
                                   (static_cast<float>(points) / static_cast<float>(_max))), 28));
        }
    }
}

void LifeBar::draw(sf::RenderTarget& target)
{
    const auto world = target.getView();
    target.setView(GUI::uiView(target.getSize()));

    if (_type == Type::ID::ShadowBossBar || _type == Type::ID::GolemDarkBossBar)
    {
        _bossName.setPosition(GUI::logicalCenter.x - 100.f, GUI::logicalSize.y - 120.f);
        _sprite.setPosition(GUI::logicalCenter.x - 140.f, GUI::logicalSize.y - 80.f);
        target.draw(_bossName);
    }
    else
    {
        _sprite.setPosition(20.f, 40.f);
    }

    _spriteEmpty.setPosition(_sprite.getPosition());
    target.draw(_spriteEmpty);
    target.draw(_sprite);
    target.setView(world);
}
