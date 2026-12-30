#include <map>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "Mechanics/texts.hpp"
#include "TinyXML/tinyxml.h"


namespace
{
    using Catch::Matchers::ContainsSubstring;
    using Result = texts::Conversation::Result;
    using Solution = PlayerInfo::Solution;

    const texts::Catalog& shipped()
    {
        static const auto data = texts::Catalog::load(TIMLE_TEXTS_DIR);
        return data;
    }

    std::string utf8(const sf::String& value)
    {
        const auto bytes = value.toUtf8();
        return {bytes.begin(), bytes.end()};
    }

    struct Expected
    {
        const char* speaker;
        const char* text;
    };

    void expectLines(PlayerInfo& player, std::size_t trigger, std::size_t id,
                     std::initializer_list<Expected> expected)
    {
        CAPTURE(trigger, id);
        REQUIRE(shipped().select(player, trigger) == id);
        texts::Conversation conversation(shipped().dialog(player.getLevelNumber(), id));
        std::size_t index = 0;
        for (const auto& line : expected)
        {
            CAPTURE(index);
            if (index)
            {
                REQUIRE(conversation.advance(player, false) == Result::Line);
            }
            CHECK(conversation.lineNumber() == index);
            CHECK(utf8(conversation.line().name) == line.speaker);
            CHECK(utf8(conversation.line().text) == line.text);
            ++index;
        }
        CHECK(conversation.advance(player, false) == Result::End);
    }
}

TEST_CASE("The valley, knights, mechanism and pedestal keep their speakers and lines", "[texts]")
{
    PlayerInfo player;
    expectLines(player, 1, 1, {
        {"Повествование",
         "Зная, что силы Зла начнут наступление с Теневых Земель, находящихся за Чёрным Хребтом на "
         "дальнем востоке королевства, герой Стратклайда отправляется на Восточную долину, "
         "принявшую на себя основной удар во время Великой Войны десять лет назад."},
        {"Повествование",
         "За десять лет, конечно, местные леса восстановиться не успели, но вместо гиблого "
         "пустыря, напоминающего скорее мёртвую пустыню, сейчас это место представляло собой "
         "покрытые зеленью холмы и луга. И именно сюда сейчас прибыли первые порождения Тьмы."},
    });
    expectLines(player, 2, 2, {
        {"Сэр Освальд", "Проклятье..."},
        {"Арантир", "В чём проблема?"},
        {"Сэр Освальд", "Святой Дух, мои глаза не обманывают меня?!"},
        {"Арантир", "Нет, сэр рыцарь. Так что такое?"},
        {"Сэр Освальд", "Герой Стратклайда! Я уж начал думать, что всё пропало..."},
        {"Арантир", "..."},
        {"Сэр Освальд",
         "Прошу прощения, меня зовут сэр Освальд, я рыцарь ордена Священного Света. Вместе с моим "
         "давним товарищем - сэром Генрихом, мы отозвались на призыв короля действовать против сил "
         "Зла на востоке и вдвоём двинулись в эти места. Когда мы наткнулись на эту пещеру, Генрих "
         "решил заглянуть внутрь, мне сказал ждать снаружи."},
        {"Сэр Освальд",
         "Не успело пройти и нескольких секунд, как я услышал его удаляющийся крик и в этот момент "
         "прямо передо мной опустилась эта дверь... Я опасаюсь худшего. Я не хочу грузить вас "
         "чужими заботами, господин, да к тому же это моя вина, что я отпустил Генриха туда "
         "одного... но всё же я был бы вам благодарен, если бы вы смогли как-нибудь помочь...."},
        {"Арантир", "М-м... Возможно я смог бы что-нибудь сделать... А может и нет."},
    });
    expectLines(player, 3, 3, {
        {"Повествование",
         "На механизме вы видите причудиво закручивающееся углубление. Сюда бы подошло что-нибудь "
         "в форме шестиугольной звезды"},
    });
    expectLines(player, 4, 4, {
        {"Повествование", "На теле командира дворфов вы нашли странной формы камень в виде шестиугольной звезды"},
    });
    player.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM) = true;
    expectLines(player, 3, 5, {
        {"Повествование",
         "Вы вкладываете камень в разъём и он, крутясь и опускаясь, достигает дна механизма. Со "
         "стороны раздаётся звук отходящей каменной двери"},
    });
    expectLines(player, 6, 6, {
        {"Сэр Генрих", "Прочь, тёмные твари! Я буду биться до конца!"},
        {"Арантир", "Сэр Генрих?"},
        {"Сэр Генрих", "Откуда вы знаете моё имя, отродья Преисподней!?"},
        {"Арантир", "Сэр Освальд мне его сказал."},
        {"Сэр Генрих", "Освальд?"},
        {"Сэр Генрих", "Святые лики, да вы же Герой Стратклайда!"},
        {"Арантир", "Да-да, это я..."},
        {"Сэр Генрих",
         "Слава Святым, я спасён. Немного прошёл во тьму, оступился и упал на самое дно пещеры. "
         "Там стал отступать от приближающихся дворфов и гоблинов, а потом... А потом нескольких "
         "прирезал и вдруг тьма. Думал, что всё, дни мои сочтены."},
        {"Арантир", "Сэр Освальд ждёт вас наверху."},
        {"Сэр Генрих", "Благодарю вас, господин. Сейчас передохну немного и пойду наверх."},
        {"Арантир", "Ага..."},
    });
    expectLines(player, 9, 9, {
        {"Повествование",
         "Разобравшись с големом, вы смотрите на пьедестал с руной. Никаких ловушек вы не видите. "
         "Видимо, монстр был единственным стражем этой вещи."},
        {"Повествование",
         "Приблизившись к алтарю, вы протягиваете руку и аккуратно берёте руну. Вокруг не "
         "начинается землетрясение и не появляются толпы жутких тварей. Всё очень тихо. Однако вы "
         "чувствуете, что магический камень начинает придавать вам сил. Вероятно, это лишь "
         "второстепенный эффект, ведь стража для такой обычной зачарованной вещи уж вряд ли "
         "поставили бы."},
        {"Повествование",
         "Неожиданно возникшая вспышка света застаёт вас врасплох. «Ненавижу порталы, бл...» – "
         "всё, что вы успели крикнуть напоследок. И вдруг оказываетесь среди трупов, откуда и "
         "начинали этот путь в пещеру. «Чтобы я ещё раз спустился в такие руины. Да ни в жизнь "
         "больше» – проругались вы про себя и продолжили свой путь."},
    });
}

