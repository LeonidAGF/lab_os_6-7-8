cmake_minimum_required(VERSION 3.14)
project(lab LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lib
        src/controller.cpp
        src/msg.cpp
        src/node.cpp
        src/worker_list.cpp
        src/worker_list.h
)

target_include_directories(lib PUBLIC
        src
)


set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WITH_PERF_TOOL OFF CACHE BOOL "" FORCE)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
include(FetchContent)
FetchContent_Declare(zeromq GIT_REPOSITORY https://github.com/zeromq/libzmq.git GIT_TAG v4.3.5 )
FetchContent_MakeAvailable(zeromq)

target_link_libraries(lib PUBLIC libzmq)

add_executable(app src/main.cpp)

target_link_libraries(app PRIVATE lib)