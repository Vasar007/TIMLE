#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "Player/checkpoints.hpp"
#include "Player/player_info.hpp"
#include "TinyXML/tinyxml.h"

namespace
{
    namespace fs = std::filesystem;
    using Quest = PlayerInfo::Quest;
    using Solution = PlayerInfo::Solution;

    struct Slot
    {
        fs::path home = fs::temp_directory_path() /
            ("timle-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::path file = home / "TIMLE" / "checkpoint";

        Slot() { REQUIRE(fs::create_directory(home)); }
        ~Slot()
        {
            std::error_code error;
            fs::remove_all(home, error);
        }
    };

    PlayerInfo castle()
    {
        PlayerInfo player;
        player.mQuests.at(Quest::FightShadow) = true;
        player.mQuests.at(Quest::KillShadow) = true;
        player.advanceLevel();
        return player;
    }

    PlayerInfo castleWithRunes()
    {
        auto player = castle();
        player.defeatCastleGuard(4076);
        player.visitTrigger(21);
        for (int id = 3362; id <= 3367; ++id)
        {
            player.defeatCastleGuard(id);
        }
        player.defeatCastleGuard(4075);
        return player;
    }

    PlayerInfo mountains()
    {
        auto player = castleWithRunes();
        player.visitTrigger(26);
        player.defeatCastleGuard(4077);
        player.advanceLevel();
        return player;
    }
}

TEST_CASE("Every earned campaign checkpoint can be saved outside the boss arenas")
{
    Slot slot;
    for (int level : {2, 3})
    {
        auto player = level == 2 ? castleWithRunes() : mountains();
        if (level == 3)
        {
            player.mQuests.at(Quest::PulledLever) = true;
            player.visitTrigger(29);
            player.defeatCastleGuard(PlayerInfo::RuneGuard);
        }
        TiXmlDocument map;
        const auto path = std::string(TIMLE_LEVELS_DIR) + "/Level" + std::to_string(level) + ".tmx";
        REQUIRE(map.LoadFile(path.c_str()));
        REQUIRE(map.RootElement());
        int count = 0;
        for (auto* group = map.RootElement()->FirstChildElement("objectgroup"); group;
             group = group->NextSiblingElement("objectgroup"))
        {
            for (auto* object = group->FirstChildElement("object"); object;
                 object = object->NextSiblingElement("object"))
            {
                const char* name = object->Attribute("name");
                if (!name || std::string(name) != "checkpoint")
                {
                    continue;
                }
                int id = 0;
                REQUIRE(object->QueryIntAttribute("id", &id) == TIXML_SUCCESS);
                CAPTURE(level, id);
                REQUIRE(checkpoints::save(slot.file, player, id));
                PlayerInfo restart;
                REQUIRE(checkpoints::load(slot.file, restart));
                CHECK(restart.mCheckpoint == id);
                ++count;
            }
        }
        CHECK(count > 0);
    }
}

TEST_CASE("A restart keeps the valley quests, chosen answers and completed dialogs")
{
    Slot slot;
    PlayerInfo player;
    CHECK_FALSE(checkpoints::load(slot.file, player));
    CHECK_FALSE(checkpoints::save(slot.file, player, checkpoints::Heinrich));
    player.mQuests.at(Quest::TalkWithOswald) = true;
    player.mQuests.at(Quest::KillDwarvenCommanderM) = true;
    player.mQuests.at(Quest::TalkWithHeinrich) = true;
    player.mShowedDialogs = {1, 2, 4, 5, 6};
    player.ressurectPlayer();
    CHECK_FALSE(checkpoints::save(slot.file, player, checkpoints::Heinrich));
    player.mCanRessurect = false;
    REQUIRE(checkpoints::save(slot.file, player, checkpoints::Heinrich));
    player.mQuests.at(Quest::FightGolemDark) = true;
    CHECK_FALSE(checkpoints::save(slot.file, player, checkpoints::Golem));
    PlayerInfo restart;
    restart.assignKey(PlayerInfo::Action::Fire, sf::Keyboard::F);
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mLastSavePoint.x == 5056.f);
    CHECK(restart.mLivesCount == 2);
    CHECK(restart.getAssignedKey(PlayerInfo::Action::Fire) == sf::Keyboard::F);
    restart.showDialog(6);
    CHECK(restart.mDialogNumber == 0);
    player.mQuests.at(Quest::KillGolemDark) = true;
    player.visitTrigger(9);
    player.mChosenSolution.at(Solution::LootKnightAndDwarven) = 1;
    player.mChosenSolution.at(Solution::InteractWithGolem) = 1;
    player.mShowedDialogs.insert(player.mShowedDialogs.end(), {7, 8, 9});
    REQUIRE(checkpoints::save(slot.file, player, checkpoints::Golem));
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mLastSavePoint.x == 8060.f);
    CHECK(restart.mQuests == player.mQuests);
    CHECK(restart.mChosenSolution == player.mChosenSolution);
    restart.ressurectPlayer();
    CHECK(restart.mLivesCount == 1);
    restart.resetData();
    CHECK(restart.mCheckpoint == 0);
    CHECK(restart.mShowedDialogs.empty());
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mCheckpoint == checkpoints::Golem);
    REQUIRE(checkpoints::clear(slot.file));
    CHECK_FALSE(fs::exists(slot.file));
    CHECK(checkpoints::clear(slot.file));
    CHECK_FALSE(checkpoints::load(slot.file, restart));
}

