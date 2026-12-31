#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <set>
#include <thread>
#include <vector>

#include "Mechanics/audio_manager.hpp"


// CTest selects the hidden audio cases with the right directory and the null audio driver.
TEST_CASE("Two music tracks loop at the selected volume and stop independently", "[.][audio][media]")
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

TEST_CASE("Loop points apply to one track and reset to the full track", "[.][audio][media]")
{
    AudioManager audio;
    const auto id = Music::ID::FirstMainMusic;
    const auto* theme = audio.playMusic(id);
    const auto* boss = audio.playMusic(Music::ID::FirstBossMusic);
    REQUIRE(theme);
    REQUIRE(boss);
    const auto whole = theme->getLoopPoints();
    const auto other = boss->getLoopPoints();
    CHECK(whole.offset == sf::Time::Zero);
    CHECK(other.offset == sf::Time::Zero);
    const auto frame = 1000000 / theme->getSampleRate();
    CHECK(std::abs((whole.length - theme->getDuration()).asMicroseconds()) <= 2 * frame);

    const auto offset = sf::seconds(1.f);
    const auto length = sf::seconds(2.f);
    REQUIRE(audio.setMusicLoop(id, offset, length));
    CHECK(theme->getLoop());
    CHECK(theme->getLoopPoints().offset == offset);
    CHECK(theme->getLoopPoints().length == length);
    CHECK(theme->getStatus() == sf::SoundSource::Playing);
    CHECK(boss->getLoopPoints().offset == other.offset);
    CHECK(boss->getLoopPoints().length == other.length);
    CHECK(boss->getStatus() == sf::SoundSource::Playing);

    CHECK_FALSE(audio.setMusicLoop(id, -offset, length));
    CHECK_FALSE(audio.setMusicLoop(id, offset, sf::Time::Zero));
    CHECK_FALSE(audio.setMusicLoop(id, offset, -length));
    CHECK_FALSE(audio.setMusicLoop(id, offset, sf::microseconds(1)));
    CHECK_FALSE(audio.setMusicLoop(id, whole.length, length));
    CHECK_FALSE(audio.setMusicLoop(id, offset, whole.length));
    const auto longest = sf::microseconds((std::numeric_limits<sf::Int64>::max)());
    CHECK_FALSE(audio.setMusicLoop(id, offset, longest));
    CHECK(theme->getLoopPoints().offset == offset);
    CHECK(theme->getLoopPoints().length == length);

    audio.stopMusic(Music::ID::FirstBossMusic);
    REQUIRE(audio.setMusicLoop(Music::ID::FirstBossMusic, length, offset));
    CHECK(boss->getStatus() == sf::SoundSource::Stopped);
    REQUIRE(audio.playMusic(Music::ID::FirstBossMusic));
    REQUIRE(audio.resetMusicLoop(id));
    CHECK(theme->getLoop());
    CHECK(theme->getLoopPoints().offset == whole.offset);
    CHECK(theme->getLoopPoints().length == whole.length);
    CHECK(theme->getStatus() == sf::SoundSource::Playing);
    CHECK(boss->getLoopPoints().offset == length);
    CHECK(boss->getLoopPoints().length == offset);
    CHECK(boss->getStatus() == sf::SoundSource::Playing);
}

TEST_CASE("Changing a playing loop keeps the playback clock within its new end", "[.][audio][media]")
{
    using namespace std::chrono;
    AudioManager audio;
    const auto id = Music::ID::FirstMainMusic;
    const auto* theme = audio.playMusic(id);
    REQUIRE(theme);
    const auto deadline = steady_clock::now() + seconds(6);
    while (theme->getPlayingOffset() < sf::milliseconds(400) && steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(milliseconds(10));
    }
    REQUIRE(theme->getPlayingOffset() >= sf::milliseconds(400));
    // This request lies between sample boundaries on the supplied 44.1 kHz track.
    const auto offset = sf::milliseconds(201);
    const auto length = sf::milliseconds(799);
    REQUIRE(audio.setMusicLoop(id, offset, length));

    // Look for a jump from the end of the interval back into the repeated section.
    auto previous = theme->getPlayingOffset();
    bool wrapped = false;
    while (steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(milliseconds(10));
        const auto current = theme->getPlayingOffset();
        REQUIRE(current.asMilliseconds() <= 1200);
        if (previous - current > sf::milliseconds(300))
        {
            CHECK(current.asMilliseconds() >= 190);
            wrapped = true;
            break;
        }
        previous = current;
    }
    REQUIRE(wrapped);
    REQUIRE(audio.setMusicLoop(id, offset, length));
    CHECK(theme->getPlayingOffset().asMilliseconds() >= 190);
    REQUIRE(audio.resetMusicLoop(id));
    CHECK(theme->getPlayingOffset().asMilliseconds() < 190);
}

TEST_CASE("Selecting a single theme replaces all other tracks in the manager", "[.][audio][media]")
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

TEST_CASE("Shots overlap and can restart without changing music", "[.][audio][media]")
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

TEST_CASE("A full sound pool reuses the oldest voices in order", "[.][audio][media]")
{
    SoundBufferHolder sounds;
    sounds.load(Sounds::ID::Bullet, "Media/Sounds/firebol3.ogg");
    sounds.load(Sounds::ID::ButtonCLick, "Media/Sounds/MenuSelectionClick.wav");
    AudioManager audio;
    const auto* theme = audio.playMusic(Music::ID::FirstMainMusic);
    REQUIRE(theme);

    std::array<const sf::Sound*, 7> voices;
    for (auto& voice : voices)
    {
        voice = audio.playSound(sounds, Sounds::ID::Bullet);
    }
    const auto* shot = audio.playSound(sounds, Sounds::ID::Bullet);
    const auto* click = audio.playSound(sounds, Sounds::ID::ButtonCLick);
    const std::set<const sf::Sound*> distinct(voices.begin(), voices.end());
    REQUIRE(distinct.count(nullptr) == 0);
    REQUIRE(distinct.size() == voices.size());
    REQUIRE(shot == voices[0]);
    REQUIRE(click == voices[1]);
    CHECK(shot->getStatus() == sf::SoundSource::Playing);
    CHECK(click->getBuffer() == &sounds.get(Sounds::ID::ButtonCLick));
    CHECK(theme->getStatus() == sf::SoundSource::Playing);

    audio.stopSounds();
    for (const auto* voice : voices)
    {
        CHECK(voice->getStatus() == sf::SoundSource::Stopped);
    }
    const auto* next = audio.playSound(sounds, Sounds::ID::Bullet);
    REQUIRE(distinct.count(next) == 1);
    CHECK(next->getStatus() == sf::SoundSource::Playing);
    CHECK(theme->getStatus() == sf::SoundSource::Playing);
}

TEST_CASE("Missing music cannot start or appear in the playing tracks", "[.][audio][missing]")
{
    AudioManager audio;
    CHECK_FALSE(audio.setMusicLoop(Music::ID::FirstBossMusic, sf::seconds(1.f), sf::seconds(2.f)));
    CHECK_FALSE(audio.resetMusicLoop(Music::ID::FirstBossMusic));
    CHECK_FALSE(audio.playMusic(Music::ID::FirstBossMusic));
    audio.setMusic(Music::ID::MainMenuTheme);
    CHECK_FALSE(audio.isPlaying());
    CHECK(audio.getPlayingMusicType().empty());
    audio.setMusicVolume(50.f);
    audio.stopMusic(Music::ID::FirstBossMusic);
    audio.stopAllMusics();
}
