# SPDX-License-Identifier: MIT
# Exercise the actual command loop without a terminal or Graphviz dependency.
if(NOT DEFINED DEBUGGER OR NOT DEFINED WORK_DIR)
    message(FATAL_ERROR "DEBUGGER and WORK_DIR are required")
endif()
file(MAKE_DIRECTORY "${WORK_DIR}")
set(dot "${WORK_DIR}/guard snapshot.dot")
file(REMOVE "${dot}")
file(WRITE "${WORK_DIR}/commands.txt"
    "run 0\nrun -1\nrun 21\nrun 15\ntree\nexport ${dot}\nselect beta\ntree\ntrace\nabort\ntree\nstate\nrun 20\nstep\nquit\n")
execute_process(
    COMMAND "${DEBUGGER}"
    INPUT_FILE "${WORK_DIR}/commands.txt"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    RESULT_VARIABLE result
    TIMEOUT 10
)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Debugger failed: ${result}\n${errors}\n${output}")
endif()
foreach(expected IN ITEMS
    "Use run N with 1 <= N <= 20."
    "Frame 15/20 at 13.5 s"
    "Guard alpha at 13.5 s"
    "estimated remaining=0.50 s"
    "Exported."
    "Guard beta at 13.5 s"
    "root=not ticked since reset"
    "Frame 20/20 at 17.5 s"
    "End of scripted scenario."
)
    string(FIND "${output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing '${expected}' in debugger output:\n${output}")
    endif()
endforeach()
if(TRACE_ENABLED)
    foreach(expected IN ITEMS "last=FAILURE (this operation)" "op=" "overwritten" "reset range")
        string(FIND "${output}" "${expected}" position)
        if(position EQUAL -1)
            message(FATAL_ERROR "Missing trace output '${expected}'")
        endif()
    endforeach()
else()
    string(FIND "${output}" "Tracing disabled in this build." position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing disabled-tracing notice")
    endif()
endif()
file(READ "${dot}" graph)
foreach(expected IN ITEMS "digraph Breeze" "SpecialCooldown" "AttackRecovery" "palegreen")
    string(FIND "${graph}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing DOT output '${expected}'")
    endif()
endforeach()
