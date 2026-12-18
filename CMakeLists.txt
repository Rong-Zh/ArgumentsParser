cmake_minimum_required(VERSION 3.14)

project(ArgumentsParser LANGUAGES CXX)

include(GNUInstallDirs)

option(ARGUMENTS_PARSER_BUILD_TESTS "Build ArgumentsParser tests" OFF)
option(ARGUMENTS_PARSER_BUILD_EXAMPLES "Build ArgumentsParser examples" OFF)
option(ARGUMENTS_PARSER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

add_library(ArgumentsParser INTERFACE)
add_library(ArgumentsParser::ArgumentsParser ALIAS ArgumentsParser)

target_compile_features(ArgumentsParser INTERFACE cxx_std_11)
target_include_directories(ArgumentsParser INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

function(arguments_parser_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(ARGUMENTS_PARSER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(ARGUMENTS_PARSER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

if(ARGUMENTS_PARSER_BUILD_TESTS)
    include(CTest)
endif()

if(ARGUMENTS_PARSER_BUILD_EXAMPLES OR (ARGUMENTS_PARSER_BUILD_TESTS AND BUILD_TESTING))
    function(arguments_parser_add_standalone_example target source header)
        set(include_dir "${CMAKE_CURRENT_BINARY_DIR}/standalone/${target}")
        configure_file("${header}" "${include_dir}/${header}" COPYONLY)
        add_executable(${target} "${source}")
        target_include_directories(${target} PRIVATE "${include_dir}")
        set_target_properties(${target} PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        arguments_parser_enable_warnings(${target})
    endfunction()

    arguments_parser_add_standalone_example(arguments_parser_example tests/example1.cpp ArgumentParser.h)
    arguments_parser_add_standalone_example(subcommand_parser_example tests/example2.cpp SubCommandParser.h)
endif()

if(ARGUMENTS_PARSER_BUILD_TESTS AND BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)

    add_test(NAME test_include_argument_only COMMAND arguments_parser_example --help)
    add_test(NAME test_include_subcommand_only COMMAND subcommand_parser_example --help)

    add_test(NAME test_shared_definitions
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/VerifySharedHeaders.cmake")

    function(arguments_parser_add_test name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE ArgumentsParser::ArgumentsParser GTest::gtest_main)
        arguments_parser_enable_warnings(${name})
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    arguments_parser_add_test(test_argument_parser tests/test_argument_parser.cpp)
    arguments_parser_add_test(test_subcommand_parser tests/test_subcommand_parser.cpp)
    arguments_parser_add_test(test_output_stream tests/test_output_stream.cpp)
    arguments_parser_add_test(test_parser_parity tests/test_parser_parity.cpp)

    function(arguments_parser_add_smoke_test name)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE ArgumentsParser::ArgumentsParser)
        set_target_properties(${name} PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        arguments_parser_enable_warnings(${name})
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    arguments_parser_add_smoke_test(test_include_both)
    arguments_parser_add_smoke_test(test_include_both_reverse)
    arguments_parser_add_smoke_test(test_registration_failures)
endif()

include(CMakePackageConfigHelpers)

install(
    TARGETS ArgumentsParser
    EXPORT ArgumentsParserTargets
)
install(
    FILES ArgumentParser.h SubCommandParser.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(
    FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/ArgumentsParser
)
install(
    EXPORT ArgumentsParserTargets
    FILE ArgumentsParserTargets.cmake
    NAMESPACE ArgumentsParser::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ArgumentsParser
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ArgumentsParserConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ArgumentsParserConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ArgumentsParser
)
install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/ArgumentsParserConfig.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ArgumentsParser
)
