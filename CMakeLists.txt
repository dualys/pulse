cmake_minimum_required(VERSION 3.20)
project(Pulse VERSION 0.1.0 LANGUAGES CXX)
option(PULSE_BUILD_TESTS "Build Pulse tests" ON)

include(CheckCXXSourceCompiles)
function(pulse_check_cxx20_string_view_starts_with)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    check_cxx_source_compiles("#include <string_view>
int main() {
    constexpr std::string_view value = \"pulse\";
    static_assert(value.starts_with(\"pul\"));
}
" PULSE_CXX20_STRING_VIEW_STARTS_WITH)
endfunction()
pulse_check_cxx20_string_view_starts_with()
if (NOT PULSE_CXX20_STRING_VIEW_STARTS_WITH)
    message(FATAL_ERROR
        "Pulse requires a C++20 compiler and standard library with "
        "std::string_view::starts_with. On DragonFly BSD, install the gcc13 package and "
        "configure a fresh build directory with "
        "-DCMAKE_CXX_COMPILER=/usr/local/bin/g++13.")
endif ()

add_library(pulse_plan src/plan/parser.cpp src/plan/validator.cpp)
target_include_directories(pulse_plan PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(pulse_plan PUBLIC cxx_std_20)

add_library(pulse_targets
    src/config/config.cpp
    src/config/loader.cpp
    src/target/resolver.cpp
)
target_include_directories(pulse_targets PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(pulse_targets PUBLIC pulse_plan)
target_compile_features(pulse_targets PUBLIC cxx_std_20)

# cxxopts is a header-only CLI dependency. Locate its header explicitly so
# package-manager prefixes such as /usr/local on FreeBSD are handled.
find_path(CXXOPTS_INCLUDE_DIR
    NAMES cxxopts.hpp
    REQUIRED
)

add_executable(pulse src/cli/main.cpp)
target_include_directories(pulse PRIVATE "${CXXOPTS_INCLUDE_DIR}")
target_link_libraries(pulse PRIVATE pulse_targets)
target_compile_features(pulse PRIVATE cxx_std_20)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(pulse_plan PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_compile_options(pulse_targets PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_compile_options(pulse PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif ()

if (PULSE_BUILD_TESTS)
    enable_testing()
    add_executable(pulse_plan_tests tests/plan_parser_tests.cpp)
    target_link_libraries(pulse_plan_tests PRIVATE pulse_plan)
    add_test(NAME pulse_plan_tests COMMAND pulse_plan_tests)

    add_executable(pulse_target_tests tests/target_resolver_tests.cpp)
    target_link_libraries(pulse_target_tests PRIVATE pulse_targets)
    add_test(NAME pulse_target_tests COMMAND pulse_target_tests)

    add_executable(pulse_config_loader_tests tests/config_loader_tests.cpp)
    target_link_libraries(pulse_config_loader_tests PRIVATE pulse_targets)
    target_compile_features(pulse_config_loader_tests PRIVATE cxx_std_20)
    add_test(NAME pulse_config_loader_tests COMMAND pulse_config_loader_tests)

    if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(pulse_plan_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
        target_compile_options(pulse_target_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
        target_compile_options(pulse_config_loader_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif ()

    add_test(NAME pulse_cli_tests
            COMMAND ${CMAKE_COMMAND}
                    -DPULSE_EXECUTABLE=$<TARGET_FILE:pulse>
                    -DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/cli-tests
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tests.cmake)

    foreach (cli_case IN ITEMS
            valid_config explicit_missing explicit_malformed empty_config_path config_path_spaces
            default_present default_absent explicit_precedence unknown_group valid_group
            duplicate_expansion directory_config duplicate_config_option config_missing_value
            explicit_invalid_home compat_long_check compat_short_check command_safety config_failure_safety
            resolution_failure_safety)
        add_test(NAME pulse_cli_${cli_case}
                COMMAND ${CMAKE_COMMAND}
                        -DPULSE_EXECUTABLE=$<TARGET_FILE:pulse>
                        -DTEST_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/cli-config-tests
                        -DCLI_SCENARIO=${cli_case}
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_config_tests.cmake)
    endforeach ()
endif ()

# Documentation is optional: normal builds do not require Doxygen.
find_program(DOXYGEN_EXECUTABLE doxygen)
if (DOXYGEN_EXECUTABLE)
    add_custom_target(pulse-docs
            COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            COMMENT "Generating Pulse HTML and man documentation"
            VERBATIM
    )
else ()
    message(STATUS "Doxygen not found: target pulse-docs will not be available")
endif ()

install(TARGETS pulse DESTINATION bin)
