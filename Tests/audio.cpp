#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "Mechanics/audio_manager.hpp"


TEST_CASE("Two music tracks loop at the selected volume and stop independently", "[audio][media]")
{
    AudioManager audio;
    audio.setMusicVolume(25.f);
    const auto* main = audio.playMusic(Music::ID::FirstMainMusic);
    const auto* boss = audio.playMusic(Music::ID::FirstBossMusic);
    REQUIRE(main);
    REQUIRE(boss);
    CHECK(main->getLoop());
    CHECK(boss->getLoop());
    CHECK(main->getVolume() == 25.f);
    CHECK(boss->getVolume() == 25.f);

    audio.setMusicVolume(50.f);
    CHECK(main->getVolume() == 50.f);
    CHECK(boss->getVolume() == 50.f);
    CHECK(main->getStatus() == sf::SoundSource::Playing);
    CHECK(boss->getStatus() == sf::SoundSource::Playing);
    CHECK(audio.getPlayingMusicType().size() == 2);

    audio.stopMusic(Music::ID::FirstBossMusic);
    CHECK(boss->getStatus() == sf::SoundSource::Stopped);
    CHECK(main->getStatus() == sf::SoundSource::Playing);
    CHECK(audio.isPlaying());
    REQUIRE(audio.playMusic(Music::ID::FirstBossMusic));
    CHECK(boss->getStatus() == sf::SoundSource::Playing);

    audio.setMusic(Music::ID::FirstMainMusic);
    CHECK(boss->getStatus() == sf::SoundSource::Stopped);
    CHECK(main->getStatus() == sf::SoundSource::Playing);
    CHECK(audio.getPlayingMusicType() == std::vector{Music::ID::FirstMainMusic});

    REQUIRE(audio.playMusic(Music::ID::FirstBossMusic));
    audio.stopAllMusics();
    CHECK(main->getStatus() == sf::SoundSource::Stopped);
    CHECK(boss->getStatus() == sf::SoundSource::Stopped);
    CHECK(audio.getPlayingMusicType().empty());
}

TEST_CASE("Returning to the menu and starting a new game replace all music", "[audio][media]")
{
    AudioManager audio;
    const auto* menu = audio.playMusic(Music::ID::MainMenuTheme);
    REQUIRE(menu);
    audio.stopAllMusics();
    CHECK(menu->getStatus() == sf::SoundSource::Stopped);
    audio.setMusic(Music::ID::FirstMainMusic);
    CHECK(audio.getPlayingMusicType() == std::vector{Music::ID::FirstMainMusic});
    const auto* extra = audio.playMusic(Music::ID::FirstMiniBossMusic);
    REQUIRE(extra);
    CHECK(extra->getStatus() == sf::SoundSource::Playing);

    audio.setMusic(Music::ID::MainMenuTheme);
    CHECK(extra->getStatus() == sf::SoundSource::Stopped);
    CHECK(menu->getStatus() == sf::SoundSource::Playing);
    CHECK(audio.getPlayingMusicType() == std::vector{Music::ID::MainMenuTheme});
    audio.stopAllMusics();
    CHECK_FALSE(audio.isPlaying());
    audio.setMusic(Music::ID::FirstMainMusic);
    CHECK(menu->getStatus() == sf::SoundSource::Stopped);
    CHECK(audio.getPlayingMusicType() == std::vector{Music::ID::FirstMainMusic});
}

TEST_CASE("Shots overlap and can restart without changing music", "[audio][media]")
{
    SoundBufferHolder sounds;
    AudioManager audio;
    CHECK_FALSE(audio.playSound(sounds, Sounds::ID::Bullet));
    sounds.load(Sounds::ID::Bullet, "Media/Sounds/firebol3.ogg");
    const auto* theme = audio.playMusic(Music::ID::FirstMainMusic);
    REQUIRE(theme);
    const auto* first = audio.playSound(sounds, Sounds::ID::Bullet);
    const auto* second = audio.playSound(sounds, Sounds::ID::Bullet);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first != second);
    CHECK(first->getBuffer() == &sounds.get(Sounds::ID::Bullet));
    CHECK(second->getBuffer() == first->getBuffer());
    CHECK_FALSE(first->getLoop());
    CHECK(first->getStatus() == sf::SoundSource::Playing);
    CHECK(second->getStatus() == sf::SoundSource::Playing);

    audio.stopSounds();
    CHECK(first->getStatus() == sf::SoundSource::Stopped);
    CHECK(second->getStatus() == sf::SoundSource::Stopped);
    CHECK(theme->getStatus() == sf::SoundSource::Playing);
    const auto* next = audio.playSound(sounds, Sounds::ID::Bullet);
    REQUIRE(next);
    CHECK(next->getStatus() == sf::SoundSource::Playing);
}

TEST_CASE("Missing music cannot start or appear in the playing tracks", "[audio][missing]")
{
    AudioManager audio;
    CHECK_FALSE(audio.playMusic(Music::ID::FirstBossMusic));
    audio.setMusic(Music::ID::MainMenuTheme);
    CHECK_FALSE(audio.isPlaying());
    CHECK(audio.getPlayingMusicType().empty());
    audio.setMusicVolume(50.f);
    audio.stopMusic(Music::ID::FirstBossMusic);
    audio.stopAllMusics();
}
