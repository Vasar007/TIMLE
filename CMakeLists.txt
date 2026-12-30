cmake_minimum_required(VERSION 3.28)
project(TIMLE LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "TIMLE needs a 64-bit build.")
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
    if(WIN32)
        set(OPENAL_DLL "${sfml_SOURCE_DIR}/extlibs/bin/x64/openal32.dll")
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

add_subdirectory(TIMLE)
if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()

install(TARGETS TIMLE RUNTIME DESTINATION .)
install(DIRECTORY TIMLE/Media TIMLE/Levels DESTINATION .)
