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
    _wholeTrackLoops.emplace(musicType, music->getLoopPoints());
    _musics.insertResource(musicType, std::move(music));
}

void AudioManager::setMusic(Music::ID musicType)
{
    for (const auto& [id, loop] : _wholeTrackLoops)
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

bool AudioManager::setMusicLoop(Music::ID musicType, sf::Time offset, sf::Time length)
{
    const auto whole = _wholeTrackLoops.find(musicType);
    if (whole == _wholeTrackLoops.end() || offset < sf::Time::Zero || length <= sf::Time::Zero ||
        offset >= whole->second.length || length > whole->second.length - offset)
    {
        return false;
    }

    auto& track = _musics.get(musicType);
    // SFML can round a shorter interval to zero or its start to the end of the file.
    if (length < sf::microseconds(1000000 / track.getSampleRate()))
    {
        return false;
    }
    track.setLoopPoints({offset, length});
    return true;
}

bool AudioManager::resetMusicLoop(Music::ID musicType)
{
    const auto whole = _wholeTrackLoops.find(musicType);
    if (whole == _wholeTrackLoops.end())
    {
        return false;
    }
    _musics.get(musicType).setLoopPoints(whole->second);
    return true;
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
    for (const auto& [id, loop] : _wholeTrackLoops)
    {
        stopMusic(id);
    }
}

std::vector<Music::ID> AudioManager::getPlayingMusicType() const
{
    std::vector<Music::ID> playing;
    for (const auto& [id, loop] : _wholeTrackLoops)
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
    return std::any_of(_wholeTrackLoops.begin(), _wholeTrackLoops.end(), [this](const auto& entry)
    {
        return _musics.get(entry.first).getStatus() == sf::SoundSource::Playing;
    });
}

void AudioManager::setMusicVolume(float volume)
{
    for (const auto& [id, loop] : _wholeTrackLoops)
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
    auto* selected = &_sounds.front();
    for (auto& voice : _sounds)
    {
        if (voice.sound.getStatus() == sf::SoundSource::Stopped)
        {
            selected = &voice;
            break;
        }
        if (voice.order < selected->order)
        {
            selected = &voice;
        }
    }
    selected->sound.setBuffer(buffers.get(sound));
    selected->sound.play();
    selected->order = ++_playOrder;
    return &selected->sound;
}

void AudioManager::stopSounds()
{
    for (auto& voice : _sounds)
    {
        voice.sound.stop();
    }
}

