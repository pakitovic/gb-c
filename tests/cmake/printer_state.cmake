# A print of the ROM gbprinter cut by save states of the headless mode and
# gone back over with its rewind (docs/research/phase-18.md, D8, "Step 4 as
# built"). For a state saved in the middle of a byte of the data and one in
# the middle of the job:
#
#   the run that saves it prints the whole paper, which gbprinter checks;
#   another process goes on from the file: its frames and audio are those of
#   the first after the save, and its paper is the rest of the strip;
#   without a printer the file is refused.
#
# The two runs hash the same, and so does one that goes back in the middle
# of the job, whose paper has what came out since then twice.
#
#   cmake -DGBPRINTER=<gbprinter> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DROM=<print.gb> -DMODEL=<model> -P printer_state.cmake

foreach(var GBPRINTER HEADLESS DIR ROM MODEL)
  if(NOT ${var})
    message(FATAL_ERROR "printer_state.cmake: ${var} is not set")
  endif()
endforeach()
if(NOT EXISTS "${ROM}")
  message("skipped: ROM ${ROM} is missing")
  return()
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(REMOVE_RECURSE "${DIR}") # an earlier run's files prove nothing
file(MAKE_DIRECTORY "${DIR}")

function(_run wanted_status out)
  execute_process(COMMAND ${emulator} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
  if(NOT status EQUAL wanted_status)
    message(FATAL_ERROR "exited with ${status}, not with ${wanted_status}:\n"
                        "${ARGN}\n${output}${error}")
  endif()
  set(${out} "${output}${error}" PARENT_SCOPE)
endfunction()

_run(0 keys "${GBPRINTER}" keys 12)
string(STRIP "${keys}" keys)
string(REGEX REPLACE "\r?\n" ";" keys "${keys}")

# The ROM sends its band some 70 frames after the reset, and the five sheets
# take the 340 after it. An SGB2 holds its CPU for 106 frames before, which
# are frames to save a state at but not of the budget, the core's own. What
# each state holds is checked below.
set(budget 480)
set(in-data-frame 80)
set(in-job-frame 240)
if(MODEL STREQUAL "sgb2")
  math(EXPR in-data-frame "${in-data-frame} + 106")
  math(EXPR in-job-frame "${in-job-frame} + 106")
endif()

# A run with its paper in <name>.pgm: its output, and the dots in
# hexadecimal, after the file's header of 22 bytes, in <name>_output and
# <name>_paper.
function(_print name)
  set(paper "${DIR}/${name}.pgm")
  _run(0 output "${HEADLESS}" --rom "${ROM}" --model ${MODEL}
    --budget-frames ${budget} --printer "${paper}" ${keys} ${ARGN})
  if(NOT output MATCHES "paper: [0-9]+ rows\r?\n")
    message(FATAL_ERROR "the budget ended before the paper did:\n${output}")
  endif()
  file(READ "${paper}" dots OFFSET 22 HEX)
  set(${name}_output "${output}" PARENT_SCOPE)
  set(${name}_paper "${dots}" PARENT_SCOPE)
endfunction()

# The two digests in a run's output, or those after its state.
function(_digests prefix output out)
  string(REGEX MATCHALL "(^|\n)${prefix}(frames|audio)[^\r\n]*" lines
         "${output}")
  list(LENGTH lines count)
  if(NOT count EQUAL 2)
    message(FATAL_ERROR "no two lines of ${prefix} digests in:\n${output}")
  endif()
  string(REPLACE "\n${prefix}" "\n" lines "${lines}")
  set(${out} "${lines}" PARENT_SCOPE)
endfunction()

function(_same what a b)
  if(NOT a STREQUAL b)
    message(SEND_ERROR "${MODEL}: ${what}:\n${a}\nand\n${b}")
  endif()
endfunction()

function(_refused)
  _run(2 output "${HEADLESS}" --rom "${ROM}" --model ${MODEL}
    --budget-frames ${budget} ${ARGN})
  if(NOT output MATCHES "the state was refused")
    message(SEND_ERROR "${MODEL}: refused for another reason:\n${output}")
  endif()
endfunction()

# A byte of the printer's state, the last 5,825 of the file, by its place in
# the layout of test_printer_state.c.
function(_value file place out)
  file(SIZE "${file}" size)
  math(EXPR at "${size} - 5825 + ${place}")
  file(READ "${file}" value OFFSET ${at} LIMIT 1 HEX)
  math(EXPR value "0x${value}")
  set(${out} ${value} PARENT_SCOPE)
endfunction()

set(sheet 5120) # 16 rows of 160 dots, in hexadecimal digits

foreach(cut in-data in-job)
  set(state "${DIR}/${cut}.state")
  _print(${cut} --save-state-at ${${cut}-frame} "${state}")
  _run(0 output "${GBPRINTER}" check "${DIR}/${cut}.pgm" "${ROM}" 12)
  _value("${state}" 16 bit)
  _value("${state}" 33 is_data)
  _value("${state}" 52 job)
  _value("${state}" 63 done) # the sheets that had come out
  if(cut STREQUAL "in-data" AND (NOT is_data OR bit EQUAL 0))
    message(SEND_ERROR "${MODEL}: ${cut} is not cut in a byte")
  elseif(cut STREQUAL "in-job" AND (job EQUAL 0 OR done EQUAL 0))
    message(SEND_ERROR "${MODEL}: ${cut} is not cut in the job")
  endif()

  _print(after --state "${state}")
  _digests("state-" "${${cut}_output}" wanted)
  _digests("" "${after_output}" digests)
  _same("the run from the state is another" "${wanted}" "${digests}")
  math(EXPR out "${done} * ${sheet}")
  string(SUBSTRING "${${cut}_paper}" ${out} -1 rest)
  if(NOT after_paper STREQUAL rest)
    message(SEND_ERROR "${MODEL}: ${cut}: not the rest of the paper")
  endif()
  _refused(--state "${state}")
endforeach()
_digests("" "${in-data_output}" wanted)
_digests("" "${in-job_output}" digests)
_same("where the state is saved changed the run" "${wanted}" "${digests}")

# And a file with no printer, for a run with one.
_run(0 output "${HEADLESS}" --rom "${ROM}" --model ${MODEL}
  --budget-frames 40 --save-state-at 30 "${DIR}/bare.state")
_refused(--state "${DIR}/bare.state" --printer "${DIR}/none.pgm")

# Back 68 frames from where the job was cut: a turn and a little more, so
# one sheet or two had come out since.
_print(rewound --rewind-at ${in-job-frame} --rewind-frames 68)
_digests("" "${rewound_output}" digests)
_same("the rewind changed the run" "${wanted}" "${digests}")
string(SUBSTRING "${in-job_paper}" 0 ${out} before)
set(found 0)
foreach(again 1 2)
  math(EXPR from "${out} - ${again} * ${sheet}")
  if(from GREATER_EQUAL 0)
    string(SUBSTRING "${in-job_paper}" ${from} -1 rest)
    if(rewound_paper STREQUAL "${before}${rest}")
      set(found 1)
    endif()
  endif()
endforeach()
if(NOT found)
  message(SEND_ERROR "${MODEL}: the paper after the rewind is another")
endif()
