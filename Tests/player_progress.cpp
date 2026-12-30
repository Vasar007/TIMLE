#include <catch2/catch_test_macros.hpp>

#include "Player/player_info.hpp"


TEST_CASE("Revisiting a dialog trigger leaves the next frame free for play")
{
    PlayerInfo player;
    player.showDialog(1);
    REQUIRE(player.mDialogNumber == 1);

    // World::update clears the request before it forwards the trigger each frame.
    player.mDialogNumber = 0;
    player.showDialog(1);
    CHECK(player.mDialogNumber == 0);

    player.mDialogNumber = 0;
    player.showDialog(3);
    CHECK(player.mDialogNumber == 3);
}

TEST_CASE("Each boss fight stays active until the boss dies")
{
    using Quest = PlayerInfo::Quest;
    PlayerInfo player;
    CHECK_FALSE(player.isFigthWithBoss());

    player.mQuests.at(Quest::FightGolemDark) = true;
    CHECK(player.isFigthWithBoss());
    player.mQuests.at(Quest::KillGolemDark) = true;
    CHECK_FALSE(player.isFigthWithBoss());

    player.mQuests.at(Quest::FightShadow) = true;
    CHECK(player.isFigthWithBoss());
    player.mQuests.at(Quest::KillShadow) = true;
    CHECK_FALSE(player.isFigthWithBoss());
}

TEST_CASE("A death before Heinrich returns the player to the start")
{
    PlayerInfo player;
    player.mLastSavePoint = {400.f, 1024.f};
    player.ressurectPlayer();
    CHECK(player.mCanRessurect);
    CHECK(player.mLivesCount == 2);
    CHECK(player.mLastSavePoint.x == 400.f);
    CHECK(player.mLastSavePoint.y == 1024.f);
}

TEST_CASE("A retry spends one life and uses the latest checkpoint")
{
    PlayerInfo player;
    player.mQuests.at(PlayerInfo::Quest::TalkWithHeinrich) = true;
    player.ressurectPlayer();
    CHECK(player.mCanRessurect);
    CHECK(player.mLivesCount == 2);
    CHECK(player.mLastSavePoint.x == 5056.f);
    CHECK(player.mLastSavePoint.y == 1264.f);

    player.mCanRessurect = false;
    player.mQuests.at(PlayerInfo::Quest::FightGolemDark) = true;
    player.mQuests.at(PlayerInfo::Quest::KillGolemDark) = true;
    player.ressurectPlayer();
    CHECK(player.mCanRessurect);
    CHECK(player.mLivesCount == 1);
    CHECK(player.mLastSavePoint.x == 8060.f);
    CHECK(player.mLastSavePoint.y == 1184.f);
}
