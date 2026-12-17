cmake_minimum_required(VERSION 3.14)

set(shared_definitions_end "\n#endif  // ARGUMENTS_PARSER_SHARED_DEFINITIONS_INCLUDED\n")
string(LENGTH "${shared_definitions_end}" marker_length)

function(read_shared_definitions header output)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/../${header}" contents)
    string(REPLACE "\r\n" "\n" contents "${contents}")
    string(FIND "${contents}" "${shared_definitions_end}" marker_offset)
    if(marker_offset EQUAL -1)
        message(FATAL_ERROR "${header} is missing the shared definitions closing line.")
    endif()

    math(EXPR prefix_length "${marker_offset} + ${marker_length}")
    string(SUBSTRING "${contents}" 0 "${prefix_length}" prefix)
    set("${output}" "${prefix}" PARENT_SCOPE)
endfunction()

read_shared_definitions(ArgumentParser.h argument_parser)
read_shared_definitions(SubCommandParser.h subcommand_parser)
if(NOT argument_parser STREQUAL subcommand_parser)
    message(FATAL_ERROR
        "ArgumentParser.h and SubCommandParser.h have different shared definitions. "
        "Keep both blocks identical through ARGUMENTS_PARSER_SHARED_DEFINITIONS_INCLUDED.")
endif()