TEST_CASE("The two answers at the bodies select different continuations", "[texts]")
{
    PlayerInfo player;
    auto& loot = player.mChosenSolution.at(Solution::LootKnightAndDwarven);
    loot = 1;
    expectLines(player, 7, 7, {
        {"Повествование",
         "Вы нашли место сражения неизвестного рыцаря из ордена Священного Света и нескольких "
         "тёмных дворфов."},
        {"Повествование",
         "На теле одного из дворфов вы находите бумажку, на которой написано следующее: «Идиоты, у "
         "вас есть ещё неделя, чтобы докопаться до хранилища и забрать эту чёртову руну. Если не "
         "успеете, Кархаваль всех тварям на корм пустит, поэтому давайте живей! И не забудьте, что "
         "там голем, просто скажите ему: ''A d’yeabl aep arse''. Это то ли заклинание, то ли ещё "
         "хрень какая, которая его отключает»."},
        {"Повествование",
         "В сжатой руке рыцаря вы находите маленький амулет с камнем пурпурного цвета. Последний "
         "ярко светится. Чутьё говорит вам, что эта вещь зачарована."},
    });
    loot = 2;
    expectLines(player, 7, 7, {
        {"Повествование",
         "Вы нашли место сражения неизвестного рыцаря из ордена Священного Света и нескольких "
         "тёмных дворфов."},
        {"Повествование", "Вы решаете оставить мёртвых в покое."},
    });
}

