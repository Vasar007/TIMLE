cmake_minimum_required(VERSION 3.28)
project(TIMLE LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "TIMLE needs a 64-bit build.")
endif()

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(FetchContent)

option(TIMLE_SYSTEM_SFML "Use an installed copy of SFML" OFF)
set(SFML_VERSION 2.6.2)
if(TIMLE_SYSTEM_SFML)
    find_package(SFML ${SFML_VERSION} EXACT CONFIG REQUIRED COMPONENTS audio graphics window system)
else()
    set(BUILD_SHARED_LIBS OFF)
    set(SFML_BUILD_NETWORK OFF)
    FetchContent_Declare(SFML
        URL https://github.com/SFML/SFML/archive/refs/tags/${SFML_VERSION}.tar.gz
        URL_HASH SHA256=15ff4d608a018f287c6a885db0a2da86ea389e516d2323629e4d4407a7ce047f
        EXCLUDE_FROM_ALL
    )
    FetchContent_MakeAvailable(SFML)
    install(FILES "${sfml_SOURCE_DIR}/license.md" DESTINATION licenses RENAME SFML.md)
    if(WIN32)
        set(audio_arch x64)
        if(CMAKE_GENERATOR_PLATFORM MATCHES "ARM64" OR
           (NOT CMAKE_GENERATOR_PLATFORM AND CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64"))
            set(audio_arch ARM64)
        endif()
        set(OPENAL_DLL "${sfml_SOURCE_DIR}/extlibs/bin/${audio_arch}/openal32.dll")
        install(DIRECTORY Dependencies/Notices/Windows/ DESTINATION licenses)
        install(FILES "${OPENAL_DLL}" DESTINATION .)
    endif()
endif()

add_library(TinyXML STATIC
    Dependencies/TinyXML/tinystr.cpp
    Dependencies/TinyXML/tinyxml.cpp
    Dependencies/TinyXML/tinyxmlerror.cpp
    Dependencies/TinyXML/tinyxmlparser.cpp
)
target_include_directories(TinyXML PUBLIC Dependencies)

add_library(timle_warnings INTERFACE)
if(MSVC)
    target_compile_options(timle_warnings INTERFACE /W4 /utf-8)
else()
    target_compile_options(timle_warnings INTERFACE -Wall -Wextra -pedantic)
endif()

add_subdirectory(TIMLE)
set_property(TARGET timle_core TIMLE PROPERTY COMPILE_WARNING_AS_ERROR ON)
if(BUILD_TESTING)
    add_subdirectory(Tests)
    set_property(TARGET timle_tests PROPERTY COMPILE_WARNING_AS_ERROR ON)
endif()

option(TIMLE_CLANG_TIDY "Run clang-tidy on the game and its tests" OFF)
if(TIMLE_CLANG_TIDY)
    if(NOT CMAKE_GENERATOR MATCHES "Ninja|Makefiles")
        message(FATAL_ERROR "Use a Ninja or Makefiles generator with TIMLE_CLANG_TIDY.")
    endif()
    find_program(TIMLE_CLANG_TIDY_EXECUTABLE NAMES clang-tidy REQUIRED)
    foreach(target IN ITEMS timle_core TIMLE timle_tests)
        if(TARGET ${target})
            set_property(TARGET ${target} PROPERTY CXX_CLANG_TIDY
                "${TIMLE_CLANG_TIDY_EXECUTABLE};--extra-arg=-UNDEBUG;--config-file=${PROJECT_SOURCE_DIR}/.clang-tidy")
        endif()
    endforeach()
endif()

install(TARGETS TIMLE RUNTIME DESTINATION .)
install(DIRECTORY TIMLE/Media TIMLE/Levels DESTINATION .)
install(FILES LICENSE DESTINATION .)
install(FILES Dependencies/Notices/TinyXML.txt DESTINATION licenses)