TEST_CASE("Returning through the rune door saves new progress at the same marker")
{
    Slot slot;
    auto player = mountains();
    REQUIRE(checkpoints::save(slot.file, player, 6383));
    REQUIRE(checkpoints::load(slot.file, player));
    checkpoints::Visits visits(slot.file, player);
    visits.update(6383);
    visits.update(0);
    player.visitTrigger(29);
    visits.update(6383);
    PlayerInfo restart;
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK_FALSE(restart.canUseDoor(6284));
    visits.update(0);
    player.defeatCastleGuard(PlayerInfo::RuneGuard);
    player.mShowedDialogs = {29, 30};
    visits.update(6383);
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mCheckpoint == 6383);
    CHECK(restart.canUseDoor(6284));
    CHECK(restart.guardDefeated(PlayerInfo::RuneGuard));
    CHECK(restart.mShowedDialogs == player.mShowedDialogs);

    visits.update(0);
    player.ressurectPlayer();
    player.mCanRessurect = false;
    visits.update(6383);
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mLivesCount == 3);
}

TEST_CASE("Dying after a dialog does not save it on the automatic return to the marker")
{
    Slot slot;
    auto player = mountains();
    REQUIRE(checkpoints::save(slot.file, player, 6383));
    REQUIRE(checkpoints::load(slot.file, player));
    checkpoints::Visits visits(slot.file, player);
    player.visitTrigger(29);
    player.mShowedDialogs = {29};
    player.ressurectPlayer();
    visits.respawn();
    player.mCanRessurect = false;
    visits.update(6383);
    PlayerInfo restart;
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mShowedDialogs.empty());
    CHECK(restart.mLivesCount == 3);
    visits.update(0);
    visits.update(6383);
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mShowedDialogs == player.mShowedDialogs);
    CHECK(restart.mLivesCount == 2);
}

TEST_CASE("A failed write leaves the respawn available and retries on the next visit")
{
    Slot slot;
    auto player = castle();
    REQUIRE(checkpoints::save(slot.file, player, 4090));
    REQUIRE(checkpoints::load(slot.file, player));
    checkpoints::Visits visits(slot.file, player);
    const auto previous = slot.home / "previous";
    fs::rename(slot.file, previous);
    REQUIRE(fs::create_directory(slot.file));
    visits.update(4091);
    CHECK(player.mCheckpoint == 4090);
    REQUIRE(fs::remove(slot.file));
    fs::rename(previous, slot.file);
    visits.update(0);
    player.ressurectPlayer();
    visits.respawn();
    player.mCanRessurect = false;
    visits.update(4091);
    PlayerInfo restart;
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mCheckpoint == 4090);
    visits.update(0);
    visits.update(4091);
    CHECK(player.mCheckpoint == 4091);
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mCheckpoint == 4091);
}

