#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include <SFML/System/Sleep.hpp>

#include "Mechanics/application.hpp"
#include "Replay/tape.hpp"
#include "Utils/utility.hpp"


namespace
{
    namespace fs = std::filesystem;

    template <class T = unsigned int>
    T number(std::string_view value)
    {
        T result = 0;
        const auto end = value.data() + value.size();
        const auto read = std::from_chars(value.data(), end, result);
        if (read.ec != std::errc{} || read.ptr != end)
        {
            throw std::invalid_argument("Expected an unsigned integer, got " + std::string(value));
        }
        return result;
    }

    struct Options
    {
        Options(int argc, char** argv)
        {
            const std::string_view mode = argv[1];
            record = mode == "--record";
            watch = mode == "--watch";
            profile = mode == "--profile";
            compare = mode == "--replay" || watch || profile;
            if (argc < 4 || !(record || compare || mode == "--play"))
            {
                throw std::invalid_argument(
                    "Use --record SEED OUT, --play SCRIPT OUT, or --replay|--watch|--profile RUN OUT. "
                    "Options include --capture TICK, --scene LOCATION and --expect-level N.");
            }
            source = argv[2];
            output = argv[3];
            for (int i = 4; i < argc; i += 2)
            {
                const std::string_view option = argv[i];
                if (option == "--scene" && i + 1 < argc && !compare && scene.empty())
                {
                    scene = argv[i + 1];
                    if (scene.empty())
                    {
                        throw std::invalid_argument("Provide a scene location.");
                    }
                    continue;
                }
                if (i + 1 == argc || (option != "--capture" && option != "--expect-level"))
                {
                    throw std::invalid_argument("Unknown or incomplete option " + std::string(option));
                }
                const auto n = number(argv[i + 1]);
                if (n == 0)
                {
                    throw std::invalid_argument("Tick and level numbers start at 1.");
                }
                if (option == "--capture")
                {
                    frames.insert(n);
                }
                else
                {
                    level = n;
                }
            }
        }

        bool record;
        bool watch;
        bool profile;
        bool compare;
        std::string scene;
        fs::path source;
        fs::path output;
        std::set<std::uint64_t> frames;
        std::optional<unsigned int> level;
    };

    std::ifstream openInput(const fs::path& path)
    {
        std::ifstream file(path);
        if (!file)
        {
            throw std::runtime_error("Cannot open " + path.string());
        }
        file.exceptions(std::ios::badbit);
        return file;
    }

    std::ofstream openOutput(const fs::path& path)
    {
        std::ofstream file(path);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        return file;
    }

    std::string readField(std::istream& source, const std::string& field)
    {
        std::string line;
        if (!std::getline(source, line) || line.find(field + '=') != 0)
        {
            throw std::runtime_error("Missing field " + field + " in run.txt.");
        }
        return line.substr(field.size() + 1);
    }

