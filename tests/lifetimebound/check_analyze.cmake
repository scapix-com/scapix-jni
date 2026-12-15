# Checks MSVC /analyze SARIF log (LOG) of SOURCE:
# each "msvc-warning Cnnnnn" comment in SOURCE is reported on its line, and nothing else is reported.
#
# cmake -D SOURCE=<file> -D LOG=<file> -P check_analyze.cmake

file(READ "${SOURCE}" source)

# One list item per line: ';' and unbalanced brackets would split or join list items.

string(REPLACE ";" "," source "${source}")
string(REPLACE "[" "(" source "${source}")
string(REPLACE "]" ")" source "${source}")
string(REPLACE "\n" ";" source "${source}")

get_filename_component(source_name "${SOURCE}" NAME)
string(TOLOWER "${source_name}" source_name)

set(expected)
set(line_number 0)

foreach(line IN LISTS source)
    math(EXPR line_number "${line_number} + 1")

    if(line MATCHES "msvc-warning (C[0-9]+)")
        list(APPEND expected "${source_name}(${line_number}): ${CMAKE_MATCH_1}")
    endif()
endforeach()

file(READ "${LOG}" log)

string(JSON artifacts GET "${log}" runs 0 artifacts)
string(JSON result_count LENGTH "${log}" runs 0 results)

set(reported)

if(result_count GREATER 0)
    math(EXPR last "${result_count} - 1")

    foreach(i RANGE ${last})
        string(JSON rule GET "${log}" runs 0 results ${i} ruleId)
        string(JSON line GET "${log}" runs 0 results ${i} locations 0 physicalLocation region startLine)
        string(JSON artifact GET "${log}" runs 0 results ${i} locations 0 physicalLocation artifactLocation index)
        string(JSON uri GET "${artifacts}" ${artifact} location uri)

        get_filename_component(file "${uri}" NAME)
        string(TOLOWER "${file}" file)

        if(NOT file STREQUAL source_name)
            set(file "${uri}")
        endif()

        list(APPEND reported "${file}(${line}): ${rule}")
    endforeach()
endif()

set(missed ${expected})
set(unexpected ${reported})

if(reported)
    list(REMOVE_ITEM missed ${reported})
endif()

if(expected)
    list(REMOVE_ITEM unexpected ${expected})
endif()

if(missed OR unexpected)
    list(JOIN missed "\n  " missed)
    list(JOIN unexpected "\n  " unexpected)
    message(FATAL_ERROR "MSVC /analyze lifetime diagnostics differ from msvc-warning comments in ${SOURCE}\nexpected, not reported:\n  ${missed}\nreported, not expected:\n  ${unexpected}")
endif()

list(LENGTH expected expected_count)
message(STATUS "MSVC /analyze: ${expected_count} expected lifetime warnings reported, no other")
