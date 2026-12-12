# Tests of abconv, run by ctest
message(STATUS "=== tests configuration ===")

# Writes the head-on input events of the tests
add_executable(make_headon_events make_headon_events.cc)
target_link_libraries(make_headon_events PRIVATE HepMC3::HepMC3)

# Compares and checks HepMC3 files
add_executable(check_events check_events.cc)
target_link_libraries(check_events PRIVATE HepMC3::HepMC3)

add_test(NAME abconv_help COMMAND abconv --help)

add_test(NAME abconv_no_input COMMAND abconv)
set_tests_properties(abconv_no_input PROPERTIES WILL_FAIL TRUE)

# The other tests are cases of run_test.cmake. Each one works in its own directory, so they can run in parallel.
set(TEST_CASES beam_effects ab_off seed_same seed_differ seed_drawn)
if(HEPMC3_ROOTIO)
    list(APPEND TEST_CASES default_output)
endif()
foreach(TEST_CASE IN LISTS TEST_CASES)
    add_test(NAME abconv_${TEST_CASE}
        COMMAND ${CMAKE_COMMAND}
            -DTEST_CASE=${TEST_CASE}
            -DABCONV=$<TARGET_FILE:abconv>
            -DMAKE_EVENTS=$<TARGET_FILE:make_headon_events>
            -DCHECK_EVENTS=$<TARGET_FILE:check_events>
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${TEST_CASE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/run_test.cmake)
endforeach()
