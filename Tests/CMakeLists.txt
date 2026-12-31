FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
    URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(Catch2)

add_executable(timle_tests checkpoints.cpp player_progress.cpp level_exits.cpp steps.cpp window_layout.cpp loading.cpp tile_bounds.cpp texts.cpp)
target_sources(timle_tests PRIVATE teleport.cpp enemy_reactions.cpp melee.cpp audio.cpp)
target_link_libraries(timle_tests PRIVATE timle_core timle_warnings Catch2::Catch2WithMain)
target_compile_definitions(timle_tests PRIVATE
    TIMLE_LEVELS_DIR="${PROJECT_SOURCE_DIR}/TIMLE/Levels"
    TIMLE_TEXTS_DIR="${PROJECT_SOURCE_DIR}/TIMLE/Media/Texts"
)
if(OPENAL_DLL)
    add_custom_command(TARGET timle_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OPENAL_DLL}" "$<TARGET_FILE_DIR:timle_tests>"
        VERBATIM)
endif()

include("${catch2_SOURCE_DIR}/extras/Catch.cmake")
catch_discover_tests(timle_tests TEST_SPEC "~[audio]")
catch_discover_tests(timle_tests TEST_SPEC "[audio]~[missing]"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/TIMLE"
    PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null")
catch_discover_tests(timle_tests TEST_SPEC "[audio][missing]"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/Tests"
    PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null")

if(TIMLE_DEVELOPER)
    target_sources(timle_tests PRIVATE console.cpp tape.cpp)
endif()
