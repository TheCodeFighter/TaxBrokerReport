cmake_minimum_required(VERSION 3.24)
project(TaxBrokerReport VERSION 2.0.0 LANGUAGES CXX)

# The stage of this release shown next to the version in the footer, the log and the support
# report: `beta`, or empty for a stable release. The version number itself (packages, `--version`,
# the release tag) never carries it. Change it with the version, before the tag (release.md).
set(TBR_RELEASE_STAGE "beta")

if(MSVC)
    # For the icon and the version information of the Windows programs.
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    # /utf-8: the sources hold UTF-8 text (Slovenian letters) and spdlog's fmt needs it. /sdl and
    # /guard:cf (Control Flow Guard) are on in every build, so the tests run the code that ships.
    add_compile_options(/W4 /WX /utf-8 /sdl /guard:cf)
    # CET shadow stack, and system DLLs only from the system folder, so a planted DLL next to the
    # program is not loaded. ASLR, high-entropy ASLR and DEP are on by default.
    add_link_options(/guard:cf /CETCOMPAT /DEPENDENTLOADFLAG:0x800)
    # The static C runtime (/MT, /MTd), as the release is built; set before the dependencies so
    # that every library of the build uses the same one (policy CMP0091).
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

    # The standard library checks bounds and preconditions (hardened mode). It needs the library of
    # Visual Studio 2022 17.14 (compiler version 19.44); an older one would ignore the macro.
    if(MSVC_VERSION LESS 1944)
        message(FATAL_ERROR "Visual Studio 2022 17.14 or newer is needed (MSVC_VERSION ${MSVC_VERSION}).")
    endif()

    add_compile_definitions(_MSVC_STL_HARDENING=1)

    # No build folder in a release program: the source and build folders are cut from `__FILE__`,
    # the link is reproducible (/Brepro) and the program names its PDB by file name only. Not in
    # Debug builds, which are for the debugger.
    # No trailing backslash: it would escape the closing quote of the option on a command line.
    file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}" TBR_NATIVE_SOURCE_DIR)
    file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}" TBR_NATIVE_BINARY_DIR)
    add_compile_options("$<$<NOT:$<CONFIG:Debug>>:/d1trimfile:${TBR_NATIVE_SOURCE_DIR}>"
                        "$<$<NOT:$<CONFIG:Debug>>:/d1trimfile:${TBR_NATIVE_BINARY_DIR}>")
    add_link_options("$<$<NOT:$<CONFIG:Debug>>:/Brepro>"
                     "$<$<NOT:$<CONFIG:Debug>>:/PDBALTPATH:%_PDB%>")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Werror -Wno-missing-field-initializers)
else() # GCC
    add_compile_options(-Wall -Wextra -Wpedantic -Werror -Wno-missing-field-initializers)
endif()

if(WIN32)
    # No min and max macros from windows.h (they break std::min), a small windows.h, and Windows
    # 10 as the lowest version (Asio prints a message when it is not set).
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
endif()

# The application manifest of Windows (UTF-8 code page, long paths): MSVC merges a `.manifest`
# source into the program. Every program, also the test programs, gets it, so the tests run with
# the code page that ships. Nothing on the other platforms.
function(tbr_add_windows_manifest aTarget)
    if(MSVC)
        target_sources(${aTarget} PRIVATE ${CMAKE_SOURCE_DIR}/resources/windows/taxbroker.manifest)
    endif()
endfunction()

# The icon and the version information of a Windows program (resources/windows/taxbroker.rc.in):
# what Explorer, the task bar and SmartScreen show. aInternalName is the program name without
# `.exe`. Nothing on the other platforms.
function(tbr_add_windows_resources aTarget aInternalName aDescription)
    if(MSVC)
        set(TBR_ICON_FILE ${CMAKE_SOURCE_DIR}/resources/windows/taxbroker.ico)
        set(TBR_INTERNAL_NAME ${aInternalName})
        set(TBR_FILE_DESCRIPTION ${aDescription})
        set(TBR_RC_FILE ${CMAKE_BINARY_DIR}/windows_resources/${aInternalName}.rc)

        # The icon path in a resource script needs doubled backslashes or forward slashes: the
        # forward slashes of CMake paths are fine.
        configure_file(${CMAKE_SOURCE_DIR}/resources/windows/taxbroker.rc.in ${TBR_RC_FILE} @ONLY)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TBR_ICON_FILE})
        target_sources(${aTarget} PRIVATE ${TBR_RC_FILE})
        set_source_files_properties(${TBR_RC_FILE} PROPERTIES OBJECT_DEPENDS ${TBR_ICON_FILE})
    endif()
