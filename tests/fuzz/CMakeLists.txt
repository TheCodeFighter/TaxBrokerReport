# The libFuzzer targets of the parsers. They are built only with
# -DTAXBROKER_BUILD_FUZZERS=ON (Clang): the root CMakeLists.txt adds the sanitizers to every
# project target and skips the tests. Run it with scripts/fuzz.sh.
add_executable(traderepublic_parser_fuzz traderepublic_parser_fuzz.cpp)

target_include_directories(traderepublic_parser_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(traderepublic_parser_fuzz PRIVATE taxbroker_core)

target_compile_options(traderepublic_parser_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(traderepublic_parser_fuzz PRIVATE -fsanitize=fuzzer)

# The libFuzzer target of the Interactive Brokers parser (Flex Query XML).
add_executable(ibkr_parser_fuzz ibkr_parser_fuzz.cpp)

target_include_directories(ibkr_parser_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(ibkr_parser_fuzz PRIVATE taxbroker_ibkr taxbroker_core pugixml::static)

target_compile_options(ibkr_parser_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(ibkr_parser_fuzz PRIVATE -fsanitize=fuzzer)

# The multipart reader and the JSON readers of the local server take untrusted bytes from the
# browser. They are fuzzed next to the parser.
add_executable(multipart_fuzz multipart_fuzz.cpp)

target_include_directories(multipart_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(multipart_fuzz PRIVATE taxbroker_server_lib)

target_compile_options(multipart_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(multipart_fuzz PRIVATE -fsanitize=fuzzer)

add_executable(answers_fuzz answers_fuzz.cpp)

target_include_directories(answers_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(answers_fuzz PRIVATE taxbroker_api taxbroker_core)

target_compile_options(answers_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(answers_fuzz PRIVATE -fsanitize=fuzzer)

# The readers of the files a user supplies: the ECB rate file, the reference files and the
# taxpayer JSON.
add_executable(ecb_fuzz ecb_fuzz.cpp)

target_include_directories(ecb_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(ecb_fuzz PRIVATE taxbroker_core)

target_compile_options(ecb_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(ecb_fuzz PRIVATE -fsanitize=fuzzer)

add_executable(reference_fuzz reference_fuzz.cpp)

target_include_directories(reference_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(reference_fuzz PRIVATE taxbroker_core)

target_compile_options(reference_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(reference_fuzz PRIVATE -fsanitize=fuzzer)

add_executable(taxpayer_fuzz taxpayer_fuzz.cpp)

target_include_directories(taxpayer_fuzz PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(taxpayer_fuzz PRIVATE taxbroker_api taxbroker_core)

target_compile_options(taxpayer_fuzz PRIVATE -fsanitize=fuzzer)
target_link_options(taxpayer_fuzz PRIVATE -fsanitize=fuzzer)