TEST_CASE("A retry after a castle fight keeps the saved lives until the hero earns new progress")
{
    Slot slot;
    auto player = castle();
    player.visitTrigger(21);
    for (int id = 3362; id <= 3367; ++id)
    {
        player.defeatCastleGuard(id);
    }
    player.defeatCastleGuard(4075);
    REQUIRE(player.mQuests.at(Quest::TowerRune));
    REQUIRE(player.mQuests.at(Quest::FightTower));
    int marker = 4095;
    SECTION("Return to the tower")
    {
        REQUIRE(checkpoints::save(slot.file, player, marker));
    }
    SECTION("Return to the fire hall entrance")
    {
        marker = 4102;
        player.defeatCastleGuard(4076);
        REQUIRE(checkpoints::save(slot.file, player, marker));
    }
    REQUIRE(checkpoints::load(slot.file, player));
    checkpoints::Visits visits(slot.file, player);
    if (marker == 4102)
    {
        player.visitTrigger(26);
        REQUIRE(player.mQuests.at(Quest::FightFireHall));
        REQUIRE(player.castleGateClosed(3712));
        CHECK_FALSE(checkpoints::save(slot.file, player, marker));
    }
    player.ressurectPlayer();
    player.mCanRessurect = false;
    REQUIRE(player.mLivesCount == 2);
    CHECK_FALSE(player.castleGateClosed(3712));
    visits.respawn();
    visits.update(marker);
    visits.update(0);
    visits.update(marker);
    PlayerInfo restart;
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.mLivesCount == 3);
    CHECK(restart.mQuests.at(Quest::TowerRune));
    CHECK(restart.mCheckpoint == marker);
    CHECK_FALSE(restart.mQuests.at(Quest::FightFireHall));
    CHECK(restart.mQuests.at(Quest::GolemRune) == (marker == 4102));
}

TEST_CASE("Castle saves require a known checkpoint outside an active fight")
{
    Slot slot;
    auto player = castle();
    REQUIRE(checkpoints::save(slot.file, player, 0));
    CHECK_FALSE(checkpoints::save(slot.file, player, 4102));
    CHECK_FALSE(checkpoints::save(slot.file, player, 6373));
    CHECK_FALSE(checkpoints::save(slot.file, player, 3990));
    player.visitTrigger(16);
    player.mShowedDialogs = {10, 16};
    REQUIRE(checkpoints::save(slot.file, player, 4094));
    player.visitTrigger(21);
    CHECK_FALSE(checkpoints::save(slot.file, player, 4094));
    PlayerInfo restart;
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.getLevelNumber() == 2);
    CHECK(restart.mCheckpoint == 4094);
    CHECK(restart.canOpenCastleGate(3708));
    CHECK_FALSE(restart.guardDefeated(4075));
    CHECK_FALSE(restart.castleGateClosed(3710));
    CHECK(restart.mShowedDialogs == player.mShowedDialogs);

    for (int id = 3362; id <= 3367; ++id)
    {
        player.defeatCastleGuard(id);
    }
    player.defeatCastleGuard(4075);
    player.defeatCastleGuard(4076);
    REQUIRE(checkpoints::save(slot.file, player, 4102));
    player.visitTrigger(26);
    CHECK_FALSE(checkpoints::save(slot.file, player, 4102));
    REQUIRE(checkpoints::load(slot.file, restart));
    CHECK(restart.canOpenCastleGate(PlayerInfo::FireHallEntrance));
    CHECK(restart.guardDefeated(3362));
    CHECK(restart.guardDefeated(4075));
    CHECK_FALSE(restart.guardDefeated(4077));
}