    std::string maps()
    {
        std::ostringstream result;
        for (const auto* path : {"Levels/Level1.tmx", "Levels/Level2.tmx"})
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
            {
                throw std::runtime_error(std::string("Cannot open ") + path);
            }

            // FNV-1a identifies the raw map bytes, including line endings.
            std::uint64_t hash = 14695981039346656037ULL;
            char block[16384];
            file.exceptions(std::ios::badbit);
            while (file.read(block, sizeof block) || file.gcount() > 0)
            {
                for (std::streamsize i = 0; i < file.gcount(); ++i)
                {
                    hash ^= static_cast<unsigned char>(block[i]);
                    hash *= 1099511628211ULL;
                }
            }
            result << path << '=' << std::hex << hash << ' ';
        }
        return result.str();
    }

    void capture(sf::RenderWindow& window, const fs::path& path)
    {
        sf::Texture frame;
        const auto size = window.getSize();
        if (!frame.create(size.x, size.y))
        {
            throw std::runtime_error("Cannot allocate the frame texture.");
        }
        frame.update(window);
        if (!frame.copyToImage().saveToFile(path.string()))
        {
            throw std::runtime_error("Cannot save " + path.string());
        }
    }

    std::string snapshot(std::uint64_t tick, const PlayerInfo& player,
                         const StateStack& states, const GameInput& input)
    {
        std::ostringstream row;
        row << std::setprecision(std::numeric_limits<float>::max_digits10);
        row << "tick=" << tick << " level=" << player.getLevelNumber()
            << " status=" << static_cast<int>(player.getGameStatus())
            << " lives=" << player.mLivesCount << " retry=" << player.mCanRessurect
            << " dialog=" << player.mDialogNumber << " quests=";
        for (const auto& quest : player.mQuests)
        {
            row << quest.second;
        }
        row << " choices=";
        for (const auto& choice : player.mChosenSolution)
        {
            row << choice.second << ',';
        }
        states.writeTrace(row);
        row << " input=";
        replay::writeFrame(row, input);
        auto line = row.str();
        if (line.back() == '\n')
        {
            line.pop_back();
        }
        return line;
    }

    bool stop(const sf::Event& event)
    {
        return event.type == sf::Event::Closed ||
               (event.type == sf::Event::KeyPressed && event.key.code == sf::Keyboard::F10);
    }

    void mismatch(const fs::path& output, std::uint64_t tick, const std::string& expected,
                  const std::string& actual)
    {
        auto diff = openOutput(output / "difference.txt");
        diff << "First difference at tick " << tick << "\nExpected " << expected
             << "\nActual   " << actual << '\n';
        diff.close();
        throw std::runtime_error("Replay differs at tick " + std::to_string(tick));
    }
}

