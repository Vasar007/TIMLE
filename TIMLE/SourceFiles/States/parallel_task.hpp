#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <vector>

#include "Mechanics/resource_identifiers.hpp"


class level;

class ParallelTask
{
    public:
        struct Job
        {
            std::function<void()> decode;
            std::function<void()> publish;
        };

        ParallelTask(Job map, std::vector<Job> media);
        ParallelTask(TextureHolder& textures, SoundBufferHolder& sounds,
                     std::size_t levelNumber, std::unique_ptr<level>& destination);

#ifdef TIMLE_DEVELOPER
        static std::unique_ptr<level> sceneMap(std::size_t number);
#endif
        bool update();
        float getCompletion() const;

    private:
        void startBatch();

        Job _map;
        std::vector<Job> _media;
        std::atomic<std::size_t> _decoded{0};
        std::size_t _published = 0;
        std::size_t _batchEnd = 0;
        bool _started = false;

        // Futures from launch::async join before the jobs and counters are destroyed.
        std::future<void> _mapWorker;
        std::future<void> _mediaWorker;
};
