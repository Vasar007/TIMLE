#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "States/parallel_task.hpp"


namespace
{
    using namespace std::chrono_literals;

    void finish(ParallelTask& task)
    {
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!task.update())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                throw std::runtime_error("Loading did not finish");
            }
            std::this_thread::yield();
        }
    }
}

TEST_CASE("Loading overlaps two decoders and publishes each resource on the caller")
{
    const auto caller = std::this_thread::get_id();
    std::promise<std::thread::id> mapStarted;
    std::promise<std::thread::id> mediaStarted;
    auto mapThread = mapStarted.get_future();
    auto mediaThread = mediaStarted.get_future();
    std::promise<void> release;
    const auto gate = release.get_future().share();
    std::atomic<int> active{0};
    std::atomic<bool> exceededLimit{false};
    std::atomic<bool> wrongThread{false};
    std::vector<int> published;
    auto decode = [&](int id)
    {
        if (++active > 2)
        {
            exceededLimit = true;
        }
        if (id == 0 || id == 2)
        {
            (id == 0 ? mapStarted : mediaStarted).set_value(std::this_thread::get_id());
            if (gate.wait_for(5s) != std::future_status::ready)
            {
                throw std::runtime_error("The decoders could not run together");
            }
        }
        --active;
    };
    auto job = [&](int id) -> ParallelTask::Job
    {
        return {
            [&, id] { decode(id); },
            [&, id]
            {
                if (std::this_thread::get_id() != caller)
                {
                    wrongThread = true;
                    return;
                }
                published.push_back(id);
            }
        };
    };

    std::vector<ParallelTask::Job> media;
    for (int id = 1; id < 20; ++id)
    {
        media.push_back(job(id));
    }
    ParallelTask task(job(0), std::move(media));
    CHECK(task.getCompletion() == 0.f);
    REQUIRE_FALSE(task.update());
    REQUIRE(mapThread.wait_for(5s) == std::future_status::ready);
    REQUIRE(mediaThread.wait_for(5s) == std::future_status::ready);
    const auto mapId = mapThread.get();
    const auto mediaId = mediaThread.get();
    CHECK(mapId != caller);
    CHECK(mediaId != caller);
    CHECK(mapId != mediaId);
    CHECK(active.load() == 2);
    CHECK_FALSE(task.update());
    CHECK(task.getCompletion() == 1.f / 40.f);
    CHECK(published.empty());
    release.set_value();

    finish(task);
    CHECK_FALSE(exceededLimit.load());
    CHECK_FALSE(wrongThread.load());
    CHECK(task.getCompletion() == 1.f);
    REQUIRE(published.size() == 20);
    for (int id = 1; id < 20; ++id)
    {
        CHECK(published[id - 1] == id);
    }
    CHECK(published.back() == 0);
}

TEST_CASE("Closing the loader waits for a running decoder")
{
    std::promise<void> decoding;
    std::promise<void> release;
    auto gate = release.get_future();
    std::atomic<bool> finished{false};
    ParallelTask::Job map{[&]
    {
        decoding.set_value();
        finished = gate.wait_for(5s) == std::future_status::ready;
    }, [] {}};
    auto task = std::make_unique<ParallelTask>(std::move(map), std::vector<ParallelTask::Job>{});
    REQUIRE_FALSE(task->update());
    REQUIRE(decoding.get_future().wait_for(5s) == std::future_status::ready);

    std::promise<void> closing;
    auto closed = std::async(std::launch::async, [&]
    {
        closing.set_value();
        task.reset();
        return finished.load();
    });
    REQUIRE(closing.get_future().wait_for(5s) == std::future_status::ready);
    CHECK(closed.wait_for(25ms) == std::future_status::timeout);
    release.set_value();
    CHECK(closed.get());
}

TEST_CASE("A cached load still enters Loading and prepares the new map")
{
    int map = 0;
    for (int number : {1, 2, 1})
    {
        int decoded = 0;
        ParallelTask task({[&] { decoded = number; }, [&] { map = decoded; }}, {});
        CHECK_FALSE(task.update());
        CHECK(task.getCompletion() < 1.f);
        finish(task);
        CHECK(map == number);
        CHECK(task.getCompletion() == 1.f);
    }
}

TEST_CASE("Failed loads reach the caller without publishing the level")
{
    bool published = false;
    auto fail = [] { throw std::runtime_error("Missing resource"); };
    ParallelTask::Job map{[] {}, [&] { published = true; }};
    std::vector<ParallelTask::Job> media;
    SECTION("Map decoder")
    {
        map.decode = fail;
    }
    SECTION("Media decoder")
    {
        media.push_back({fail, [&] { published = true; }});
    }
    SECTION("Texture upload")
    {
        media.push_back({[] {}, fail});
    }
    ParallelTask task(std::move(map), std::move(media));
    REQUIRE_THROWS_WITH(finish(task), "Missing resource");
    CHECK_FALSE(published);
    CHECK(task.getCompletion() < 1.f);
}
