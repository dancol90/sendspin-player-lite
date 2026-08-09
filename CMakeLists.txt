cmake_minimum_required(VERSION 3.12)
project(sendspin-player-lite VERSION 0.1.0)

include(FetchContent)

# ---------------------------------------------------------------

FetchContent_Declare(
    mdns_cpp
    GIT_REPOSITORY https://github.com/talaviram/mdns_cpp.git
    GIT_TAG        improvements
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(mdns_cpp)

# ---------------------------------------------------------------

FetchContent_Declare(
    sendspin-cpp
    GIT_REPOSITORY https://github.com/Sendspin/sendspin-cpp.git
    GIT_TAG        v0.7.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(sendspin-cpp)

# ---------------------------------------------------------------

FetchContent_Declare(
   cli11
   GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
   GIT_TAG        v2.6.2
   GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(cli11)

# ---------------------------------------------------------------

find_package(ALSA REQUIRED)

add_executable(sendspin-player-lite 
    main.cpp
    alsa_sink.h
    alsa_sink.cpp
    player_handler.cpp
    player_handler.h
    log.h
)

target_compile_features(sendspin-player-lite PRIVATE cxx_std_20)
target_link_libraries(sendspin-player-lite PRIVATE 
    sendspin
    ALSA::ALSA
    mdns_cpp::mdns_cpp
    CLI11::CLI11
)
