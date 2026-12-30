#include "Player/checkpoints.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <locale>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

#include "Player/player_info.hpp"

namespace checkpoints
{
namespace fs = std::filesystem;

namespace
{
    using Quest = PlayerInfo::Quest;
    using Solution = PlayerInfo::Solution;

    bool validProgress(const PlayerInfo& player, int id)
    {
        const auto level = player.getLevelNumber();
        const auto has = [&](Quest quest) { return player.mQuests.at(quest); };
        const auto loot = player.mChosenSolution.at(Solution::LootKnightAndDwarven);
        const auto golem = player.mChosenSolution.at(Solution::InteractWithGolem);
        if (level < 1 || level > 3 || player.mLivesCount > 3 || loot > 2 || golem > 3 ||
            (golem == 1 && loot != 1) || (golem && !has(Quest::KillGolemDark)) ||
            has(Quest::FightGolemDark) != has(Quest::KillGolemDark) ||
            has(Quest::FightShadow) != has(Quest::KillShadow) ||
            has(Quest::KillShadow) != (level > 1) ||
            (has(Quest::FightTower) && !has(Quest::TowerRune)) ||
            (has(Quest::FightFireHall) && !has(Quest::ClearedFireHall)) ||
            has(Quest::FightRuneGuard) || has(Quest::FightKing) || has(Quest::DefeatedKing))
        {
            return false;
        }

        const std::size_t first = level == 1 ? 1 : level == 2 ? 10 : 28;
        const std::size_t last = level == 1 ? 9 : level == 2 ? 28 : 30;
        std::set<std::size_t> seen;
        for (auto dialog : player.mShowedDialogs)
        {
            if (dialog < first || dialog > last || !seen.insert(dialog).second)
            {
                return false;
            }
        }
        if (level < 3 && (has(Quest::PulledLever) || has(Quest::FinalRune) || has(Quest::ClearedFireHall)))
        {
            return false;
        }
        if (level == 1)
        {
            const auto shown = [&seen](std::size_t dialog) { return seen.count(dialog) != 0; };
            if (has(Quest::FreedHeinrich) || has(Quest::TowerRune) ||
                shown(6) != has(Quest::TalkWithHeinrich) || shown(9) != has(Quest::GolemRune) ||
                has(Quest::GolemRune) != has(Quest::KillGolemDark) ||
                shown(7) != (loot != 0) || shown(8) != (golem != 0))
            {
                return false;
            }
            return (id == Heinrich && has(Quest::TalkWithHeinrich) && !has(Quest::KillGolemDark)) ||
                   (id == Golem && has(Quest::GolemRune));
        }
        if (level == 2)
        {
            if (!id)
            {
                return !has(Quest::FreedHeinrich) && !has(Quest::TowerRune) && seen.empty() &&
                       (!has(Quest::GolemRune) || has(Quest::KillGolemDark));
            }
            return id >= 4089 && id <= 4103 && (id != 4095 || has(Quest::TowerRune)) &&
                   (id != 4102 || player.canSaveAt("runes"));
        }
        if (!player.canOpenCastleGate(PlayerInfo::FireHallExit))
        {
            return false;
        }
        if (!id)
        {
            return !has(Quest::PulledLever) && !has(Quest::FinalRune) && seen.empty();
        }
        if (id == 6418) // Fork before the two mountain routes.
        {
            return true;
        }
        // 6372 is the retry landing for the king. It is never a disk checkpoint.
        return id >= 6373 && id <= 6387 &&
               ((id != 6378 && id != 6379) || player.canSaveAt("lever")) &&
               (id < 6384 || player.canSaveAt("rune"));
    }

    enum class ProgressFields { All, Persistent };

    std::string progress(const PlayerInfo& player, ProgressFields fields)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        // Change the format version if the quest or choice order changes.
        for (const auto& quest : player.mQuests)
        {
            // A castle retry resets this flag. The tower rune records the win.
            if (fields == ProgressFields::Persistent &&
                quest.first == Quest::FightTower)
            {
                continue;
            }
            out << quest.second;
        }
        for (const auto& choice : player.mChosenSolution)
        {
            out << ' ' << choice.second;
        }
        out << ' ' << player.mShowedDialogs.size();
        for (auto dialog : player.mShowedDialogs)
        {
            out << ' ' << dialog;
        }
        return out.str();
    }

    std::string encode(const PlayerInfo& player, int id)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << "TIMLE1 " << player.getLevelNumber() << ' ' << id << ' ' << player.mLivesCount << ' '
            << progress(player, ProgressFields::All);

        // Detect accidental changes even when the new value is a valid checkpoint.
        std::uint32_t checksum = 2166136261u;
        for (unsigned char byte : out.str())
        {
            checksum = (checksum ^ byte) * 16777619u;
        }
        out << ' ' << checksum << '\n';
        return out.str();
    }

    bool decode(const std::string& bytes, PlayerInfo& result)
    {
        std::istringstream input(bytes);
        input.imbue(std::locale::classic());
        std::string version, quests;
        std::size_t level, dialogs;
        if (!(input >> version >> level >> result.mCheckpoint >> result.mLivesCount >> quests) ||
            version != "TIMLE1" || quests.size() != result.mQuests.size())
        {
            return false;
        }
        result.setLevelNumber(level);
        std::size_t index = 0;
        for (auto& quest : result.mQuests)
        {
            quest.second = quests[index++] == '1';
        }
        for (auto& choice : result.mChosenSolution)
        {
            if (!(input >> choice.second))
            {
                return false;
            }
        }
        if (!(input >> dialogs) || dialogs > PlayerInfo::Ending)
        {
            return false;
        }
        result.mShowedDialogs.resize(dialogs);
        for (auto& dialog : result.mShowedDialogs)
        {
            if (!(input >> dialog))
            {
                return false;
            }
        }
        // Require the complete canonical record, including the checksum and final newline.
        return validProgress(result, result.mCheckpoint) && encode(result, result.mCheckpoint) == bytes;
    }
}