endfunction()

option(BUILD_DEBUG_TOOLS "Build local debugging tools" OFF)
# The unit and integration tests. The production image turns them off: it ships only the two
# executables, so it needs neither GoogleTest nor libxml2.
option(TAXBROKER_BUILD_TESTS "Build the unit and integration tests" ON)
# The libFuzzer targets (tests/fuzz) with AddressSanitizer and UndefinedBehaviorSanitizer on every
# project target. Clang only. This build has no unit or integration tests; use scripts/fuzz.sh.
option(TAXBROKER_BUILD_FUZZERS "Build the libFuzzer targets with sanitizers (Clang only)" OFF)

if(TAXBROKER_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "TAXBROKER_BUILD_FUZZERS needs Clang (libFuzzer).")
    endif()

    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined
                        -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # OpenSSF hardening flags. Linux only: the linker flags are GNU ld/lld options.
    # Alpine already sets stack protector, clash protection and RELRO; named here anyway.
    # No -fcf-protection: musl and libstdc++.a lack CET, so nothing would be protected.
    add_compile_options(-fstack-protector-strong -fstack-clash-protection)
    add_compile_definitions(_GLIBCXX_ASSERTIONS)
    # Alpine defines _FORTIFY_SOURCE=2, so undefine it first (-Werror fails on a redefinition).
    # One call, because add_compile_definitions would put -D before -U on the command line.
    # The fortify headers act only when optimizing, so not in Debug builds (and glibc warns, which
    # -Werror turns into an error, when fortify is on without optimization).
    # Not for fuzzers: ASan checks the same calls.
    if(NOT TAXBROKER_BUILD_FUZZERS)
        add_compile_options("$<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE>"
                            "$<$<NOT:$<CONFIG:Debug>>:-D_FORTIFY_SOURCE=3>")
    endif()
    # Relocations resolved at start and read-only; non-executable stack.
    add_link_options(LINKER:-z,relro,-z,now LINKER:-z,noexecstack)
endif()

