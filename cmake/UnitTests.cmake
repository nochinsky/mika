# Shared ML-free tests of real runtime policy. Fake APIs are deliberately local
# to this target; production/full builds still compile against pinned upstream.
add_executable(mika-engine-unit "${MIKA_SOURCE_DIR}/src/engine.c" "${MIKA_SOURCE_DIR}/tests/engine_unit.c")
target_include_directories(mika-engine-unit PRIVATE "${MIKA_SOURCE_DIR}/tests/fake-transcribe")
target_link_libraries(mika-engine-unit PRIVATE mika_platform)
mika_warnings(mika-engine-unit)
add_test(NAME engine-unit COMMAND mika-engine-unit)
add_executable(mika-raw-text-unit "${MIKA_SOURCE_DIR}/tests/raw_text_unit.c")
target_link_libraries(mika-raw-text-unit PRIVATE mika_raw_text)
mika_warnings(mika-raw-text-unit)
add_test(NAME raw-text-unit COMMAND mika-raw-text-unit)
set_tests_properties(engine-unit raw-text-unit PROPERTIES TIMEOUT 30)
