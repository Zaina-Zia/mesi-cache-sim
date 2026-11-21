cmake_minimum_required(VERSION 3.16)
project(mesi_cache_sim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB SIM_SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_executable(mesi_sim main.cpp ${SIM_SOURCES})
target_include_directories(mesi_sim PRIVATE src)

if(MSVC)
  target_compile_options(mesi_sim PRIVATE /W4)
else()
  target_compile_options(mesi_sim PRIVATE -Wall -Wextra)
endif()

enable_testing()