fs::path playerFile()
{
#ifdef TIMLE_DEVELOPER
    return {};
#else
    fs::path directory;
#ifdef _MSC_VER
    wchar_t* local = nullptr;
    if (_wdupenv_s(&local, nullptr, L"LOCALAPPDATA") == 0 && local)
    {
        const std::unique_ptr<wchar_t, decltype(&std::free)> path(local, &std::free);
        directory = path.get();
    }
#elif defined(_WIN32)
    if (const auto* local = _wgetenv(L"LOCALAPPDATA"))
    {
        directory = local;
    }
#else
    if (const auto* data = std::getenv("XDG_DATA_HOME"))
    {
        directory = data;
    }
    if (!directory.is_absolute())
    {
        if (const auto* home = std::getenv("HOME"))
        {
            directory = fs::path(home) / ".local" / "share";
        }
    }
#endif
    return directory.is_absolute() ? directory / "TIMLE" / "checkpoint" : fs::path{};
#endif
}

Visits::Visits(fs::path file, PlayerInfo& player)
: _file(std::move(file))
, _player(player)
, _respawnMarker(player.mCheckpoint)
, _savedProgress(progress(player, ProgressFields::Persistent))
{
}

void Visits::respawn()
{
    // The automatic return is not a new visit, even after a dialog or a fight.
    _contact = _respawnMarker;
}

void Visits::update(int contact)
{
    const int previous = std::exchange(_contact, contact);
    if (!contact || contact == previous)
    {
        return;
    }

    // A disk failure does not move the in-memory respawn back to the previous save.
    _respawnMarker = contact;
    auto current = progress(_player, ProgressFields::Persistent);
    if (contact == _player.mCheckpoint && current == _savedProgress)
    {
        return;
    }
    if (save(_file, _player, contact))
    {
        _player.mCheckpoint = contact;
        _savedProgress = std::move(current);
    }
}

static bool replaceFile(const fs::path& file, const std::string& bytes)
{
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    if (error)
    {
        return false;
    }
    auto temporary = file;
    temporary += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
#ifdef _MSC_VER
    std::FILE* output = nullptr;
    _wfopen_s(&output, temporary.c_str(), L"wbx");
#elif defined(_WIN32)
    auto* output = _wfopen(temporary.c_str(), L"wbx");
#else
    auto* output = std::fopen(temporary.c_str(), "wbx");
#endif
    if (!output)
    {
        return false;
    }
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), output) == bytes.size();
    if (std::fclose(output) == 0 && written)
    {
        fs::rename(temporary, file, error);
        if (!error)
        {
            return true;
        }
    }
    fs::remove(temporary, error);
    return false;
}

bool save(const fs::path& file, const PlayerInfo& player, int id)
{
    if (player.mCanRessurect || player.mDoTransit || player.mNeedTransit ||
        player.mDialogNumber || player.getGameStatus() != PlayerInfo::GameStatus::GameRunning ||
        !validProgress(player, id))
    {
        return false;
    }
    if (file.empty() || !replaceFile(file, encode(player, id)))
    {
        std::cerr << "Could not save level " << player.getLevelNumber() << " at checkpoint " << id << ".\n";
        return false;
    }
    return true;
}

bool load(const fs::path& file, PlayerInfo& player)
{
    std::error_code error;
    if (file.empty() || !fs::is_regular_file(fs::symlink_status(file, error)))
    {
        return false;
    }
    std::ifstream input(file, std::ios::binary);
    char bytes[512];
    input.read(bytes, sizeof(bytes));
    PlayerInfo saved;
    if (!input.eof() || input.bad() ||
        !decode(std::string(bytes, static_cast<std::size_t>(input.gcount())), saved))
    {
        return false;
    }

    player.resetData();
    player.setLevelNumber(saved.getLevelNumber());
    player.mCheckpoint = saved.mCheckpoint;
    player.mLivesCount = saved.mLivesCount;
    player.mQuests = std::move(saved.mQuests);
    player.mChosenSolution = std::move(saved.mChosenSolution);
    player.mShowedDialogs = std::move(saved.mShowedDialogs);
    if (player.getLevelNumber() == 1)
    {
        player.mLastSavePoint = player.mCheckpoint == Heinrich ? PlayerInfo::AfterHeinrich : PlayerInfo::AfterGolem;
    }
    return true;
}

bool clear(const fs::path& file)
{
    if (file.empty())
    {
        return false;
    }
    std::error_code error;
    const auto status = fs::symlink_status(file, error);
    if (status.type() == fs::file_type::not_found)
    {
        return true;
    }
    if (!fs::is_regular_file(status))
    {
        return false;
    }
    fs::remove(file, error);
    return !error;
}
}
