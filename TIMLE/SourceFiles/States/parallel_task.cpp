#include "States/parallel_task.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

#include <SFML/Audio/InputSoundFile.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

#include "Interface/level.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Utils/utility.hpp"


namespace
{
    struct TextureFile
    {
        Textures::ID id;
        const char* path;
    };

    constexpr TextureFile files[] = {
        {Textures::ID::Archer, "Media/Textures/Player/male_lightT.png"},
        {Textures::ID::Swordsman, "Media/Textures/Player/male_heavy.png"},
        {Textures::ID::Ghost, "Media/Textures/Enemies/Ghost.png"},
        {Textures::ID::GhostDeath, "Media/Textures/Enemies/Lightning.png"},
        {Textures::ID::Golem, "Media/Textures/Enemies/GolemWalk.png"},
        {Textures::ID::GolemAttack, "Media/Textures/Enemies/GolemAtk.png"},
        {Textures::ID::GolemDeath, "Media/Textures/Enemies/GolemDie.png"},
        {Textures::ID::GolemDark, "Media/Textures/Enemies/GolemDarkWalk.png"},
        {Textures::ID::GolemDarkAttack, "Media/Textures/Enemies/GolemDarkAtk.png"},
        {Textures::ID::GolemDarkDeath, "Media/Textures/Enemies/GolemDarkDie.png"},
        {Textures::ID::DarkSoldier, "Media/Textures/Enemies/DarkSoldier.png"},
        {Textures::ID::Goblin, "Media/Textures/Enemies/GoblinSword.png"},
        {Textures::ID::MinotaurMage, "Media/Textures/Enemies/MinotaurMage.png"},
        {Textures::ID::Dwarf, "Media/Textures/Enemies/Dwarves.png"},
        {Textures::ID::Shadow, "Media/Textures/Enemies/Shadow.png"},
        {Textures::ID::Tentacle, "Media/Textures/Enemies/Tentacles.png"},
        {Textures::ID::DarkArcher, "Media/Textures/Enemies/DarkArcher.png"},
        {Textures::ID::Bullet, "Media/Textures/Projectiles/MageBullet.png"},
        {Textures::ID::Fire, "Media/Textures/Projectiles/Fire01.png"},
        {Textures::ID::MagicArrow, "Media/Textures/Projectiles/MagicArrow.png"},
        {Textures::ID::MovingPlatform, "Media/Textures/Objects/MovingPlatformCastle.png"},
        {Textures::ID::Quest, "Media/Textures/Interface/missionbg.jpg"},
        {Textures::ID::HealthBar, "Media/Textures/Interface/RedBar.png"},
        {Textures::ID::ManaBar, "Media/Textures/Interface/BlueBar.png"},
        {Textures::ID::EmptyBar, "Media/Textures/Interface/EmptyBar.png"},
        {Textures::ID::BossBar, "Media/Textures/Interface/HealthBar.png"},
        {Textures::ID::RockDirt, "Media/Textures/Objects/FallStoneDirt.png"},
        {Textures::ID::RockCastle, "Media/Textures/Objects/FallingStoneCastle.png"},
        {Textures::ID::RockCristal, "Media/Textures/Objects/FallingStoneCristal.png"},
        {Textures::ID::RockDarkStone, "Media/Textures/Objects/FallingStoneDarkRock.png"},
        {Textures::ID::RockHellStone, "Media/Textures/Objects/FallingStoneHellRock.png"},
        {Textures::ID::GateDirt, "Media/Textures/Objects/GateDirt.png"},
        {Textures::ID::GateCristal, "Media/Textures/Objects/GateCristal.png"},
        {Textures::ID::GateDarkRock, "Media/Textures/Objects/GateDarkRock.png"},
        {Textures::ID::GateHellRock, "Media/Textures/Objects/GateHellRock.png"},
        {Textures::ID::GateWood, "Media/Textures/Objects/GateWood.png"},
        {Textures::ID::Knight, "Media/Textures/Objects/Knights.png"},
        {Textures::ID::Bloodsplat, "Media/Textures/Effects/Bloodsplat.png"},
    };

    const char* mapPath(std::size_t number)
    {
        switch (number)
        {
            case 1: return "Levels/Level1.tmx";
            case 2: return "Levels/Level2.tmx";
            case 3: return "Levels/Level3.tmx";
            case 4: return "Levels/test_map.tmx";
            case 5: return "Levels/supertest_map.tmx";
            default: throw std::invalid_argument("Unknown level " + std::to_string(number));
        }
    }

    ParallelTask::Job mapJob(std::size_t number, std::unique_ptr<level>& destination)
    {
        const auto path = utils::dataPath(mapPath(number));
        auto data = std::make_shared<std::string>();
        return {
            [data, path]
            {
                std::ifstream input(path, std::ios::binary | std::ios::ate);
                const auto size = input.tellg();
                if (size < 0)
                {
                    throw std::runtime_error(std::string("Failed to load ") + path);
                }
                if (size == 0)
                {
                    throw std::runtime_error(std::string("Failed to load ") + path + ". The file is empty.");
                }
                data->resize(static_cast<std::size_t>(size));
                if (!input.seekg(0).read(data->data(), size))
                {
                    throw std::runtime_error(std::string("Failed to read ") + path);
                }
            },
            [data, path, number, &destination]
            {
                TiXmlDocument document(path.c_str());
                document.Parse(data->c_str());
                // TinyXML owns its values now. Release the file before building the layers.
                std::string{}.swap(*data);
                if (document.Error())
                {
                    throw std::runtime_error(std::string("Failed to build ") + path + ". " + document.ErrorDesc());
                }
                auto result = std::make_unique<level>();
                if (!result->load_from_document(document, utils::dataPath("Levels/")))
                {
                    throw std::runtime_error(std::string("Failed to build ") + path);
                }
                result->level_number = number;
                destination = std::move(result);
            }
        };
    }

