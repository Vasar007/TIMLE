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

TEST_CASE("The cleared Shadow arena takes precedence over the golem checkpoint on a retry")
{
    PlayerInfo player;
    using Quest = PlayerInfo::Quest;
    player.mQuests.at(Quest::FightGolemDark) = true;
    player.mQuests.at(Quest::KillGolemDark) = true;
    player.mQuests.at(Quest::FightShadow) = true;
    player.mQuests.at(Quest::KillShadow) = true;
    player.mLastSavePoint = PlayerInfo::AfterGolem;
    player.ressurectPlayer();
    CHECK(player.mCanRessurect);
    CHECK(player.mLivesCount == 2);
    CHECK(player.mLastSavePoint.x >= 11936.f);
    CHECK(player.mLastSavePoint.x < 12464.f);
    CHECK(player.mLastSavePoint.y == 1170.f);
}

TEST_CASE("Only the pedestal after the dark golem gives the first rune in the valley")
{
    using Quest = PlayerInfo::Quest;
    PlayerInfo player;
    player.visitTrigger(9);
    CHECK_FALSE(player.mQuests.at(Quest::GolemRune));
    player.mQuests.at(Quest::KillGolemDark) = true;
    CHECK_FALSE(player.mQuests.at(Quest::GolemRune));
    player.visitTrigger(9);
    CHECK(player.mQuests.at(Quest::GolemRune));
    player.advanceLevel();
    CHECK(player.mQuests.at(Quest::GolemRune));
    CHECK_FALSE(player.canOpenCastleGate(4078));
}

TEST_CASE("The tower needs its archer and every soldier before the shortcut opens")
{
    PlayerInfo player;
    player.setLevelNumber(2);
    player.visitTrigger(21);
    for (int id = 3362; id < 3368; ++id)
    {
        player.defeatCastleGuard(id);
    }
    player.defeatCastleGuard(3367);
    player.defeatCastleGuard(3332);
    CHECK_FALSE(player.canUseDoor(3991));
    CHECK_FALSE(player.canUseDoor(3992));
    CHECK_FALSE(player.canOpenCastleGate(3709));
    CHECK(player.canUseDoor(3989));
    player.defeatCastleGuard(4075);
    CHECK(player.canOpenCastleGate(3709));
    CHECK(player.canUseDoor(3991));
    CHECK(player.canUseDoor(3992));
    CHECK_FALSE(player.canOpenCastleGate(4078));
    CHECK_FALSE(player.canLeaveLevel());
}

TEST_CASE("Both rune routes lead through the fire guard to the mountains")
{
    using Quest = PlayerInfo::Quest;
    PlayerInfo player;
    player.mChosenSolution.at(PlayerInfo::Solution::LootKnightAndDwarven) = 2;
    player.mQuests.at(Quest::TalkWithHeinrich) = true;
    SECTION("The hero missed the golem and Heinrich in the castle")
    {
        player.advanceLevel();
        CHECK_FALSE(player.mQuests.at(Quest::GolemRune));
        player.defeatCastleGuard(4076);
    }
    SECTION("The hero found the pedestal and freed Heinrich")
    {
        player.mQuests.at(Quest::KillGolemDark) = true;
        player.visitTrigger(9);
        player.advanceLevel();
        CHECK_FALSE(player.canOpenCastleGate(3708));
        player.visitTrigger(16);
        CHECK(player.canOpenCastleGate(3708));
    }
    CHECK(player.mQuests.at(Quest::GolemRune));
    CHECK_FALSE(player.canOpenCastleGate(4078));
    player.visitTrigger(21);
    player.defeatCastleGuard(4075);
    for (int id = 3362; id <= 3367; ++id)
    {
        CHECK_FALSE(player.canOpenCastleGate(3709));
        player.defeatCastleGuard(id);
    }
    REQUIRE(player.canOpenCastleGate(4078));
    player.visitTrigger(26);
    CHECK_FALSE(player.canLeaveLevel());
    CHECK_FALSE(player.canOpenCastleGate(3711));
    player.defeatCastleGuard(4077);
    REQUIRE(player.canOpenCastleGate(3711));
    REQUIRE(player.canLeaveLevel());
    player.advanceLevel();
    CHECK(player.getLevelNumber() == 3);
    CHECK(player.mChosenSolution.at(PlayerInfo::Solution::LootKnightAndDwarven) == 2);
    CHECK(player.mQuests.at(Quest::GolemRune));
    CHECK(player.mQuests.at(Quest::TowerRune));
    player.resetData();
    CHECK(player.getLevelNumber() == 1);
    CHECK(player.mChosenSolution.at(PlayerInfo::Solution::LootKnightAndDwarven) == 0);
    player.advanceLevel();
    player.visitTrigger(21);
    CHECK_FALSE(player.canOpenCastleGate(3708));
    CHECK_FALSE(player.canUseDoor(3991));
    CHECK_FALSE(player.canLeaveLevel());
}