if(APPLE)
    # The libc++ checks that are cheap enough to keep in a release (bounds of operator[] and front,
    # null pointers, valid ranges). The system library of macOS is not built with them; the macro
    # makes the headers check, so the programs trap instead of reading outside a container.
    add_compile_definitions(_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
endif()

if(NOT MSVC)
    # No build folder in a release program: `__FILE__` and the debug information name the source
    # folder as `.` and the build and download folders as `build` and `deps`. The last matching map
    # wins, so the folders inside the source folder come after it. Not in Debug builds (the
    # debugger and the coverage tools need the real paths).
    set(TBR_PREFIX_MAPS "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
    list(APPEND TBR_PREFIX_MAPS "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")

    if(FETCHCONTENT_BASE_DIR)
        list(APPEND TBR_PREFIX_MAPS "-ffile-prefix-map=${FETCHCONTENT_BASE_DIR}=deps")
    endif()

    foreach(TBR_PREFIX_MAP IN LISTS TBR_PREFIX_MAPS)
        add_compile_options("$<$<NOT:$<CONFIG:Debug>>:${TBR_PREFIX_MAP}>")
    endforeach()
endif()

# Boost error codes keep the source file and line of the place that made them; that would put the
# folder of the Boost headers (the vcpkg folder of the build machine) into the program.
add_compile_definitions(BOOST_DISABLE_CURRENT_LOCATION)

include(FetchContent)

# The static release executables contain these dependencies: when one is added or its version
# changes, update THIRD_PARTY_NOTICES.txt, packaging/sbom.cdx.json.in and scripts/check_sbom.sh.
find_package(Boost CONFIG REQUIRED)

# Every download is pinned by a SHA-256 hash. The versions are variables so that the SBOM template
# (packaging/sbom.cdx.json.in) reads them from here. A new hash must come from the release file,
# never from a download that failed the old one.
set(TBR_SPDLOG_VERSION 1.15.3)
set(TBR_CSV_PARSER_VERSION 2.5.2)
set(TBR_NLOHMANN_JSON_VERSION 3.12.0)
set(TBR_PUGIXML_VERSION 1.16)
set(TBR_SPDLOG_SHA256 15a04e69c222eb6c01094b5c7ff8a249b36bb22788d72519646fb85feb267e67)
set(TBR_CSV_PARSER_SHA256 d28b5d474e4d46c0b04348f6b1ba11dd9212de10dd2231161888fd9d38254ed1)
set(TBR_NLOHMANN_JSON_SHA256 42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
set(TBR_PUGIXML_SHA256 4cee1ca4aad395170f4c7a07824f3bdd41f28316c6e1e1090a1425b278ec0b4b)

FetchContent_Declare(
    spdlog
    URL https://github.com/gabime/spdlog/archive/refs/tags/v${TBR_SPDLOG_VERSION}.tar.gz
    URL_HASH SHA256=${TBR_SPDLOG_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# The log file is opened close-on-exec, so the browser that the server starts does not keep it.
set(SPDLOG_PREVENT_CHILD_FD ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(spdlog)

FetchContent_Declare(
    csv_parser
    URL https://github.com/vincentlaucsb/csv-parser/releases/download/${TBR_CSV_PARSER_VERSION}/csv.hpp
    URL_HASH SHA256=${TBR_CSV_PARSER_SHA256}
    DOWNLOAD_NO_EXTRACT TRUE
    SOURCE_SUBDIR no-cmake-project
)

FetchContent_MakeAvailable(csv_parser)

set(CSV_PARSER_INCLUDE_DIR "${csv_parser_SOURCE_DIR}")

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v${TBR_NLOHMANN_JSON_VERSION}/json.tar.xz
    URL_HASH SHA256=${TBR_NLOHMANN_JSON_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
    pugixml
    URL https://github.com/zeux/pugixml/releases/download/v${TBR_PUGIXML_VERSION}/pugixml-${TBR_PUGIXML_VERSION}.tar.gz
    URL_HASH SHA256=${TBR_PUGIXML_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(pugixml)

# The SBOM (CycloneDX) of the programs of this build: the libraries inside them with the versions
# and hashes named above. It is written to the build folder and shipped next to each package
# (scripts/check_sbom.sh checks it against THIRD_PARTY_NOTICES.txt). Nothing in it changes between
# two configures of the same sources, so the packages stay reproducible.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(TBR_SBOM_OS linux)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(TBR_SBOM_OS windows)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(TBR_SBOM_OS macos)
else()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" TBR_SBOM_OS)
endif()

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" TBR_SBOM_CPU)

if(TBR_SBOM_CPU MATCHES "^(amd64|x64)$")
    set(TBR_SBOM_CPU x86_64)
elseif(TBR_SBOM_CPU STREQUAL "arm64" AND TBR_SBOM_OS STREQUAL "linux")
    set(TBR_SBOM_CPU aarch64)
elseif(TBR_SBOM_CPU STREQUAL "aarch64" AND TBR_SBOM_OS STREQUAL "macos")
    set(TBR_SBOM_CPU arm64)
endif()

set(TBR_SBOM_PLATFORM "${TBR_SBOM_OS}-${TBR_SBOM_CPU}")

# Package URLs (the `@` before a version cannot be written in the template, where `@` marks a
# variable).
set(TBR_PURL_TAXBROKER "pkg:github/TheCodeFighter/TaxBrokerReport@v${PROJECT_VERSION}")
set(TBR_PURL_SPDLOG "pkg:github/gabime/spdlog@v${TBR_SPDLOG_VERSION}")
set(TBR_PURL_CSV_PARSER "pkg:github/vincentlaucsb/csv-parser@${TBR_CSV_PARSER_VERSION}")
set(TBR_PURL_NLOHMANN_JSON "pkg:github/nlohmann/json@v${TBR_NLOHMANN_JSON_VERSION}")
set(TBR_PURL_PUGIXML "pkg:github/zeux/pugixml@v${TBR_PUGIXML_VERSION}")
set(TBR_PURL_BOOST "pkg:generic/boost@${Boost_VERSION}")

# Preact is bundled from the frontend lock file; its integrity there is a base64 SHA-512.
file(READ "${CMAKE_SOURCE_DIR}/frontend/package-lock.json" TBR_FRONTEND_LOCK)
string(JSON TBR_PREACT_VERSION GET "${TBR_FRONTEND_LOCK}" packages node_modules/preact version)
string(JSON TBR_PREACT_INTEGRITY GET "${TBR_FRONTEND_LOCK}" packages node_modules/preact integrity)
set(TBR_PURL_PREACT "pkg:npm/preact@${TBR_PREACT_VERSION}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/frontend/package-lock.json")

# The runtime inside the program: the Linux programs are static (musl and the GCC runtime
# libraries), the Windows programs link the Microsoft runtime statically, the macOS programs use
# the system libraries (nothing of them is in the package).
set(TBR_SBOM_RUNTIME_COMPONENTS "")

if(TBR_SBOM_OS STREQUAL "linux")
    # Alpine's ldd prints "musl libc (<cpu>)" and "Version <x.y.z>" on the error output. A glibc
    # system prints neither, so a native build there has no runtime component.
    execute_process(COMMAND ldd --version
        OUTPUT_VARIABLE TBR_LDD_OUTPUT ERROR_VARIABLE TBR_LDD_ERROR RESULT_VARIABLE TBR_LDD_RESULT
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_STRIP_TRAILING_WHITESPACE)

    if(TBR_LDD_ERROR MATCHES "musl libc.*Version ([0-9]+\\.[0-9]+\\.[0-9]+)")
        set(TBR_MUSL_VERSION "${CMAKE_MATCH_1}")
        string(APPEND TBR_SBOM_RUNTIME_COMPONENTS ",
    {
      \"type\": \"library\",
      \"bom-ref\": \"musl\",
      \"name\": \"musl\",
      \"version\": \"${TBR_MUSL_VERSION}\",
      \"licenses\": [{ \"license\": { \"id\": \"MIT\" } }],
      \"purl\": \"pkg:generic/musl@${TBR_MUSL_VERSION}\"
    }")
    endif()

    # The folder of libgcc.a is named after the GCC version (the build uses Clang with the GCC
    # runtime libraries).
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libgcc.a
        OUTPUT_VARIABLE TBR_LIBGCC_PATH OUTPUT_STRIP_TRAILING_WHITESPACE)

    if(TBR_LIBGCC_PATH MATCHES "/gcc/[^/]+/([0-9]+\\.[0-9]+\\.[0-9]+)/")
        set(TBR_GCC_RUNTIME_VERSION "${CMAKE_MATCH_1}")
        string(APPEND TBR_SBOM_RUNTIME_COMPONENTS ",
    {
      \"type\": \"library\",
      \"bom-ref\": \"gcc-runtime\",
      \"name\": \"gcc-runtime\",
      \"version\": \"${TBR_GCC_RUNTIME_VERSION}\",
      \"licenses\": [{ \"expression\": \"GPL-3.0-or-later WITH GCC-exception-3.1\" }],
      \"purl\": \"pkg:generic/gcc-runtime@${TBR_GCC_RUNTIME_VERSION}\"
    }")
    endif()
elseif(TBR_SBOM_OS STREQUAL "windows")
    string(APPEND TBR_SBOM_RUNTIME_COMPONENTS ",
    {
      \"type\": \"library\",
      \"bom-ref\": \"msvc-runtime\",
      \"name\": \"msvc-runtime\",
      \"version\": \"${CMAKE_CXX_COMPILER_VERSION}\",
      \"purl\": \"pkg:generic/msvc-runtime@${CMAKE_CXX_COMPILER_VERSION}\"
    }")
endif()

# The serial number of the SBOM (the attestation action needs it). It is derived from the version
# and the platform, so a build stays reproducible and each platform has its own.
string(UUID TBR_SBOM_SERIAL NAMESPACE "3e671687-395b-41f5-a30f-a58921a69b79"
    NAME "taxbroker-${PROJECT_VERSION}-${TBR_SBOM_PLATFORM}" TYPE SHA1)
configure_file("${CMAKE_SOURCE_DIR}/packaging/sbom.cdx.json.in"
    "${CMAKE_BINARY_DIR}/taxbroker.cdx.json" @ONLY)

enable_testing()

add_subdirectory(src)
if(BUILD_DEBUG_TOOLS)
    add_subdirectory(tools)
endif()
if(TAXBROKER_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
elseif(TAXBROKER_BUILD_TESTS)
    add_subdirectory(tests)
endif()
