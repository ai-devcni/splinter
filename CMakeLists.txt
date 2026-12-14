cmake_minimum_required(VERSION 3.20)
project(splinter VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(splinter
    src/main.cpp
    src/lexer.cpp
    src/interpreter.cpp
)
target_include_directories(splinter PRIVATE src)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME example_output COMMAND splinter ${CMAKE_SOURCE_DIR}/examples/hello.py)
    set_tests_properties(example_output PROPERTIES PASS_REGULAR_EXPRESSION "The total is 15")

    add_executable(splinter_lexer_tests
        tests/lexer_tests.cpp
        src/lexer.cpp
    )
    target_include_directories(splinter_lexer_tests PRIVATE src)
    add_test(NAME lexer_tests COMMAND splinter_lexer_tests)

    add_executable(splinter_interpreter_tests
        tests/interpreter_tests.cpp
        src/lexer.cpp
        src/interpreter.cpp
    )
    target_include_directories(splinter_interpreter_tests PRIVATE src)
    add_test(NAME interpreter_tests COMMAND splinter_interpreter_tests)
endif()

