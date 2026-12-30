#pragma once

#include <array>
#include <cstdint>
#include <iostream>
#include <map>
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
        MusicHolder _musics;
        struct Loop
        {
            // SFML rounds the duration to a float and the loop points to samples.
            sf::Music::TimeSpan whole;
            sf::Music::TimeSpan requested;
        };
        std::map<Music::ID, Loop> _loops;

        struct Voice
        {
            sf::Sound sound;
            std::uint64_t order = 0;
        };
        std::array<Voice, 7> _sounds;
        std::uint64_t _playOrder = 0;

        void loadMusic(Music::ID musicType, const std::string& path);

    public:
        AudioManager();

        // Select one theme without restarting it if it already plays.
        void setMusic(Music::ID musicType);
        // Keep other tracks playing. The manager owns the track. A missing track returns nullptr.
        const sf::Music* playMusic(Music::ID musicType);
        // Changing or resetting a playing loop restarts its track from the beginning.
        // After the intro, repeat the interval at offset for length, rounded to samples.
        // The interval must fit in the track and span at least one sample frame.
        // A missing track or an invalid interval leaves the loop unchanged and returns false.
        bool setMusicLoop(Music::ID musicType, sf::Time offset, sf::Time length);
        // Restore the whole track. Return false if the track is missing.
        bool resetMusicLoop(Music::ID musicType);
        void stopMusic(Music::ID musicType);
        void stopAllMusics();
        std::vector<Music::ID> getPlayingMusicType() const;
        bool isPlaying() const;
        void setMusicVolume(float volume);

        // The manager owns the voices. The buffers must outlive it.
        // Use a free voice or restart the oldest one. A missing buffer returns nullptr.
        const sf::Sound* playSound(const SoundBufferHolder& buffers, Sounds::ID sound);
        void stopSounds();
};
