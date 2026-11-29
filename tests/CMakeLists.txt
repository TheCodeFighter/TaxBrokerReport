# The tests find their fixtures from `__FILE__` (the folder of the test source). The release
# builds rewrite `__FILE__` with the path maps of the root CMakeLists.txt, which belong to the
# programs that are shipped, not to the tests: drop them here (the folder of this file only).
get_property(TBR_TEST_COMPILE_OPTIONS DIRECTORY PROPERTY COMPILE_OPTIONS)
list(FILTER TBR_TEST_COMPILE_OPTIONS EXCLUDE REGEX "file-prefix-map|d1trimfile")
set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "${TBR_TEST_COMPILE_OPTIONS}")

include(FetchContent)
FetchContent_Declare(
  googletest
  URL      https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# For Windows: GoogleTest uses the static C runtime of the project (set in the root CMakeLists.txt),
# so it must not be forced to the shared one.
set(gtest_force_shared_crt OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

# libxml2 is used only by the tests, to check the XML against the FURS schemas. The Docker image
# always has it. A native build without it still builds and runs every test; the schema checks
# then show as skipped (see CONTRIBUTING.md).
find_package(LibXml2)

if(NOT LibXml2_FOUND)
    message(WARNING "libxml2 not found: the XSD validation tests are skipped. "
                    "See CONTRIBUTING.md to install it.")
endif()

# Every test target force-includes the date printer for GoogleTest, so a failed comparison of a
# `Date` does not print through `std::format` (not available before macOS 13.3, see the header).
set(TBR_CHRONO_PRINTERS ${CMAKE_CURRENT_SOURCE_DIR}/support/chrono_printers.hpp)
function(tbr_force_include_chrono_printers aTarget)
    if(MSVC)
        target_compile_options(${aTarget} PRIVATE "/FI${TBR_CHRONO_PRINTERS}")
    else()
        target_compile_options(${aTarget} PRIVATE -include "${TBR_CHRONO_PRINTERS}")
    endif()
endfunction()

# Unit Tests
add_executable(taxbroker_unit_tests
    support/large_allocation_hook.cpp
    support/test_environment.cpp
    unit/answer_json_test.cpp
    unit/application_result_json_test.cpp
    unit/application_result_test.cpp
    unit/application_summaries_test.cpp
    unit/chrono_printers_test.cpp
    unit/failure_resolution_stage_test.cpp
    unit/fee_summary_test.cpp
    unit/http_server_bind_test.cpp
    unit/http_socket_handle_test.cpp
    unit/capital_gains_report_builder_test.cpp
    unit/capital_report_gates_test.cpp
    unit/console_code_page_test.cpp
    unit/corporate_actions_test.cpp
    unit/decision_prompts_test.cpp
    unit/decision_session_test.cpp
    unit/event_metadata_test.cpp
    unit/exact_arithmetic_test.cpp
    unit/import_fixed_point_test.cpp
    unit/isin_change_test.cpp
    unit/stock_merger_test.cpp
    unit/income_report_models_test.cpp
    unit/fifo_basis_property_test.cpp
    unit/fifo_basis_test.cpp
    unit/fifo_matcher_property_test.cpp
    unit/fifo_matcher_test.cpp
    unit/loss_eligibility_test.cpp
    unit/processing_diagnostics_test.cpp
    unit/output_files_test.cpp
    unit/report_command_test.cpp
    unit/currency_test.cpp
    unit/date_utils_test.cpp
    unit/diagnostic_messages_test.cpp
    unit/diagnostics_json_test.cpp
    unit/dividend_failure_test.cpp
    unit/dividend_payments_test.cpp
    unit/dho_xml_writer_test.cpp
    unit/obr_xml_writer_test.cpp
    unit/report_xml_stage_test.cpp
    unit/ordered_tasks_test.cpp
    unit/run_options_test.cpp
    unit/div_xml_writer_test.cpp
    unit/income_classifier_test.cpp
    unit/income_payers_test.cpp
    unit/income_payment_netting_test.cpp
    unit/interest_payments_test.cpp
    unit/other_interest_failure_test.cpp
    unit/ecb_rate_file_test.cpp
    unit/ibkr_equivalence_test.cpp
    unit/ibkr_fixture_test.cpp
    unit/ibkr_parser_test.cpp
    unit/ibkr_rows_to_check_test.cpp
    unit/ibkr_time_test.cpp
    unit/input_file_test.cpp
    unit/official_rate_selection_test.cpp
    unit/quantity_reconciliation_test.cpp
    unit/app_window_test.cpp
    unit/browser_open_test.cpp
    unit/launch_file_test.cpp
    unit/logger_settings_test.cpp
    unit/logger_file_test.cpp
    unit/log_level_routes_test.cpp
    unit/build_info_test.cpp
    unit/cli_log_test.cpp
    unit/exception_kind_test.cpp
    unit/multipart_test.cpp
    unit/request_guard_test.cpp
    unit/server_config_test.cpp
    unit/messages_json_test.cpp
    unit/server_routes_test.cpp
    unit/start_failure_page_test.cpp
    unit/server_static_files_test.cpp
    unit/state_folder_test.cpp
    unit/reference_catalogue_test.cpp
    unit/rejection_json_test.cpp
    unit/run_routes_test.cpp
    unit/report_file_name_test.cpp
    unit/request_json_test.cpp
    unit/kdvp_xml_writer_test.cpp
    unit/statement_merger_property_test.cpp
    unit/statement_merger_test.cpp
    unit/left_out_instruments_test.cpp
    unit/left_out_rows_test.cpp
    unit/tax_classifier_test.cpp
    unit/tax_estimate_test.cpp
    unit/tax_processor_test.cpp
    unit/taxpayer_file_test.cpp
    unit/taxpayer_json_test.cpp
    unit/profile_json_test.cpp
    unit/profile_routes_test.cpp
    unit/profile_store_test.cpp
    unit/trade_conversion_test.cpp
    unit/parser_checks_test.cpp
    unit/traderepublic_parser_test.cpp
    unit/csv_text_reader_test.cpp
    unit/numeric_util_test.cpp
    unit/obr_schema_test.cpp
    unit/split_ratio_test.cpp
    unit/support_report_json_test.cpp
    unit/country_codes_test.cpp
    unit/tax_number_test.cpp
)

tbr_force_include_chrono_printers(taxbroker_unit_tests)

target_include_directories(taxbroker_unit_tests PRIVATE 
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(taxbroker_unit_tests
    PRIVATE
    taxbroker_core
    taxbroker_api
    taxbroker_cli
    taxbroker_ibkr
    taxbroker_service
    taxbroker_server_lib
    taxbroker_server_security
    taxbroker_xml
    GTest::gtest_main
    nlohmann_json::nlohmann_json
    pugixml::static
)

target_compile_definitions(taxbroker_unit_tests
    PRIVATE
    TAXBROKER_SCHEMA_DIR="${CMAKE_SOURCE_DIR}/resources/xml/schemas"
)

tbr_add_windows_manifest(taxbroker_unit_tests)

# The access lists, owners, links and junctions of the private files and folders on Windows.
if(WIN32)
    target_sources(taxbroker_unit_tests PRIVATE
        unit/windows_private_file_test.cpp
        unit/console_close_test.cpp)
endif()

if(LibXml2_FOUND)
    target_link_libraries(taxbroker_unit_tests PRIVATE LibXml2::LibXml2)
    target_compile_definitions(taxbroker_unit_tests PRIVATE TAXBROKER_HAS_LIBXML2)
endif()

# The discovery runs the test program once during the build; the first start of a large Debug
# program on a Windows runner (virus scan) can need longer than the 5 seconds of the default.
gtest_discover_tests(taxbroker_unit_tests DISCOVERY_TIMEOUT 60 PROPERTIES LABELS unit)

# Integration Tests
add_executable(taxbroker_integration_tests
    integration/application_result_integration_test.cpp
    integration/application_run_integration_test.cpp
    integration/developer_export_integration_test.cpp
    integration/cli_report_integration_test.cpp
    integration/corporate_action_integration_test.cpp
    integration/ecb_rate_file_integration_test.cpp
    integration/fifo_matching_integration_test.cpp
    integration/full_pipeline_integration_test.cpp
    integration/historical_scenario_integration_test.cpp
    integration/ibkr_pipeline_integration_test.cpp
    integration/income_reports_integration_test.cpp
    integration/income_xml_integration_test.cpp
    integration/kdvp_xml_integration_test.cpp
    integration/loss_eligibility_integration_test.cpp
    integration/mixed_broker_integration_test.cpp
    integration/processor_history_integration_test.cpp
    integration/reporting_year_integration_test.cpp
    integration/unit_evidence_integration_test.cpp
    integration/statement_merger_integration_test.cpp
    integration/support_report_integration_test.cpp
    support/test_environment.cpp
)

# The four server suites (ServerTest, ServerRunTest, ServerStopTest and the mixed-upload file) use
# POSIX headers and put the launch file, the log and the profile in a test folder through the XDG
# variables: macOS ignores them and Windows replaces them by the system's folder, so a test cannot
# redirect them there. They are built and run on Linux only (the native Windows and macOS jobs run
# the other integration suites).
if(UNIX AND NOT APPLE)
    target_sources(taxbroker_integration_tests PRIVATE
        integration/server_mixed_run_test.cpp
        integration/server_run_test.cpp
        integration/server_stop_test.cpp
        integration/server_test.cpp
    )
endif()

tbr_force_include_chrono_printers(taxbroker_integration_tests)

target_include_directories(taxbroker_integration_tests PRIVATE 
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(taxbroker_integration_tests
    PRIVATE
    taxbroker_core
    taxbroker_api
    taxbroker_cli
    taxbroker_ibkr
    taxbroker_server_lib
    taxbroker_service
    taxbroker_xml
    GTest::gtest_main
    nlohmann_json::nlohmann_json
    pugixml::static
)

target_compile_definitions(taxbroker_integration_tests
    PRIVATE
    TAXBROKER_SCHEMA_DIR="${CMAKE_SOURCE_DIR}/resources/xml/schemas"
)

tbr_add_windows_manifest(taxbroker_integration_tests)

if(LibXml2_FOUND)
    target_link_libraries(taxbroker_integration_tests PRIVATE LibXml2::LibXml2)
    target_compile_definitions(taxbroker_integration_tests PRIVATE TAXBROKER_HAS_LIBXML2)
endif()

gtest_discover_tests(taxbroker_integration_tests PROPERTIES LABELS integration)

# The parse mode tests are their own program: they need no server code, so the native Windows and
# macOS jobs build and run them while the server suites stay Linux-only.
add_executable(taxbroker_parse_mode_tests
    integration/parse_mode_equivalence_test.cpp
)

tbr_force_include_chrono_printers(taxbroker_parse_mode_tests)

target_include_directories(taxbroker_parse_mode_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CSV_PARSER_INCLUDE_DIR}
)

target_link_libraries(taxbroker_parse_mode_tests
    PRIVATE
    taxbroker_core
    taxbroker_api
    taxbroker_cli
    taxbroker_ibkr
    taxbroker_service
    taxbroker_xml
    GTest::gtest_main
    nlohmann_json::nlohmann_json
    pugixml::static
)

tbr_add_windows_manifest(taxbroker_parse_mode_tests)

gtest_discover_tests(taxbroker_parse_mode_tests PROPERTIES LABELS integration)

# The real taxbroker executable on the synthetic CLI fixture, against a golden XML file.
add_test(NAME CliReport.Binary
    COMMAND ${CMAKE_COMMAND}
        -DCLI=$<TARGET_FILE:taxbroker>
        -DFIXTURE_DIR=${CMAKE_SOURCE_DIR}/tests/test_data/cli
        -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/cli-report-output
        -P ${CMAKE_SOURCE_DIR}/tests/support/check_cli_report.cmake
)
set_tests_properties(CliReport.Binary PROPERTIES LABELS integration)

# The public API boundary. Each probe is one file that includes an internal header, built with the
# include directories and libraries of the real target (read from it, so they cannot drift). The
# probe is not part of the normal build; the test builds it and passes only when the compiler
# reports that very header as missing, so a build that fails for another reason does not pass.
# The label is boundary, not unit: the test runs cmake --build, which would rebuild the backend
# from a restored build tree in CI, so CI runs it right after the build (see ci.yml).
# One lock: two builds in the same build folder must not run at the same time.
set(BOUNDARY_PROBES
    "CliCannotIncludeInternal|taxbroker_cli|cli_includes_internal|fifo_matcher"
    "ServerCannotIncludeInternal|taxbroker_server|server_includes_internal|traderepublic_parser"
)

foreach(PROBE ${BOUNDARY_PROBES})
    string(REPLACE "|" ";" PROBE_PARTS ${PROBE})
    list(GET PROBE_PARTS 0 PROBE_TEST)
    list(GET PROBE_PARTS 1 PROBE_TARGET)
    list(GET PROBE_PARTS 2 PROBE_SOURCE)
    list(GET PROBE_PARTS 3 PROBE_HEADER)
    set(PROBE_NAME boundary_${PROBE_SOURCE})
    # The "header missing" text of Clang, GCC and MSVC; the test passes when one matches.
    set(PROBE_PATTERNS
        "${PROBE_HEADER}\\.hpp'? file not found"
        "${PROBE_HEADER}\\.hpp: No such file"
        "Cannot open include file: '[a-z]+/${PROBE_HEADER}"
    )

    add_library(${PROBE_NAME} OBJECT EXCLUDE_FROM_ALL boundary/${PROBE_SOURCE}.cpp)
    target_include_directories(${PROBE_NAME} PRIVATE
        "$<TARGET_PROPERTY:${PROBE_TARGET},INCLUDE_DIRECTORIES>")
    target_link_libraries(${PROBE_NAME} PRIVATE
        "$<TARGET_PROPERTY:${PROBE_TARGET},LINK_LIBRARIES>")

    # --config is needed for a multi-config generator (Visual Studio); others ignore it.
    add_test(NAME PublicApiBoundary.${PROBE_TEST}
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --config $<CONFIG>
                --target ${PROBE_NAME})
    set_tests_properties(PublicApiBoundary.${PROBE_TEST} PROPERTIES
        LABELS boundary
        RESOURCE_LOCK boundary_build
        PASS_REGULAR_EXPRESSION "${PROBE_PATTERNS}")
endforeach()

# An include that goes up a folder (#include "../processors/x.hpp") resolves next to the file and
# gets past the include-path probes above. No compile, so no build lock.
add_test(NAME PublicApiBoundary.NoParentIncludes
    COMMAND ${CMAKE_COMMAND}
        -DROOT=${CMAKE_SOURCE_DIR}
        -DCLI_DIR=${CMAKE_SOURCE_DIR}/src/cli
        -DSERVER_DIR=${CMAKE_SOURCE_DIR}/src/server
        -P ${CMAKE_SOURCE_DIR}/tests/support/check_parent_includes.cmake)
set_tests_properties(PublicApiBoundary.NoParentIncludes PROPERTIES
    LABELS boundary
    FAIL_REGULAR_EXPRESSION "An include goes up a folder")
