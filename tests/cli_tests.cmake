cmake_minimum_required(VERSION 3.20)

if (NOT DEFINED PULSE_EXECUTABLE OR NOT DEFINED TEST_DIRECTORY)
    message(FATAL_ERROR "PULSE_EXECUTABLE and TEST_DIRECTORY must be provided")
endif ()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef test_id)
set(TEST_DIRECTORY "${TEST_DIRECTORY}/${test_id}")
file(MAKE_DIRECTORY "${TEST_DIRECTORY}")
set(home_directory "${TEST_DIRECTORY}/isolated home")
set(ssh_probe_directory "${TEST_DIRECTORY}/command probes")
set(ssh_marker "${TEST_DIRECTORY}/ssh was invoked")
file(MAKE_DIRECTORY "${home_directory}" "${ssh_probe_directory}")
file(WRITE "${ssh_probe_directory}/ssh"
        "#!/bin/sh\nprintf '%s' invoked > \"${ssh_marker}\"\n")
file(CHMOD "${ssh_probe_directory}/ssh"
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(valid_file "${TEST_DIRECTORY}/valid.pulse")
set(invalid_file "${TEST_DIRECTORY}/invalid.pulse")
set(empty_file "${TEST_DIRECTORY}/empty.pulse")
set(recursive_file "${TEST_DIRECTORY}/recursive.pulse")
set(missing_file "${TEST_DIRECTORY}/missing.pulse")
set(directory_file "${TEST_DIRECTORY}/unreadable.pulse")
set(marker_file "${TEST_DIRECTORY}/should-not-execute")
file(WRITE "${valid_file}" "touch ${marker_file}\n")
file(WRITE "${invalid_file}" "echo invalid ++\n")
file(WRITE "${empty_file}" "")
file(WRITE "${recursive_file}" "echo ok ++ pulse check nested.pulse\n")
file(MAKE_DIRECTORY "${directory_file}")

function(expect_run label expected_status expected_output expected_error)
    execute_process(
            COMMAND "${CMAKE_COMMAND}" -E env
                    "HOME=${home_directory}"
                    "PATH=${ssh_probe_directory}:$ENV{PATH}"
                    "${PULSE_EXECUTABLE}" ${ARGN}
            RESULT_VARIABLE actual_status
            OUTPUT_VARIABLE output
            ERROR_VARIABLE error
    )

    if (NOT "${actual_status}" STREQUAL "${expected_status}")
        message(FATAL_ERROR
                "${label}: expected exit ${expected_status}, got ${actual_status}\n"
                "stdout: ${output}\nstderr: ${error}")
    endif ()
    if (NOT "${expected_output}" STREQUAL "")
        string(FIND "${output}" "${expected_output}" output_index)
        if (output_index EQUAL -1)
            message(FATAL_ERROR "${label}: stdout does not contain '${expected_output}'\n${output}")
        endif ()
    endif ()
    if (NOT "${expected_error}" STREQUAL "")
        string(FIND "${error}" "${expected_error}" error_index)
        if (error_index EQUAL -1)
            message(FATAL_ERROR "${label}: stderr does not contain '${expected_error}'\n${error}")
        endif ()
    endif ()
endfunction()

expect_run("help option" 0 "Print help" "" --help)
expect_run("short help option" 0 "Print help" "" -h)
expect_run("positional file check" 0 "Plan is valid:" "" check "${valid_file}")
expect_run("long check option" 0 "Plan is valid:" "" --check "${valid_file}")
expect_run("short check option" 0 "Plan is valid:" "" -c "${valid_file}")
expect_run("invalid plan" 1 "" "plan rejected" check "${invalid_file}")
expect_run("empty plan" 1 "" "structural validation" check "${empty_file}")
expect_run("recursive invocation" 1 "" "cannot invoke pulse recursively" check "${recursive_file}")
expect_run("missing file" 2 "" "cannot open" check "${missing_file}")
expect_run("directory input" 2 "" "input path is a directory" check "${directory_file}")
expect_run("missing arguments" 2 "" "Usage:" check)
expect_run("extra arguments" 2 "" "Usage:" check "${valid_file}" extra)
expect_run("wrong command" 2 "" "Usage:" deploy "${valid_file}")
expect_run("unknown option" 2 "" "Usage:" --unknown)
expect_run("missing check value" 2 "" "Usage:" --check)
expect_run("extra option file" 2 "" "Usage:" --check "${valid_file}" extra)
expect_run("duplicate check option" 2 "" "Usage:" -c "${valid_file}" -c "${valid_file}")

if (EXISTS "${marker_file}")
    message(FATAL_ERROR "check command executed a plan command")
endif ()
if (EXISTS "${ssh_marker}")
    message(FATAL_ERROR "check command attempted to invoke SSH")
endif ()