cmake_minimum_required(VERSION 3.16)
project(mesi_cache_sim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB SIM_SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_executable(mesi_sim main.cpp ${SIM_SOURCES})

enable_testing()
foreach(suite IN ITEMS test_bus test_cache test_core)
  add_executable(${suite} tests/${suite}.cpp ${SIM_SOURCES})
  add_test(NAME ${suite} COMMAND ${suite})
endforeach()

add_test(NAME test_injected_bug
  COMMAND ${CMAKE_COMMAND}
    "-DSIM=$<TARGET_FILE:mesi_sim>"
    "-DTRACE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/traces/upgrade_race"
    "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_injected_bug.cmake")

foreach(target IN ITEMS mesi_sim test_bus test_cache test_core)
  target_include_directories(${target} PRIVATE src)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()