TEST_CASE("The golem reacts to the note, the attack and the wait in order", "[texts]")
{
    PlayerInfo player;
    auto& loot = player.mChosenSolution.at(Solution::LootKnightAndDwarven);
    auto& golem = player.mChosenSolution.at(Solution::InteractWithGolem);
    loot = 1;
    golem = 1;
    expectLines(player, 8, 8, {
        {"Повествование", "Из груды темных камней перед вами вырос огромный голем."},
        {"Повествование",
         "Видимо о нём и говорилось на том листке, что был у дворфа. Амулет, который взяли с "
         "собой, залился ярким пурпурным светом. Видимо, он реагирует на присутствие тёмных сил "
         "или просто на магические ауры. Руна находится на пьедестале позади монстра."},
        {"Арантир", "A d’yeabl aep arse."},
        {"Повествование",
         "С треском по телу голема начинают проходить массивные трещины. Однако через несколько "
         "секунд всё останавливается – хранитель руны всё ещё стоит перед вами. Неудачно "
         "сработавшее заклятье не смогло его разрушить. Монстр с грохотом начинает двигаться в "
         "вашу сторону."},
        {"Арантир", "Проклятье!"},
    });
    loot = 2;
    golem = 2;
    expectLines(player, 8, 8, {
        {"Повествование", "Из груды темных камней перед вами вырос огромный голем."},
        {"Повествование",
         "Трудно сказать наверняка, что он мог тут делать. Лишь в одном вы уверены наверняка – "
         "монстр здесь стоит не просто так. Позади него вы замечаете необычное свечение, но "
         "времени на разгядывание не остаётся."},
        {"Арантир", "Я уничтожу тебя, порождение Бездны!"},
        {"Повествование", "Хранитель руны без единого звука начинает с грохотом идти в вашу сторону."},
    });
    loot = 0;
    golem = 3;
    expectLines(player, 8, 8, {
        {"Повествование", "Из груды темных камней перед вами вырос огромный голем."},
        {"Повествование",
         "Трудно сказать наверняка, что он мог тут делать. Лишь в одном вы уверены – монстр здесь "
         "стоит не просто так."},
        {"Повествование", "Вы ждёте хоть какой-нибудь реакции от него."},
        {"Повествование",
         "Спустя десяток секунд ожидания хранитель руны без единого звука начинает с грохотом идти "
         "в вашу сторону."},
    });
}

TEST_CASE("Skip stops at the bodies and the golem until the player answers", "[texts]")
{
    PlayerInfo player;
    texts::Conversation bodies(shipped().dialog(1, 7));
    REQUIRE(bodies.advance(player, true) == Result::Choice);
    REQUIRE(player.mChoosingNumber == 1);
    const auto& search = shipped().choice(player.mChoosingNumber);
    CHECK(utf8(search.question) == "Хотите ли вы обыскать тела?");
    CHECK(search.solution == Solution::LootKnightAndDwarven);
    const auto answers = search.available(player);
    REQUIRE(answers.size() == 2);
    CHECK(answers[0].value == 1);
    CHECK(utf8(answers[0].label) == "Да");
    CHECK(answers[1].value == 2);
    CHECK(utf8(answers[1].label) == "Нет");
    REQUIRE(bodies.advance(player, false) == Result::Choice);
    player.mChosenSolution.at(search.solution) = answers[0].value;
    CHECK(bodies.lineNumber() == 0);
    REQUIRE(bodies.advance(player, false) == Result::Line);
    CHECK(bodies.lineNumber() == 1);
    CHECK(bodies.advance(player, true) == Result::End);

    for (unsigned loot : {0, 1, 2})
    {
        CAPTURE(loot);
        player.mChosenSolution.at(search.solution) = loot;
        player.mChosenSolution.at(Solution::InteractWithGolem) = 0;
        texts::Conversation golem(shipped().dialog(1, 8));
        REQUIRE(golem.advance(player, true) == Result::Choice);
        CHECK(golem.lineNumber() == 1);
        REQUIRE(player.mChoosingNumber == 2);
        const auto& fight = shipped().choice(player.mChoosingNumber);
        CHECK(fight.solution == Solution::InteractWithGolem);
        CHECK(utf8(fight.question) == "Пока что голем не нападает. Что вы намерены сделать?");
        const auto options = fight.available(player);
        const auto attack = loot == 1 ? 1u : 0u;
        REQUIRE(options.size() == attack + 2);
        if (loot == 1)
        {
            CHECK(options[0].value == 1);
            CHECK(utf8(options[0].label) == "Сказать особую фразу");
        }
        CHECK(options[attack].value == 2);
        CHECK(utf8(options[attack].label) == "Атаковать монстра");
        CHECK(options.back().value == 3);
        CHECK(utf8(options.back().label) == "Подождать");
        player.mChosenSolution.at(fight.solution) = options.front().value;
        REQUIRE(golem.advance(player, false) == Result::Line);
        CHECK(utf8(golem.line().text) == (loot == 1 ? "A d’yeabl aep arse." :
                                                     "Я уничтожу тебя, порождение Бездны!"));
    }
}

