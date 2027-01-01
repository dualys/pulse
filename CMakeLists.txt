cmake_minimum_required(VERSION 3.20)
project(Pulse VERSION 0.1.0 LANGUAGES CXX)

option(PULSE_BUILD_TESTS "Build Pulse tests" ON)

add_library(pulse_plan src/plan/parser.cpp src/plan/validator.cpp)
target_include_directories(pulse_plan PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(pulse_plan PUBLIC cxx_std_20)

add_executable(pulse src/cli/main.cpp)
target_link_libraries(pulse PRIVATE pulse_plan)
target_compile_features(pulse PRIVATE cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(pulse_plan PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(pulse PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(PULSE_BUILD_TESTS)
    enable_testing()
    add_executable(pulse_plan_tests tests/plan_parser_tests.cpp)
    target_link_libraries(pulse_plan_tests PRIVATE pulse_plan)
    add_test(NAME pulse_plan_tests COMMAND pulse_plan_tests)
endif()