void Application::runReplay(int argc, char** argv)
{
    Options options(argc, argv);
    std::ifstream source;
    std::ifstream expected;
    std::optional<replay::Tape> tape;
    std::uint32_t seed;
    std::optional<unsigned int> recordedSeed;
    std::optional<std::uint64_t> recordedTicks;
    const auto mapIds = maps();
    if (options.record)
    {
        seed = number(options.source.string());
    }
    else
    {
        if (options.compare)
        {
            auto meta = openInput(options.source / "run.txt");
            std::string recordedMaps;
            if (!std::getline(meta, recordedMaps) || recordedMaps != mapIds)
            {
                throw std::runtime_error("The recording uses different maps.");
            }
            readField(meta, "build");
            recordedSeed = number(readField(meta, "seed"));
            if (number(readField(meta, "step_us")) != TimePerFrame.asMicroseconds())
            {
                throw std::runtime_error("The recording uses a different time step.");
            }
            options.scene = readField(meta, "scene");
            recordedTicks = number<std::uint64_t>(readField(meta, "ticks"));
            expected = openInput(options.source / "trace.txt");
        }
        source = openInput(options.compare ? options.source / "input.txt" : options.source);
        tape.emplace(source);
        seed = tape->seed();
    }

    if (recordedSeed && *recordedSeed != seed)
    {
        throw std::runtime_error("The tape and recording use different seeds.");
    }
    if (!options.scene.empty())
    {
        if (options.level)
        {
            throw std::invalid_argument("An isolated scene cannot prove campaign progress.");
        }
        _playerInfo.scene.emplace(options.scene);
        _playerInfo.scene->start(_playerInfo);
        _stateStack.clearStates();
        _stateStack.pushState(States::ID::Loading);
        advance({});
    }
    if (!fs::create_directories(options.output))
    {
        throw std::runtime_error("Choose a new directory for the recording.");
    }
    auto meta = openOutput(options.output / "run.txt");
    meta << mapIds << "\nbuild=" << TIMLE_REVISION << "\nseed=" << seed
         << "\nstep_us=" << TimePerFrame.asMicroseconds() << "\nscene=" << options.scene << '\n';
    meta.flush();

    auto recording = openOutput(options.output / "input.txt");
    auto trace = openOutput(options.output / "trace.txt");
    replay::writeHeader(recording, seed);
    utils::seedRandom(seed);

    std::ofstream profile;
    if (options.profile)
    {
        profile = openOutput(options.output / "profile.csv");
        profile << "tick,update_us,render_us\n";
    }

    _window.setVerticalSyncEnabled(false);
    const bool realTime = options.watch || options.record;
    std::uint64_t tick = 0;
    bool reached = false;
    GameInput input;
    while (_window.isOpen())
    {
        sf::Clock frame;
        const bool loading = _stateStack.top() == States::ID::Loading;
        if (options.record && !loading)
        {
            input = readInput();
            if (std::any_of(input.events.begin(), input.events.end(), stop))
            {
                break;
            }
            input.events.erase(std::remove_if(input.events.begin(), input.events.end(),
                [](const sf::Event& event)
                {
                    return event.type != sf::Event::KeyPressed && event.type != sf::Event::KeyReleased;
                }), input.events.end());
        }
        else
        {
            sf::Event event{};
            while (_window.pollEvent(event))
            {
                if (stop(event))
                {
                    throw std::runtime_error("The run stopped before the last tick.");
                }
            }
        }

        // Real loading waits for the worker. It never advances the world or consumes tape input.
        if (loading)
        {
            advance({});
            if (realTime)
            {
                render();
            }
            sf::sleep(TimePerFrame);
            continue;
        }
        if (tape && !tape->next(input))
        {
            break;
        }

        if (tick == std::numeric_limits<std::uint64_t>::max())
        {
            throw std::runtime_error("The recording is too long.");
        }
        ++tick;
        replay::writeFrame(recording, input);
        sf::Clock timer;
        advance(input);
        const auto updateTime = timer.restart();
        const auto actual = snapshot(tick, _playerInfo, _stateStack, input);
        trace << actual << '\n';
        if (_stateStack.top() == States::ID::Game && options.level == _playerInfo.getLevelNumber())
        {
            reached = true;
        }

        std::string reference;
        const bool different = options.compare &&
                               (!std::getline(expected, reference) || actual != reference);
        if (!_window.isOpen() && options.frames.count(tick))
        {
            throw std::runtime_error("Cannot capture a closed window.");
        }
        const bool save = options.frames.erase(tick) || different;
        if (_window.isOpen() && (realTime || options.profile || save))
        {
            timer.restart();
            render();
            if (options.profile)
            {
                profile << tick << ',' << updateTime.asMicroseconds() << ','
                        << timer.getElapsedTime().asMicroseconds() << '\n';
            }
            if (save)
            {
                capture(_window, options.output / ("frame-" + std::to_string(tick) + ".png"));
            }
        }
        if (different)
        {
            mismatch(options.output, tick, reference, actual);
        }
        if (realTime)
        {
            sf::sleep(TimePerFrame - frame.getElapsedTime());
        }
    }

    std::string extra;
    if (options.compare && std::getline(expected, extra))
    {
        mismatch(options.output, tick + 1, extra, "end of input");
    }
    if (!_window.isOpen() && tape && tape->next(input))
    {
        throw std::runtime_error("Input continues after the game closed.");
    }
    if (recordedTicks && *recordedTicks != tick)
    {
        mismatch(options.output, tick + 1, std::to_string(*recordedTicks) + " ticks",
                 std::to_string(tick) + " ticks");
    }
    if (!tick || !options.frames.empty() || (options.level && !reached))
    {
        throw std::runtime_error("The run ended before the requested tick or level.");
    }
    trace.close();
    recording.close();
    if (options.profile)
    {
        profile.close();
    }
    meta << "ticks=" << tick << '\n';
    meta.close();
    std::cout << "Finished " << tick << " ticks at level " << _playerInfo.getLevelNumber() << ".\n";
}
