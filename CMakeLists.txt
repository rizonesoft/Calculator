cmake_minimum_required(VERSION 4.0)
project(Calculator LANGUAGES C)
include("${IMPOSSIBLE_SDK_DIR}/cmake/ImpossibleSDK.cmake")
include_directories(engine)
set(ENGINE engine/engine.c engine/big.c engine/text.c engine/num.c engine/func.c
    engine/history.c engine/standard.c engine/expr.c engine/prog.c engine/units.c
    engine/layout.c engine/keys.c engine/display.c)

impossible_add_program(Calculator WINDOW TIER 0 SOURCES src/main.c ${ENGINE})
impossible_add_program(engine-tests CONSOLE TIER 0 SOURCES tests/engine_tests.c ${ENGINE})
