#pragma once

#include <array>
#include <iostream>
#include <string>
#include <vector>

#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

#include "Mechanics/resource_holder.hpp"
#include "Mechanics/resource_identifiers.hpp"


class AudioManager
{
    private:
        MusicHolder            _musics;
        std::vector<Music::ID> _availableMusicID;

        // A shot lasts 1.88 seconds. Allow three player shots and two per archer type.
        std::array<sf::Sound, 7> _sounds;

        void loadMusic(Music::ID musicType, const std::string& path);

    public:
        AudioManager();

        // Scene changes select one theme. playMusic keeps the other tracks playing.
        void setMusic(Music::ID musicType);
        // The manager owns the track. A missing track returns nullptr.
        const sf::Music* playMusic(Music::ID musicType);
        void stopMusic(Music::ID musicType);
        void stopAllMusics();
        std::vector<Music::ID> getPlayingMusicType() const;
        bool isPlaying() const;
        void setMusicVolume(float volume);

        // A stopped voice can be reused. The buffers must outlive the manager.
        // A missing buffer or a full set of voices returns nullptr.
        const sf::Sound* playSound(const SoundBufferHolder& buffers, Sounds::ID sound);
        void stopSounds();
};