TEST_CASE("A retry suppresses a repeat and a reset clears the answer", "[texts]")
{
    PlayerInfo player;
    const auto id = shipped().select(player, 7);
    player.showDialog(id);
    player.mChosenSolution.at(Solution::LootKnightAndDwarven) = 2;
    player.ressurectPlayer();
    player.mDialogNumber = 0;
    player.showDialog(id);
    CHECK(player.mDialogNumber == 0);
    CHECK(player.mChosenSolution.at(Solution::LootKnightAndDwarven) == 2);
    player.resetData();
    texts::Conversation fresh(shipped().dialog(1, id));
    REQUIRE(fresh.advance(player, false) == Result::Choice);
    CHECK(player.mChoosingNumber == 1);
}

TEST_CASE("Each campaign map message leads to the right level and dialog", "[texts]")
{
    for (const auto level : {1, 2, 3})
    {
        CAPTURE(level);
        PlayerInfo player;
        player.setLevelNumber(level);
        TiXmlDocument map;
        const auto path = std::string(TIMLE_LEVELS_DIR) + "/Level" + std::to_string(level) + ".tmx";
        REQUIRE(map.LoadFile(path.c_str()));
        REQUIRE(map.RootElement());
        struct Opening
        {
            std::size_t id;
            const char* speaker;
            const char* start;
        };
        std::map<int, Opening> messages;
        if (level == 1)
        {
            messages = {
                {500, {1, "narrator", "Зная, что силы Зла"}},
                {509, {3, "narrator", "На механизме"}},
                {746, {7, "narrator", "Вы нашли место сражения"}},
                {755, {8, "narrator", "Из груды темных камней"}},
            };
        }
        else if (level == 2)
        {
            messages = {
                {4056, {10, "narrator", "Вы входите в замок"}},
                {4057, {11, "narrator", "Пол впереди провалился"}},
                {4058, {12, "narrator", "Наверху горят факелы"}},
                {4059, {13, "narrator", "Из-за двери тянет сыростью"}},
                {4060, {14, "narrator", "Кладка кончилась."}},
                {4061, {15, "commander", "Стой! Пропуск!"}},
                {4062, {16, "heinrich", "Господин! Я здесь, за решёткой!"}},
                {4063, {17, "narrator", "Решётка в руку толщиной."}},
                {4064, {18, "narrator", "Когда-то здесь принимали послов."}},
                {4065, {19, "narrator", "На стене вы находите список гарнизона."}},
                {4067, {20, "narrator", "Лестница уходит вверх."}},
                {4068, {21, "guard", "Руна ждёт хозяина."}},
                {4069, {22, "narrator", "С востока, из-за гор, доносится голос."}},
                {4070, {23, "narrator", "Вы падаете в коридор"}},
                {4071, {24, "narrator", "Из зала впереди так и пышет жаром."}},
                {4072, {25, "narrator", "Пятеро дворфов стерегли эту решётку"}},
                {4073, {26, "narrator", "Впереди кончается пол."}},
            };
        }
        else
        {
            messages = {
                {6369, {28, "narrator", "На камне две стрелки."}},
                {6370, {29, "guard", "Назад дороги нет."}},
                {6371, {31, "narrator", "Король встаёт с трона."}},
            };
        }
        for (auto* group = map.RootElement()->FirstChildElement("objectgroup"); group;
             group = group->NextSiblingElement("objectgroup"))
        {
            for (auto* object = group->FirstChildElement("object"); object;
                 object = object->NextSiblingElement("object"))
            {
                if (!object->Attribute("name") || std::string(object->Attribute("name")) != "dialogMessage")
                {
                    continue;
                }
                REQUIRE(object->Attribute("type"));
                REQUIRE(object->Attribute("id"));
                const auto objectId = std::stoi(object->Attribute("id"));
                const auto type = std::stoi(object->Attribute("type"));
                CAPTURE(objectId, type);
                REQUIRE(messages.count(objectId) == 1);
                const auto expected = messages.at(objectId);
                shipped().requireTrigger(level, object->Attribute("type"), objectId);
                const auto id = shipped().select(player, type);
                REQUIRE(id == expected.id);
                texts::Conversation scene(shipped().dialog(level, id));
                CHECK(scene.line().speaker == expected.speaker);
                CHECK(utf8(scene.line().text).find(expected.start) == 0);
                messages.erase(objectId);
            }
        }
        CHECK(messages.empty());
    }
}

