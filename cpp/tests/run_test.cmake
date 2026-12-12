# One test case of abconv. ctest calls it as
#   cmake -DTEST_CASE=<case> -DABCONV=<abconv> -DMAKE_EVENTS=<make_headon_events> -DCHECK_EVENTS=<check_events>
#         -DWORK_DIR=<directory of this case> -P run_test.cmake
# The case starts from an empty WORK_DIR, writes its own input there and stops at the first step that fails.

# Runs one command in WORK_DIR and stops the test if it fails
function(run)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY ${WORK_DIR} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        string(REPLACE ";" " " command "${ARGN}")
        message(FATAL_ERROR "failed with '${result}': ${command}")
    endif()
endfunction()

# Runs abconv on the head-on input with HepMC3 ASCII output <name>.hepmc; more abconv options may follow the name
function(abconv name)
    run(${ABCONV} -f hepmc3 --plot-off -o ${name} ${ARGN} input.hepmc)
endfunction()

# Sets <variable> to the seed stored in the run info of <file>
function(stored_seed file variable)
    execute_process(COMMAND ${CHECK_EVENTS} seed ${file} WORKING_DIRECTORY ${WORK_DIR}
                    RESULT_VARIABLE result OUTPUT_VARIABLE seed OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "no seed in the run info of ${file}: ${seed}")
    endif()
    set(${variable} ${seed} PARENT_SCOPE)
endfunction()

file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})
run(${MAKE_EVENTS} input.hepmc 200)

if(TEST_CASE STREQUAL "beam_effects")
    # Beam directions, collision points and one Lorentz transformation per event
    abconv(output --seed 1)
    run(${CHECK_EVENTS} beam-effects input.hepmc output.hepmc)

elseif(TEST_CASE STREQUAL "ab_off")
    # --ab-off copies the events
    abconv(output --ab-off)
    run(${CHECK_EVENTS} identical input.hepmc output.hepmc)

elseif(TEST_CASE STREQUAL "seed_same")
    # One seed, one input: the same file byte for byte, with the seed in the run info
    abconv(first --seed 7)
    abconv(second --seed 7)
    run(${CMAKE_COMMAND} -E compare_files first.hepmc second.hepmc)
    run(${CHECK_EVENTS} seed first.hepmc 7)

elseif(TEST_CASE STREQUAL "seed_differ")
    # Two seeds: different collision points and beam momenta in every event
    abconv(first --seed 7)
    abconv(second --seed 8)
    run(${CHECK_EVENTS} differ first.hepmc second.hepmc)

elseif(TEST_CASE STREQUAL "seed_drawn")
    # Without --seed every run draws its own seed and stores it; --seed with the stored value repeats the run
    abconv(first)
    abconv(second)
    run(${CHECK_EVENTS} differ first.hepmc second.hepmc)
    stored_seed(first.hepmc seed)
    abconv(repeated --seed ${seed})
    run(${CMAKE_COMMAND} -E compare_files first.hepmc repeated.hepmc)

elseif(TEST_CASE STREQUAL "default_output")
    # The default output: events in a ROOT tree and the validation histograms. Read back, the tree holds
    # the events of the ASCII output of the same seed.
    run(${ABCONV} --seed 7 input.hepmc)
    foreach(output ab_output.hepmc3.tree.root ab_output.hist.root)
        if(NOT EXISTS ${WORK_DIR}/${output})
            message(FATAL_ERROR "abconv did not write ${output}")
        endif()
    endforeach()
    run(${ABCONV} --ab-off --plot-off -f hepmc3 -o from_root ab_output.hepmc3.tree.root)
    abconv(direct --seed 7)
    run(${CHECK_EVENTS} identical direct.hepmc from_root.hepmc)

else()
    message(FATAL_ERROR "unknown TEST_CASE '${TEST_CASE}'")
endif()