TEST_CASE("A castle retry reopens the entrance and keeps the local checkpoint")
{
    PlayerInfo player;
    player.mQuests.at(PlayerInfo::Quest::KillGolemDark) = true;
    player.advanceLevel();
    player.mLastSavePoint = {2470.f, 561.f};
    player.visitTrigger(21);
    CHECK(player.castleGateClosed(3710));
    player.ressurectPlayer();
    CHECK(player.mCanRessurect);
    CHECK_FALSE(player.castleGateClosed(3710));
    CHECK(player.mLastSavePoint.x == 2470.f);
    CHECK(player.mLastSavePoint.y == 561.f);
    player.visitTrigger(21);
    CHECK(player.castleGateClosed(3710));
    CHECK_FALSE(player.canUseDoor(3991));
}

TEST_CASE("The shortcut needs the lever but the climb to blue stays open")
{
    PlayerInfo player;
    player.setLevelNumber(3);
    CHECK(player.canUseDoor(5336));
    CHECK(player.canUseDoor(5337));
    CHECK_FALSE(player.canUseDoor(5334));
    CHECK_FALSE(player.canUseDoor(5335));
    CHECK_FALSE(player.canSaveAt("lever"));
    player.mQuests.at(PlayerInfo::Quest::PulledLever) = true;
    player.ressurectPlayer();
    CHECK(player.canUseDoor(5334));
    CHECK(player.canUseDoor(5335));
    CHECK(player.canSaveAt("lever"));
    CHECK(player.canUseDoor(5336));
    CHECK_FALSE(player.canLeaveLevel());
    player.resetData();
    player.setLevelNumber(3);
    CHECK_FALSE(player.canUseDoor(5334));
}

TEST_CASE("The king alone cannot unlock the ending")
{
    PlayerInfo player;
    player.setLevelNumber(3);
    player.visitTrigger(31);
    player.defeatCastleGuard(6361);
    CHECK_FALSE(player.canLeaveLevel());
}

TEST_CASE("The last rune and the king require separate victories even on retry")
{
    PlayerInfo player;
    player.setLevelNumber(3);
    player.defeatCastleGuard(6357);
    player.defeatCastleGuard(6361);
    CHECK(player.sealClosed("rune"));
    CHECK(player.sealClosed("throne"));
    CHECK_FALSE(player.canLeaveLevel());
    player.visitTrigger(29);
    player.defeatCastleGuard(4076);
    CHECK_FALSE(player.canUseDoor(6284));
    CHECK_FALSE(player.canSaveAt("rune"));
    CHECK(player.canUseDoor(6283));
    player.ressurectPlayer();
    player.visitTrigger(29);
    player.defeatCastleGuard(6357);
    CHECK(player.canUseDoor(6284));
    CHECK(player.canSaveAt("rune"));
    CHECK_FALSE(player.sealClosed("rune"));
    CHECK_FALSE(player.canLeaveLevel());
    player.visitTrigger(31);
    CHECK(player.sealClosed("shaft"));
    CHECK(player.sealClosed("throne"));
    player.mLastSavePoint = {12968.f, 1490.f};
    player.ressurectPlayer();
    CHECK_FALSE(player.sealClosed("shaft"));
    CHECK_FALSE(player.sealClosed("rune"));
    CHECK(player.mLastSavePoint.x == 12968.f);
    CHECK(player.mLastSavePoint.y == 1490.f);
    player.defeatCastleGuard(6361);
    CHECK_FALSE(player.canLeaveLevel());
    player.visitTrigger(31);
    player.defeatCastleGuard(6361);
    CHECK(player.sealClosed("shaft"));
    CHECK_FALSE(player.sealClosed("throne"));
    CHECK(player.canLeaveLevel());
    player.advanceLevel();
    CHECK(player.getLevelNumber() == 3);
    player.resetData();
    CHECK(player.getLevelNumber() == 1);
    CHECK(player.mLivesCount == 3);
    player.setLevelNumber(3);
    CHECK_FALSE(player.canLeaveLevel());
    CHECK(player.sealClosed("rune"));
    CHECK(player.sealClosed("throne"));
}