TEST_CASE("The king falls before the coronation, which the player can skip", "[texts]")
{
    PlayerInfo player;
    player.setLevelNumber(3);
    expectLines(player, 30, 30, {
        {"Повествование", "Руна стража ложится в паз на луке. Тетива звенит громче прежнего. Решётка уходит в пол."}
    });
    expectLines(player, 32, 32, {
        {"Повествование", "Кархаваль падает. Корона со звоном катится по плитам. Справа открывается проход на верхнюю террасу."}
    });
    expectLines(player, PlayerInfo::Ending, 33, {
        {"Повествование", "Вы победили Кархаваля. На рассвете вы поднимаете корону и возвращаетесь в опустевший зал."},
        {"Арантир", "Да я же здесь и минуты не усижу."},
        {"Повествование", "Вы надеваете корону и садитесь на трон. Проходит минута. Потом ещё одна."},
        {"Арантир", "Пожалуй, это была моя последняя вылазка."}
    });
    texts::Conversation ending(shipped().dialog(3, PlayerInfo::Ending));
    CHECK(ending.advance(player, true) == Result::End);
}

TEST_CASE("Heinrich remembers the valley and only a freed knight speaks at the hall", "[texts]")
{
    PlayerInfo player;
    player.setLevelNumber(2);
    CHECK(shipped().select(player, 16) == 16);
    player.mQuests.at(PlayerInfo::Quest::TalkWithHeinrich) = true;
    CHECK(shipped().select(player, 16) == 28);

    texts::Conversation alone(shipped().dialog(2, 24));
    REQUIRE(alone.advance(player, false) == Result::Line);
    CHECK(alone.line().speaker == "arantir");
    REQUIRE(alone.advance(player, false) == Result::Line);
    CHECK(utf8(alone.line().text).find("лучника") != std::string::npos);

    player.visitTrigger(16);
    player.defeatCastleGuard(4076);
    texts::Conversation rescued(shipped().dialog(2, 24));
    REQUIRE(rescued.advance(player, false) == Result::Line);
    CHECK(rescued.line().speaker == "heinrich");
    REQUIRE(rescued.advance(player, false) == Result::Line);
    REQUIRE(rescued.advance(player, false) == Result::Line);
    CHECK(utf8(rescued.line().text).find("лучника") == std::string::npos);
    CHECK(rescued.advance(player, true) == Result::End);
}

TEST_CASE("The castle starts with the narrator and Arantir", "[texts]")
{
    PlayerInfo player;
    player.setLevelNumber(2);
    expectLines(player, 10, 10, {
        {"Повествование", "Вы входите в замок у перевала. Десять лет назад его держали семь недель. "
                           "Теперь у открытых ворот нет даже часового."},
        {"Арантир", "Не к добру."},
    });
    CHECK_THROWS_WITH(shipped().select(player, 1), ContainsSubstring("trigger 1 for level 2"));
    CHECK_THROWS_WITH(shipped().requireTrigger(2, "10a", 4056), ContainsSubstring("object 4056"));
}

TEST_CASE("Editing the XML changes the visible text, speaker and trigger condition", "[texts]")
{
    CHECK(utf8(shipped().label("menu.play")) == "Играть");
    CHECK(utf8(shipped().label("menu.continue")) == "Продолжить");
    CHECK(utf8(shipped().label("pause.resume")) == "Вернуться");
    CHECK(utf8(shipped().label("dialog.skip")) == "Пропустить");
    CHECK(utf8(shipped().label("key.Return")) == "Return");
    const texts::Catalog edited(
        R"(<texts><text id="menu.play">Начать!</text></texts>)",
        R"(<dialogs>
             <speaker id="hero">Герой</speaker>
             <dialog level="1" id="5" trigger="3" if="loot=1">
               <line speaker="hero">Ключ у меня.</line>
             </dialog>
             <dialog level="1" id="3"><line speaker="hero">Где ключ?</line></dialog>
           </dialogs>)");
    PlayerInfo player;
    player.mQuests.at(PlayerInfo::Quest::KillDwarvenCommanderM) = true;
    CHECK(edited.select(player, 3) == 3);
    player.mChosenSolution.at(Solution::LootKnightAndDwarven) = 1;
    REQUIRE(edited.select(player, 3) == 5);
    texts::Conversation dialog(edited.dialog(1, 5));
    CHECK(utf8(edited.label("menu.play")) == "Начать!");
    CHECK(utf8(dialog.line().name) == "Герой");
    CHECK(utf8(dialog.line().text) == "Ключ у меня.");
}

