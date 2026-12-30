#pragma once

#include <filesystem>
#include <string>

class PlayerInfo;

namespace checkpoints
{
    // Zero denotes a level entrance. The later maps use Tiled object IDs.
    constexpr int Heinrich = 1;
    constexpr int Golem = 2;

    std::filesystem::path playerFile();
    bool save(const std::filesystem::path& file, const PlayerInfo& player, int id);
    bool load(const std::filesystem::path& file, PlayerInfo& player);
    bool clear(const std::filesystem::path& file);

    class Visits
    {
    public:
        Visits(std::filesystem::path file, PlayerInfo& player);
        void respawn();
        void update(int contact);

    private:
        std::filesystem::path _file;
        PlayerInfo& _player;
        int _contact = 0;
        int _respawnMarker;
        std::string _savedProgress;
    };
}
