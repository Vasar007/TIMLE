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
#include "replay_revision.hpp"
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
                    if (level)
                    {
                        throw std::invalid_argument("Duplicate --expect-level.");
                    }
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
        for (const auto* path : {"Levels/Level1.tmx", "Levels/Level2.tmx", "Levels/Level3.tmx"})
        {
            std::ifstream file(utils::dataPath(path), std::ios::binary);
            if (!file)
            {
                throw std::runtime_error(std::string("Cannot open ") + utils::dataPath(path));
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

    void describe(std::ostream& row, std::uint64_t tick, const PlayerInfo& player, StateStack& states)
    {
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
    }

    std::string snapshot(std::uint64_t tick, const PlayerInfo& player,
                         StateStack& states, const GameInput& input)
    {
        std::ostringstream row;
        describe(row, tick, player, states);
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

    void keepKeys(GameInput& input)
    {
        input.events.erase(std::remove_if(input.events.begin(), input.events.end(),
            [](const sf::Event& event)
            {
                return (event.type != sf::Event::KeyPressed && event.type != sf::Event::KeyReleased) ||
                       event.key.code == sf::Keyboard::Unknown;
            }), input.events.end());
    }

    std::runtime_error mismatch(const fs::path& output, std::uint64_t tick,
                                const std::string& build, const std::string& expected,
                                const std::string& actual)
    {
        auto diff = openOutput(output / "difference.txt");
        diff << "First difference at tick " << tick
             << "\nRecorded build " << build << "\nCurrent build " << TIMLE_REVISION
             << "\nExpected " << expected
             << "\nActual   " << actual << '\n';
        diff.close();
        return std::runtime_error("Replay differs at tick " + std::to_string(tick));
    }
}

replay::Recording::Recording(const fs::path& output, std::uint32_t seed, sf::Int64 step,
                             const std::string& scene, const std::string& mapIds)
{
    if (!fs::create_directories(output))
    {
        throw std::runtime_error("Choose a new directory for the recording.");
    }
    _meta = openOutput(output / "run.txt");
    _meta << mapIds << "\nbuild=" << TIMLE_REVISION << "\nseed=" << seed
          << "\nstep_us=" << step << "\nscene=" << scene << '\n';
    _meta.flush();
    _input = openOutput(output / "input.txt");
    _trace = openOutput(output / "trace.txt");
    writeHeader(_input, seed);
}

void replay::Recording::writeInput(const GameInput& input, bool live)
{
    writeFrame(_input, input);
    if (live)
    {
        _input.flush();
    }
}

std::string replay::Recording::writeState(std::uint64_t tick, const PlayerInfo& player,
                                           StateStack& states, const GameInput& input, bool live)
{
    auto actual = snapshot(tick, player, states, input);
    _trace << actual << '\n';
    if (live)
    {
        _trace.flush();
    }
    return actual;
}

void replay::Recording::finish(std::uint64_t ticks)
{
    _trace.close();
    _input.close();
    _meta << "ticks=" << ticks << '\n';
    _meta.close();
}

void Application::startScene(const replay::Scene& scene)
{
    _playerInfo.scene = scene;
    scene.start(_playerInfo);
    _stateStack.clearStates();
    _stateStack.pushState(States::ID::Loading);
    advance({});
}

void Application::printStatus()
{
    std::ostringstream row;
    describe(row, _tick, _playerInfo, _stateStack);
    std::cout << row.str() << " seed=" << _seed << " scene=" << _selectedScene
              << " assisted=" << _assisted << " paused=" << _console.paused << std::endl;
}

void Application::beginCapture(const std::string& directory)
{
    _capture.emplace(directory, _seed, TimePerFrame.asMicroseconds(), _selectedScene, maps());
    _console.recording = true;
    _console.close();
    _console.paused = false;
}

void Application::advanceLive(GameInput input)
{
    const bool closing = std::any_of(input.events.begin(), input.events.end(), [this](const auto& event)
    {
        return _capture ? stop(event) : event.type == sf::Event::Closed;
    });
    if (closing)
    {
        if (_capture)
        {
            if (!_tick)
            {
                throw std::runtime_error("The recording stopped before the first tick.");
            }
            _capture->finish(_tick);
        }
        _window.close();
        return;
    }

    // Let the loader publish its world even when the console holds tick zero.
    if (_stateStack.top() == States::ID::Loading)
    {
        if (!_capture && !_console.frozen())
        {
            advance(input);
        }
        else if (_focused)
        {
            advance({});
            if (_console.frozen() && _stateStack.top() == States::ID::Game)
            {
                _console.reply(status());
            }
        }
        return;
    }
    if (_console.frozen() || (_capture && !_focused))
    {
        return;
    }
    if (_capture)
    {
        keepKeys(input);
        _capture->writeInput(input, true);
    }
    advance(input);
    if (_focused)
    {
        ++_tick;
    }
    if (_capture)
    {
        _capture->writeState(_tick, _playerInfo, _stateStack, input, true);
        if (!_window.isOpen())
        {
            _capture->finish(_tick);
        }
    }
}

void Application::runReplay(int argc, char** argv)
{
    Options options(argc, argv);
    std::ifstream source;
    std::ifstream expected;
    std::optional<replay::Tape> tape;
    std::uint32_t seed;
    std::string recordedBuild;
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
            recordedBuild = readField(meta, "build");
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
    std::optional<replay::Scene> scene;
    if (!options.scene.empty())
    {
        if (options.level)
        {
            throw std::invalid_argument("An isolated scene cannot prove campaign progress.");
        }
        scene.emplace(options.scene);
    }
    replay::Recording recording(options.output, seed, TimePerFrame.asMicroseconds(), options.scene, mapIds);
    utils::seedRandom(seed);

    std::ofstream profile;
    if (options.profile)
    {
        profile = openOutput(options.output / "profile.csv");
        profile << "tick,update_us,render_us\n";
    }

    Application app;
    app._stateStack.startTrace();
    if (scene)
    {
        app.startScene(*scene);
    }

    app._verticalSync = false;
    app._window.setVerticalSyncEnabled(false);
    if (options.record)
    {
        app._console.recording = true;
        app._focused = app._window.hasFocus();
    }
    const bool realTime = options.watch || options.record;
    std::uint64_t tick = 0;
    bool reached = false;
    GameInput input;
    while (app._window.isOpen())
    {
        if (recordedTicks && tick == *recordedTicks)
        {
            if (tape->next(input))
            {
                throw std::runtime_error("Input continues after the last recorded tick.");
            }
            break;
        }
        sf::Clock frame;
        const bool loading = app._stateStack.top() == States::ID::Loading;
        if (options.record)
        {
            input = app.readInput();
            if (std::any_of(input.events.begin(), input.events.end(), stop))
            {
                break;
            }
            if (!app._focused)
            {
                app.drawFrame();
                app._window.display();
                sf::sleep(TimePerFrame);
                continue;
            }
            keepKeys(input);
        }
        else
        {
            sf::Event event{};
            while (app._window.pollEvent(event))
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
            app.advance({});
            if (realTime)
            {
                app.drawFrame();
                app._window.display();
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
        recording.writeInput(input, options.record);
        sf::Clock timer;
        app.advance(input);
        const auto updateTime = timer.restart();
        const auto actual = recording.writeState(tick, app._playerInfo, app._stateStack, input, options.record);
        if (app._stateStack.top() == States::ID::Game && options.level == app._playerInfo.getLevelNumber())
        {
            reached = true;
        }

        std::string reference;
        const bool different = options.compare &&
                               (!std::getline(expected, reference) || actual != reference);
        std::optional<std::runtime_error> difference;
        if (different)
        {
            difference = mismatch(options.output, tick, recordedBuild, reference, actual);
        }
        const bool save = options.frames.erase(tick) || different;
        if (app._window.isOpen() && (realTime || options.profile || save))
        {
            timer.restart();
            app.drawFrame();
            const auto drawTime = timer.restart();
            if (save)
            {
                capture(app._window, options.output / ("frame-" + std::to_string(tick) + ".png"));
                timer.restart();
            }
            app._window.display();
            if (options.profile)
            {
                profile << tick << ',' << updateTime.asMicroseconds() << ','
                        << (drawTime + timer.getElapsedTime()).asMicroseconds() << '\n';
            }
        }
        if (difference)
        {
            throw *difference;
        }
        if (save && !app._window.isOpen())
        {
            throw std::runtime_error("Cannot capture a closed window.");
        }
        if (realTime)
        {
            sf::sleep(TimePerFrame - frame.getElapsedTime());
        }
    }

    std::string extra;
    if (options.compare && std::getline(expected, extra))
    {
        throw mismatch(options.output, tick + 1, recordedBuild, extra, "end of input");
    }
    if (!app._window.isOpen() && tape && tape->next(input))
    {
        throw std::runtime_error("Input continues after the game closed.");
    }
    if (recordedTicks && *recordedTicks != tick)
    {
        throw mismatch(options.output, tick + 1, recordedBuild, std::to_string(*recordedTicks) + " ticks",
                 std::to_string(tick) + " ticks");
    }
    if (!tick || !options.frames.empty() || (options.level && !reached))
    {
        throw std::runtime_error("The run ended before the requested tick or level.");
    }
    if (options.profile)
    {
        profile.close();
    }
    recording.finish(tick);
    std::cout << "Finished " << tick << " ticks at level " << app._playerInfo.getLevelNumber() << ".\n";
}