TEST_CASE("The catalog identifies missing files, labels, speakers and dialog data", "[texts]")
{
    const std::string labels = R"(<texts><text id="menu.play">Играть</text></texts>)";
    const std::string prefix = R"(<dialogs><speaker id="hero">Герой</speaker>
<dialog level="1" id="1">)";
    const std::string suffix = "</dialog></dialogs>";
    const auto valid = prefix + R"(<line speaker="hero">Да</line>)" + suffix;
    const texts::Catalog data(labels, valid);
    CHECK_THROWS_WITH(texts::Catalog::load(TIMLE_TEXTS_DIR "/missing"), ContainsSubstring("Cannot open"));
    CHECK_THROWS_WITH(data.label("menu.exit"), ContainsSubstring("interface.xml: Missing text menu.exit"));
    CHECK_THROWS_WITH(data.dialog(1, 7), ContainsSubstring("Missing dialog 7 for level 1"));
    CHECK_THROWS_WITH(data.requireTrigger(1, "7", 746), ContainsSubstring("trigger '7' for level 1, object 746"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + suffix), ContainsSubstring("unconditional first line"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + R"(<line speaker="other">Да</line>)" + suffix),
                      ContainsSubstring("dialogs.xml:2: Unknown speaker other"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + R"(<line speaker="hero"/>)" + suffix),
                      ContainsSubstring("Expected plain text"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + R"(<ask choice="2"/>)" + suffix),
                      ContainsSubstring("choice 2"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + R"(<line speaker="hero" if="loot=3">Да</line>)" + suffix),
                      ContainsSubstring("Unknown condition loot=3"));
    CHECK_THROWS_WITH(texts::Catalog(labels, prefix + "<script/>" + suffix),
                      ContainsSubstring("Unknown step script"));
    CHECK_THROWS_WITH(texts::Catalog(labels, R"(<dialogs><dialog level="1" id="2a"/></dialogs>)"),
                      ContainsSubstring("Invalid id: 2a"));
    CHECK_THROWS_WITH(texts::Catalog(labels, R"(<dialogs><choice id="1" question="?">
                      <option value="1">Да</option><option value="1">Нет</option></choice></dialogs>)"),
                      ContainsSubstring("options numbered from 1"));
    CHECK_THROWS_WITH(texts::Catalog(R"(<texts><text id="a">Да</text><text id="a">Нет</text></texts>)",
                                     valid), ContainsSubstring("duplicate text a"));
}

TEST_CASE("Both text files accept a UTF-8 byte order mark and CRLF", "[texts]")
{
    const texts::Catalog data(
        "\xEF\xBB\xBF<texts>\r\n"
        "<text id=\"menu.play\">Играть</text>\r\n</texts>\r\n",
        "\xEF\xBB\xBF<dialogs>\r\n"
        "<speaker id=\"hero\">Герой</speaker>\r\n"
        "<dialog level=\"1\" id=\"1\">\r\n"
        "<line speaker=\"hero\">Добрый день!</line>\r\n"
        "</dialog>\r\n</dialogs>\r\n");
    const texts::Conversation dialog(data.dialog(1, 1));
    CHECK(utf8(data.label("menu.play")) == "Играть");
    CHECK(utf8(dialog.line().name) == "Герой");
    CHECK(utf8(dialog.line().text) == "Добрый день!");
}

TEST_CASE("The catalog rejects damaged UTF-8 before parsing either file", "[texts]")
{
    CHECK_THROWS_WITH(texts::Catalog(R"(<?xml version="1.0" encoding="windows-1251"?><texts/>)",
                                     "<dialogs/>"), ContainsSubstring("Expected UTF-8 encoding"));
    for (const std::string bytes : {"\x80", "\xc0\xaf", "\xd0", "\xed\xa0\x80", "\xf4\x90\x80\x80"})
    {
        const auto text = "<texts>\n" + bytes + "</texts>";
        CHECK_THROWS_WITH(texts::Catalog(text, "<dialogs/>"), ContainsSubstring("interface.xml:2: Invalid UTF-8"));
        CHECK_THROWS_WITH(texts::Catalog("<texts/>", "<dialogs>" + bytes),
                          ContainsSubstring("dialogs.xml:1: Invalid UTF-8"));
    }
}
