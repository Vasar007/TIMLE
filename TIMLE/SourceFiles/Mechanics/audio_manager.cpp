#include <algorithm>
#include <memory>
#include <utility>

#include "Mechanics/audio_manager.hpp"
#include "Utils/utility.hpp"


namespace
{
    void changeLoop(sf::Music& track, sf::Music::TimeSpan& requested, sf::Music::TimeSpan span)
    {
        const auto current = track.getLoopPoints();
        if ((requested.offset == span.offset && requested.length == span.length) ||
            (current.offset == span.offset && current.length == span.length))
        {
            return;
        }

        // SFML 2 restarts the stream but can retain the previous playback clock.
        const bool playing = track.getStatus() == sf::SoundSource::Playing;
        if (playing)
        {
            track.stop();
        }
        track.setLoopPoints(span);
        requested = span;
        if (playing)
        {
            track.play();
        }
    }
}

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
    if (!music->openFromFile(utils::dataPath(path)))
    {
        return;
    }
    music->setLoop(true);
    const auto whole = music->getLoopPoints();
    _loops.emplace(musicType, Loop{whole, whole});
    _musics.insertResource(musicType, std::move(music));
}

void AudioManager::setMusic(Music::ID musicType)
{
    for (const auto& [id, loop] : _loops)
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
    const auto loop = _loops.find(musicType);
    if (loop == _loops.end() || offset < sf::Time::Zero || length <= sf::Time::Zero ||
        offset >= loop->second.whole.length || length > loop->second.whole.length - offset)
    {
        return false;
    }

    auto& track = _musics.get(musicType);
    // SFML can round a shorter interval to zero or its start to the end of the file.
    if (length < sf::microseconds(1000000 / track.getSampleRate()))
    {
        return false;
    }
    changeLoop(track, loop->second.requested, {offset, length});
    return true;
}

bool AudioManager::resetMusicLoop(Music::ID musicType)
{
    const auto loop = _loops.find(musicType);
    if (loop == _loops.end())
    {
        return false;
    }
    changeLoop(_musics.get(musicType), loop->second.requested, loop->second.whole);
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
    for (const auto& [id, loop] : _loops)
    {
        stopMusic(id);
    }
}

std::vector<Music::ID> AudioManager::getPlayingMusicType() const
{
    std::vector<Music::ID> playing;
    for (const auto& [id, loop] : _loops)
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
    return std::any_of(_loops.begin(), _loops.end(), [this](const auto& entry)
    {
        return _musics.get(entry.first).getStatus() == sf::SoundSource::Playing;
    });
}

void AudioManager::setMusicVolume(float volume)
{
    for (const auto& [id, loop] : _loops)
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

