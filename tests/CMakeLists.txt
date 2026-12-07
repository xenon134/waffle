# Registers one test executable: links waffle_core, defines WAFFLE_TESTING and
# runs under the offscreen platform with the repo's testfiles/ directory.
function(waffle_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE waffle_core Qt6::Test)
    target_compile_definitions(${name} PRIVATE WAFFLE_TESTING)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS fast TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;WAFFLE_TESTFILES_DIR=${CMAKE_SOURCE_DIR}/testfiles")
endfunction()

# A test that takes seconds (production timeouts): `slow` label only, so
# `ctest -L fast` excludes it.
function(waffle_add_slow_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE waffle_core Qt6::Test)
    target_compile_definitions(${name} PRIVATE WAFFLE_TESTING)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS slow TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;WAFFLE_TESTFILES_DIR=${CMAKE_SOURCE_DIR}/testfiles")
endfunction()

waffle_add_test(tst_imagelist)
waffle_add_test(tst_platform)
waffle_add_slow_test(tst_platform_slow)

# Stub-branch compile check: includes platform.cpp with Q_OS_LINUX undefined,
# so it must not link waffle_core.
add_executable(tst_platform_stub tst_platform_stub.cpp)
target_link_libraries(tst_platform_stub PRIVATE Qt6::Widgets Qt6::Test)
target_compile_definitions(tst_platform_stub PRIVATE WAFFLE_TESTING)
add_test(NAME tst_platform_stub COMMAND tst_platform_stub)
set_tests_properties(tst_platform_stub PROPERTIES LABELS fast TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
waffle_add_test(tst_config)
waffle_add_test(tst_casual)
waffle_add_test(tst_loading)
# The real-files smoke rows use real ImageMagick when available; they skip otherwise.
set_tests_properties(tst_loading PROPERTIES LABELS "fast;integration")
waffle_add_test(tst_navigation)
waffle_add_test(tst_actions)
waffle_add_test(tst_zoom)
waffle_add_test(tst_smoke_process)
add_dependencies(tst_smoke_process waffle)
set_tests_properties(tst_smoke_process PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;WAFFLE_TESTFILES_DIR=${CMAKE_SOURCE_DIR}/testfiles;WAFFLE_BINARY=$<TARGET_FILE:waffle>")
waffle_add_test(tst_quirks)
