cmake_minimum_required(VERSION 4.0)
project(Calculator LANGUAGES C)
include("${IMPOSSIBLE_SDK_DIR}/cmake/ImpossibleSDK.cmake")
include_directories(engine "${IMPOSSIBLE_SDK_DIR}")
set(ENGINE engine/store.c engine/engine.c engine/big.c engine/text.c engine/num.c engine/func.c
    engine/history.c engine/dates.c engine/memory.c engine/standard.c engine/expr.c engine/prog.c engine/units.c engine/convert.c
    engine/layout.c engine/keys.c engine/display.c)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ICON_HEADER "${CMAKE_CURRENT_BINARY_DIR}/identity.h")
add_custom_command(OUTPUT "${ICON_HEADER}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/identity.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/identity/icon-64.png" "${ICON_HEADER}"
    DEPENDS tools/identity.py identity/icon-64.png VERBATIM)
include_directories("${CMAKE_CURRENT_BINARY_DIR}")
set(STANDARD src/clipboard.c src/window.c src/store_file.c src/colours.c src/surface.c src/standard.c src/scientific.c src/programmer.c src/side_pane.c src/small.c src/paint.c src/faces.c "${ICON_HEADER}")
impossible_add_program(Calculator WINDOW TIER 2 SOURCES src/main.c ${STANDARD} ${ENGINE})
impossible_add_program(Calculator-capture WINDOW TIER 2 NOT_SHIPPED SOURCES src/capture.c ${STANDARD} ${ENGINE})
set(KEYPAD_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/keypad_fixture.h")
add_custom_command(OUTPUT "${KEYPAD_FIXTURE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/keypad_fixture.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/design/layout.json" "${KEYPAD_FIXTURE}"
    DEPENDS tests/keypad_fixture.py design/layout.json VERBATIM)
set(GUIDE_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/guide_fixture.h")
add_custom_command(OUTPUT "${GUIDE_FIXTURE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/guide_fixture.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/docs/guide" "${GUIDE_FIXTURE}"
    DEPENDS tests/guide_fixture.py docs/guide/standard.md docs/guide/keys.md VERBATIM)
impossible_add_program(engine-tests CONSOLE TIER 0
    SOURCES tests/engine_tests.c "${KEYPAD_FIXTURE}" "${GUIDE_FIXTURE}" ${ENGINE})
impossible_add_program(standard-tests WINDOW TIER 2 NOT_SHIPPED SOURCES tests/standard_tests.c "${GUIDE_FIXTURE}" ${STANDARD} ${ENGINE})
impossible_add_program(store-tests CONSOLE TIER 0 SOURCES tests/store_tests.c src/store_file.c ${ENGINE})

# Planted faults of tests/test_limits.py. Only the test runs it.
impossible_add_program(limit-faults WINDOW TIER 2 NOT_SHIPPED SOURCES tests/limit_faults.c ${STANDARD} ${ENGINE})

# Built only in the transaction test's temporary tree. Never part of app_build outputs.
if(CALCULATOR_FILE_FAULTS)
    add_executable(store-faults tests/store_tests.c src/store_file.c ${ENGINE})
    add_executable(capture-faults src/capture.c ${STANDARD} ${ENGINE})
    foreach(target store-faults capture-faults)
        _impossible_compile(${target})
        target_compile_definitions(${target} PRIVATE CALCULATOR_FILE_FAULTS)
        target_link_options(${target} PRIVATE -nostdlib -Wl,--entry=impossible_start -Wl,--subsystem,console -Wl,--gc-sections)
        target_link_libraries(${target} PRIVATE ImpossibleFileTest ImpossibleSDK)
    endforeach()
    target_link_libraries(capture-faults PRIVATE ImpossibleParts ImpossibleUI)
endif()