    ParallelTask::Job textureJob(TextureFile file, TextureHolder& textures)
    {
        auto image = std::make_shared<sf::Image>();
        return {
            [image, file]
            {
                if (!image->loadFromFile(utils::dataPath(file.path)))
                {
                    throw std::runtime_error(std::string("Failed to load ") + utils::dataPath(file.path));
                }
            },
            [image, file, &textures]
            {
                auto texture = std::make_unique<sf::Texture>();
                if (!texture->loadFromImage(*image))
                {
                    throw std::runtime_error(std::string("Failed to upload ") + utils::dataPath(file.path));
                }
                textures.insertResource(file.id, std::move(texture));
            }
        };
    }

    struct AudioData
    {
        std::vector<sf::Int16> samples;
        unsigned int channels;
        unsigned int rate;
    };

    ParallelTask::Job soundJob(SoundBufferHolder& sounds)
    {
        static constexpr auto path = "Media/Sounds/firebol3.ogg";
        auto data = std::make_shared<AudioData>();
        return {
            [data]
            {
                sf::InputSoundFile input;
                if (!input.openFromFile(utils::dataPath(path)) || !input.getSampleCount())
                {
                    throw std::runtime_error(std::string("Failed to load ") + utils::dataPath(path));
                }
                data->channels = input.getChannelCount();
                data->rate = input.getSampleRate();
                data->samples.resize(input.getSampleCount());
                if (input.read(data->samples.data(), data->samples.size()) != data->samples.size())
                {
                    throw std::runtime_error(std::string("Failed to read ") + utils::dataPath(path));
                }
            },
            [data, &sounds]
            {
                auto buffer = std::make_unique<sf::SoundBuffer>();
                if (!buffer->loadFromSamples(data->samples.data(), data->samples.size(),
                                             data->channels, data->rate))
                {
                    throw std::runtime_error(std::string("Failed to upload ") + utils::dataPath(path));
                }
                sounds.insertResource(Sounds::ID::Bullet, std::move(buffer));
            }
        };
    }

    std::vector<ParallelTask::Job> mediaJobs(TextureHolder& textures, SoundBufferHolder& sounds)
    {
        std::vector<ParallelTask::Job> jobs;
        for (const auto& file : files)
        {
            if (!textures.contains(file.id))
            {
                jobs.push_back(textureJob(file, textures));
            }
        }
        if (!sounds.contains(Sounds::ID::Bullet))
        {
            jobs.push_back(soundJob(sounds));
        }
        return jobs;
    }

    bool ready(std::future<void>& worker)
    {
        return worker.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
    }
}

#ifdef TIMLE_DEVELOPER
std::unique_ptr<level> ParallelTask::sceneMap(std::size_t number)
{
    // Reject invalid console starts before replacing the current world.
    std::unique_ptr<level> map;
    auto job = mapJob(number, map);
    job.decode();
    job.publish();
    return map;
}
#endif

ParallelTask::ParallelTask(TextureHolder& textures, SoundBufferHolder& sounds,
                           std::size_t levelNumber, std::unique_ptr<level>& destination)
: ParallelTask(mapJob(levelNumber, destination), mediaJobs(textures, sounds))
{
}

ParallelTask::ParallelTask(Job map, std::vector<Job> media)
: _map(std::move(map))
, _media(std::move(media))
{
}

void ParallelTask::startBatch()
{
    // Keep SFML decoders on one worker. SFML 2 shares its error stream.
    constexpr std::size_t batchSize = 8;
    _batchEnd = std::min(_published + batchSize, _media.size());
    _mediaWorker = std::async(std::launch::async, [this, first = _published, last = _batchEnd]
    {
        for (auto i = first; i < last; ++i)
        {
            _media[i].decode();
            ++_decoded;
        }
    });
}

bool ParallelTask::update()
{
    if (!_started)
    {
        _started = true;
        _mapWorker = std::async(std::launch::async, [this]
        {
            _map.decode();
            ++_decoded;
        });
        if (!_media.empty())
        {
            startBatch();
        }
        // The input that opened this state must still record a loading tick.
        return false;
    }

    if (_mapWorker.valid() && ready(_mapWorker))
    {
        _mapWorker.get();
    }
    if (_mediaWorker.valid() && ready(_mediaWorker))
    {
        _mediaWorker.get();
        while (_published < _batchEnd)
        {
            _media[_published].publish();
            _media[_published] = {};
            ++_published;
        }
        if (_published < _media.size())
        {
            startBatch();
        }
    }
    if (_mapWorker.valid() || _mediaWorker.valid())
    {
        return false;
    }

    if (_published == _media.size())
    {
        _map.publish();
        _map = {};
        ++_published;
    }
    return true;
}

float ParallelTask::getCompletion() const
{
    const auto steps = 2 * (_media.size() + 1);
    return static_cast<float>(_decoded.load() + _published) / static_cast<float>(steps);
}
