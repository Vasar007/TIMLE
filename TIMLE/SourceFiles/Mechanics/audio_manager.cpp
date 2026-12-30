#include <algorithm>
#include <memory>
#include <utility>

#include "Mechanics/audio_manager.hpp"


AudioManager::AudioManager()
{
    loadMusic(Music::ID::MainMenuTheme,      "Media/Sounds/MainMenuTheme.ogg");
    loadMusic(Music::ID::FirstMainMusic,     "Media/Sounds/FirstMainMusic.ogg");
    loadMusic(Music::ID::FirstBossMusic,     "Media/Sounds/FirstBossMusic.ogg");
    loadMusic(Music::ID::FirstMiniBossMusic, "Media/Sounds/FirstMiniBossMusic.ogg");
}

void AudioManager::loadMusic(Music::ID musicType, const std::string& path)
{
    auto music = std::make_unique<sf::Music>();
    if (!music->openFromFile(path))
    {
        return;
    }
    music->setLoop(true);
    _musics.insertResource(musicType, std::move(music));
    _availableMusicID.push_back(musicType);
}

void AudioManager::setMusic(Music::ID musicType)
{
    for (const auto id : _availableMusicID)
    {
        if (id != musicType)
        {
            stopMusic(id);
        }
    }
    playMusic(musicType);
}

const sf::Music* AudioManager::playMusic(Music::ID musicType)
{
    if (!_musics.contains(musicType))
    {
        return nullptr;
    }
    auto& track = _musics.get(musicType);
    if (track.getStatus() != sf::SoundSource::Playing)
    {
        track.play();
    }
    return &track;
}

void AudioManager::stopMusic(Music::ID musicType)
{
    if (_musics.contains(musicType))
    {
        auto& track = _musics.get(musicType);
        if (track.getStatus() != sf::SoundSource::Stopped)
        {
            track.stop();
        }
    }
}

void AudioManager::stopAllMusics()
{
    for (const auto id : _availableMusicID)
    {
        stopMusic(id);
    }
}

std::vector<Music::ID> AudioManager::getPlayingMusicType() const
{
    std::vector<Music::ID> playing;
    for (const auto id : _availableMusicID)
    {
        if (_musics.get(id).getStatus() == sf::SoundSource::Playing)
        {
            playing.push_back(id);
        }
    }
    return playing;
}

bool AudioManager::isPlaying() const
{
    return std::any_of(_availableMusicID.begin(), _availableMusicID.end(), [this](Music::ID id)
    {
        return _musics.get(id).getStatus() == sf::SoundSource::Playing;
    });
}

void AudioManager::setMusicVolume(float volume)
{
    for (const auto id : _availableMusicID)
    {
        _musics.get(id).setVolume(volume);
    }
}

const sf::Sound* AudioManager::playSound(const SoundBufferHolder& buffers, Sounds::ID sound)
{
    if (!buffers.contains(sound))
    {
        return nullptr;
    }
    for (auto& voice : _sounds)
    {
        if (voice.getStatus() == sf::SoundSource::Stopped)
        {
            voice.setBuffer(buffers.get(sound));
            voice.play();
            return &voice;
        }
    }
    return nullptr;
}

void AudioManager::stopSounds()
{
    for (auto& voice : _sounds)
    {
        voice.stop();
    }
}

