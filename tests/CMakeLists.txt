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

# Same as waffle_add_test, plus the `slow` label (excluded from `ctest -L fast`).
function(waffle_add_slow_test name)
    waffle_add_test(${name})
    set_tests_properties(${name} PROPERTIES LABELS "fast;slow")
endfunction()

waffle_add_test(tst_imagelist)