TEST_CASE("The last safe point survives a fight and cannot move inside the throne room")
{
    Slot slot;
    auto player = mountains();
    REQUIRE(checkpoints::save(slot.file, player, 0));
    REQUIRE(checkpoints::save(slot.file, player, 6418));
    REQUIRE(checkpoints::load(slot.file, player));
    CHECK(player.mCheckpoint == 6418);
    CHECK_FALSE(checkpoints::save(slot.file, player, 6419));
    CHECK_FALSE(checkpoints::save(slot.file, player, 6378));
    player.mQuests.at(Quest::PulledLever) = true;
    REQUIRE(checkpoints::save(slot.file, player, 6378));
    CHECK_FALSE(checkpoints::save(slot.file, player, 6387));
    player.visitTrigger(29);
    CHECK_FALSE(checkpoints::save(slot.file, player, 6383));
    player.defeatCastleGuard(PlayerInfo::RuneGuard);
    REQUIRE(checkpoints::save(slot.file, player, 6387));
    CHECK_FALSE(checkpoints::save(slot.file, player, 6372));
    player.visitTrigger(31);
    CHECK_FALSE(checkpoints::save(slot.file, player, 6387));
    player.defeatCastleGuard(PlayerInfo::King);
    CHECK_FALSE(checkpoints::save(slot.file, player, 6387));
    REQUIRE(checkpoints::load(slot.file, player));
    CHECK(player.getLevelNumber() == 3);
    CHECK(player.canUseDoor(5335));
    CHECK(player.canUseDoor(6284));
    CHECK(player.guardDefeated(PlayerInfo::RuneGuard));
    CHECK_FALSE(player.canLeaveLevel());
    CHECK_FALSE(player.sealClosed("shaft"));
}

TEST_CASE("Damage and incomplete writes never replace a playable checkpoint")
{
    Slot slot;
    auto player = castle();
    REQUIRE(checkpoints::save(slot.file, player, 4090));
    std::ifstream input(slot.file, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(input), {}};
    input.close();
    REQUIRE_FALSE(bytes.empty());
    player.mLivesCount = 4;
    CHECK_FALSE(checkpoints::save(slot.file, player, 4091));
    player.mLivesCount = 0;
    player.setGameStatus(PlayerInfo::GameStatus::GameOver);
    CHECK_FALSE(checkpoints::save(slot.file, player, 4091));
    player.setGameStatus(PlayerInfo::GameStatus::GameRunning);
    player.mShowedDialogs = {10, 10};
    CHECK_FALSE(checkpoints::save(slot.file, player, 4091));
    player.mShowedDialogs = {33};
    CHECK_FALSE(checkpoints::save(slot.file, player, 4091));
    player.mShowedDialogs.clear();
    player.mChosenSolution.at(Solution::InteractWithGolem) = 4;
    CHECK_FALSE(checkpoints::save(slot.file, player, 4091));
    REQUIRE(checkpoints::load(slot.file, player));
    CHECK(player.mCheckpoint == 4090);
    CHECK(player.mLivesCount == 3);
    // Both records have valid checksums. Only the keep is a campaign checkpoint.
    std::ofstream(slot.file, std::ios::binary) << "TIMLE1 3 6383 3 000001110111100000 0 0 0 1683251436\n";
    PlayerInfo keep;
    REQUIRE(checkpoints::load(slot.file, keep));
    CHECK(keep.mCheckpoint == 6383);
    const std::string king = "TIMLE1 3 6372 3 000001110111100000 0 0 0 1140761792\n";
    auto changed = bytes;
    const auto offset = changed.find("4090");
    REQUIRE(offset != std::string::npos);
    changed[offset + 3] = '1';
    for (const auto& damage : {bytes.substr(0, bytes.size() - 1), changed, king, bytes + "x",
                               std::string(4096, '9'), std::string{}})
    {
        std::ofstream(slot.file, std::ios::binary) << damage;
        PlayerInfo fresh;
        CHECK_FALSE(checkpoints::load(slot.file, fresh));
        CHECK(fresh.getLevelNumber() == 1);
        CHECK(fresh.mCheckpoint == 0);
    }
    CHECK_FALSE(checkpoints::save(slot.home, player, 4090));
    CHECK_FALSE(checkpoints::clear(slot.home));
    CHECK(fs::is_directory(slot.home));
}

#ifdef TIMLE_DEVELOPER
TEST_CASE("Developer launches never select a player file")
{
    CHECK(checkpoints::playerFile().empty());
}
#else
TEST_CASE("The regular game saves in the player data folder")
{
    Slot slot;
#ifdef _WIN32
    REQUIRE(_wputenv_s(L"LOCALAPPDATA", slot.home.c_str()) == 0);
#else
    REQUIRE(setenv("XDG_DATA_HOME", slot.home.c_str(), 1) == 0);
#endif
    CHECK(checkpoints::playerFile() == slot.file);
}
#endif
