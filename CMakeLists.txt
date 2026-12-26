cmake_minimum_required(VERSION 3.21...4.4)

set(VCPKG_OVERLAY_TRIPLETS ${CMAKE_CURRENT_SOURCE_DIR}/vendor/vcpkg-overlays/triplets)

# vcpkg is located via VCPKG_ROOT unless a toolchain file is given explicitly
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(NOT DEFINED ENV{VCPKG_ROOT})
        message(FATAL_ERROR "Set VCPKG_ROOT to a vcpkg installation or pass CMAKE_TOOLCHAIN_FILE")
    endif()
    file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}" PICO_VCPKG_ROOT)
    set(CMAKE_TOOLCHAIN_FILE "${PICO_VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "Vcpkg toolchain file")
endif()

project(PicoTorrent VERSION 0.26.0)

set(CMAKE_CXX_STANDARD 17)

# Static CRT, so no VC++ Redistributable is needed (must match VCPKG_CRT_LINKAGE)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# --------- build info: version from project(), branch and commit from git
set(PICO_GIT_BRANCH    "unknown")
set(PICO_GIT_COMMITISH "unknown")

find_package(Git QUIET)

function(pico_git out_var)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} ${ARGN}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(result EQUAL 0)
        set(${out_var} "${output}" PARENT_SCOPE)
    endif()
endfunction()

if(GIT_FOUND)
    pico_git(PICO_GIT_BRANCH    rev-parse --abbrev-ref HEAD)
    pico_git(PICO_GIT_COMMITISH rev-parse --short=7 HEAD)
    pico_git(PICO_GIT_DIR       rev-parse --absolute-git-dir)

    # Re-run configure when HEAD moves, so the commit stays current
    if(EXISTS "${PICO_GIT_DIR}/logs/HEAD")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PICO_GIT_DIR}/logs/HEAD")
    endif()
endif()
# -----------------------

# pico components
add_subdirectory(src/pql)

# vcpkg packages
find_package(Boost                      REQUIRED COMPONENTS log)
find_package(fmt                 CONFIG REQUIRED)
find_package(LibtorrentRasterbar CONFIG REQUIRED)
find_package(nlohmann_json       CONFIG REQUIRED)
find_package(unofficial-sqlite3  CONFIG REQUIRED)
find_package(wxWidgets           CONFIG REQUIRED)

# Generate buildinfo file
set(PICO_BUILDINFO_CPP "${CMAKE_BINARY_DIR}/buildinfo.cpp")
configure_file("${CMAKE_SOURCE_DIR}/src/picotorrent/buildinfo.cpp.in" "${PICO_BUILDINFO_CPP}" @ONLY)
set_source_files_properties("${PICO_BUILDINFO_CPP}" PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/src/picotorrent")

# Debug flags
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Zi")

# Release flags
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /Zi")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "/DEBUG /INCREMENTAL:NO /MAP /OPT:REF /OPT:ICF")
set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "/DEBUG /INCREMENTAL:NO /MAP /OPT:REF /OPT:ICF")

# Embed translations as LANGFILE resources named by locale (rc uppercases names)
file(GLOB PICO_LANG_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/lang/*.json")
set(PICO_LANG_RC "${CMAKE_BINARY_DIR}/lang.rc")
set(PICO_LANG_RC_CONTENT "")

foreach(lang_file ${PICO_LANG_FILES})
    get_filename_component(lang_locale "${lang_file}" NAME_WE)
    string(APPEND PICO_LANG_RC_CONTENT "${lang_locale} LANGFILE \"${lang_file}\"\n")
endforeach()

file(CONFIGURE OUTPUT "${PICO_LANG_RC}" CONTENT "${PICO_LANG_RC_CONTENT}" @ONLY)
set_source_files_properties("${PICO_LANG_RC}" PROPERTIES OBJECT_DEPENDS "${PICO_LANG_FILES}")

# rc reports only #include files as dependencies, not the files it embeds
file(GLOB PICO_RESOURCE_FILES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/res/*.ico"
    "${CMAKE_SOURCE_DIR}/res/dbmigrations/*.sql"
)
set_source_files_properties(src/picotorrent/resources.rc PROPERTIES OBJECT_DEPENDS "${PICO_RESOURCE_FILES}")

# Logic without wxWidgets and libtorrent, linked by the app and the unit tests
add_library(
    PicoTorrentLogic
    STATIC

    src/picotorrent/core/filesize.cpp
    src/picotorrent/core/ipfilterline.cpp
    src/picotorrent/core/localefallback.cpp
    src/picotorrent/core/version.cpp
)

target_compile_definitions(
    PicoTorrentLogic
    PUBLIC
    -D_UNICODE
    -D_WIN32
    -D_WIN32_WINNT=0x0A00
    -DNOMINMAX
    -DUNICODE
    -DWIN32
    -DWIN32_LEAN_AND_MEAN
)

target_compile_options(PicoTorrentLogic PRIVATE /guard:cf /W4 /WX)

add_executable(
    PicoTorrent
    WIN32

    src/picotorrent/application.cpp
    ${PICO_BUILDINFO_CPP}
    src/picotorrent/main.cpp
    src/picotorrent/persistencemanager.cpp
    src/picotorrent/application.manifest
    src/picotorrent/resources.rc
    ${PICO_LANG_RC}

    # BitTorrent
    src/picotorrent/bittorrent/session.cpp
    src/picotorrent/bittorrent/torrenthandle.cpp

    # Core
    src/picotorrent/core/configuration.cpp
    src/picotorrent/core/database.cpp
    src/picotorrent/core/environment.cpp
    src/picotorrent/core/utils.cpp

    # Http
    src/picotorrent/http/httpclient.cpp

    # IPC
    src/picotorrent/ipc/applicationoptionsconnection.cpp
    src/picotorrent/ipc/server.cpp

    # Dialogs
    src/picotorrent/ui/dialogs/aboutdialog.cpp
    src/picotorrent/ui/dialogs/addmagnetlinkdialog.cpp
    src/picotorrent/ui/dialogs/addtrackerdialog.cpp
    src/picotorrent/ui/dialogs/addtorrentdialog.cpp
    src/picotorrent/ui/dialogs/createtorrentdialog.cpp
    src/picotorrent/ui/dialogs/listeninterfacedialog.cpp
    src/picotorrent/ui/dialogs/preferencesadvancedpage.cpp
    src/picotorrent/ui/dialogs/preferencesconnectionpage.cpp
    src/picotorrent/ui/dialogs/preferencesdialog.cpp
    src/picotorrent/ui/dialogs/preferencesdownloadspage.cpp
    src/picotorrent/ui/dialogs/preferencesgeneralpage.cpp
    src/picotorrent/ui/dialogs/preferenceslabelspage.cpp
    src/picotorrent/ui/dialogs/preferencesproxypage.cpp
    src/picotorrent/ui/dialogs/textoutputdialog.cpp

    # Filters
    src/picotorrent/ui/filters/pqltorrentfilter.cpp

    # Models
    src/picotorrent/ui/models/filestoragemodel.cpp
    src/picotorrent/ui/models/peerlistmodel.cpp
    src/picotorrent/ui/models/torrentlistmodel.cpp
    src/picotorrent/ui/models/trackerlistmodel.cpp

    # Persistence
    src/picotorrent/ui/persistence/persistenttorrentlistview.cpp

    # UI
    src/picotorrent/ui/console.cpp
    src/picotorrent/ui/formatting.cpp
    src/picotorrent/ui/mainframe.cpp
    src/picotorrent/ui/statusbar.cpp
    src/picotorrent/ui/taskbaricon.cpp
    src/picotorrent/ui/torrentcontextmenu.cpp
    src/picotorrent/ui/torrentdetailsfilespanel.cpp
    src/picotorrent/ui/torrentdetailsoverviewpanel.cpp
    src/picotorrent/ui/torrentdetailspeerspanel.cpp
    src/picotorrent/ui/torrentdetailstrackerspanel.cpp
    src/picotorrent/ui/torrentdetailsview.cpp
    src/picotorrent/ui/torrentfilelistview.cpp
    src/picotorrent/ui/torrentlistview.cpp
    src/picotorrent/ui/translator.cpp
    src/picotorrent/ui/updatechecker.cpp

    # Widgets
    src/picotorrent/ui/widgets/pieceprogressbar.cpp

    # Win32 specific stuff
    src/picotorrent/ui/win32/openfiledialog.cpp
)

target_compile_definitions(
    PicoTorrent
    PRIVATE
    -D_UNICODE
    -D_WIN32
    -D_WIN32_WINNT=0x0A00
    -DNOMINMAX
    -DUNICODE
    -DWIN32
    -DWIN32_LEAN_AND_MEAN

    -DPICO_GIT_COMMITISH=${PICO_GIT_COMMITISH}
    -DPICO_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    -DPICO_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    -DPICO_VERSION_PATCH=${PROJECT_VERSION_PATCH}

    -DwxNO_IMPLICIT_WXSTRING_ENCODING
)

target_compile_options(PicoTorrent PRIVATE /guard:cf /W4 /w14800 /WX)

target_link_libraries(
    PicoTorrent

    PRIVATE

    # boost
    Boost::boost
    Boost::log

    # wxWidgets
    wx::core wx::base wx::propgrid

    # Windows
    Comctl32
    crypt32
    iphlpapi
    legacy_stdio_definitions
    propsys
    shlwapi
    wininet
    winhttp

    # fmt
    fmt::fmt

    # nlohmann-json
    nlohmann_json::nlohmann_json

    # Rasterbar-libtorrent
    LibtorrentRasterbar::torrent-rasterbar

    # PQL
    PicoTorrentPQL

    PicoTorrentLogic

    unofficial::sqlite3::sqlite3
)

# --------- tests: run with ctest --preset x64-release
include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

find_program(NODE_EXECUTABLE node)

if(NODE_EXECUTABLE)
    add_test(
        NAME i18n
        COMMAND ${NODE_EXECUTABLE} scripts/i18n-check.ts
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )

    add_test(
        NAME smoke
        COMMAND ${NODE_EXECUTABLE} scripts/test-smoke.ts $<TARGET_FILE:PicoTorrent>
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )

    set_tests_properties(smoke PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
else()
    message(STATUS "Node.js not found, the tests that need it are skipped")
endif()

# --------- license texts, shipped next to the exe
configure_file("${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_BINARY_DIR}/LICENSE.txt" COPYONLY)

set(PICO_LICENSES "PicoTorrent.exe contains the following third-party libraries.\n")

function(pico_add_license name file)
    file(READ "${file}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    string(STRIP "${text}" text)
    string(REPEAT "=" 80 line)
    set(PICO_LICENSES "${PICO_LICENSES}\n${line}\n${name}\n${line}\n\n${text}\n" PARENT_SCOPE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
endfunction()

set(PICO_VCPKG_SHARE "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share")

# Everything that is linked into the exe, see PicoTorrent.map
pico_add_license("ANTLR 4"       "${CMAKE_SOURCE_DIR}/vendor/antlr4/LICENSE.txt")
pico_add_license("Boost"         "${PICO_VCPKG_SHARE}/boost-log/copyright")
pico_add_license("fmt"           "${PICO_VCPKG_SHARE}/fmt/copyright")
pico_add_license("libpng"        "${PICO_VCPKG_SHARE}/libpng/copyright")
pico_add_license("libtorrent"    "${PICO_VCPKG_SHARE}/libtorrent/copyright")
pico_add_license("NanoSVG"       "${PICO_VCPKG_SHARE}/nanosvg/copyright")
pico_add_license("nlohmann/json" "${PICO_VCPKG_SHARE}/nlohmann-json/copyright")
pico_add_license("OpenSSL"       "${PICO_VCPKG_SHARE}/openssl/copyright")
pico_add_license("SQLite"        "${PICO_VCPKG_SHARE}/sqlite3/copyright")
# A part of libtorrent, vcpkg does not install its license
pico_add_license("try_signal"    "${CMAKE_SOURCE_DIR}/vendor/licenses/try_signal.txt")
pico_add_license("UTF8-CPP"      "${PICO_VCPKG_SHARE}/utfcpp/copyright")
pico_add_license("wxWidgets"     "${PICO_VCPKG_SHARE}/wxwidgets/copyright")
pico_add_license("zlib"          "${PICO_VCPKG_SHARE}/zlib/copyright")

file(WRITE "${CMAKE_BINARY_DIR}/THIRD-PARTY-LICENSES.txt" "${PICO_LICENSES}")

# --------- release files: cmake --build --preset x64-release --target dist
find_program(ISCC_EXECUTABLE ISCC HINTS
    "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6"
    "C:/Program Files (x86)/Inno Setup 6"
)

if(ISCC_EXECUTABLE)
    set(PICO_DIST_DIR "${CMAKE_BINARY_DIR}/dist")
    set(PICO_DIST_NAME "PicoTorrent-${PROJECT_VERSION}-x64")

    add_custom_target(
        dist
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${PICO_DIST_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${PICO_DIST_DIR}
        COMMAND ${CMAKE_COMMAND} -E tar cf ${PICO_DIST_DIR}/${PICO_DIST_NAME}.zip --format=zip PicoTorrent.exe LICENSE.txt THIRD-PARTY-LICENSES.txt
        COMMAND ${CMAKE_COMMAND} -E tar cf ${PICO_DIST_DIR}/${PICO_DIST_NAME}.symbols.zip --format=zip PicoTorrent.pdb
        COMMAND ${ISCC_EXECUTABLE} /Qp /DAppVersion=${PROJECT_VERSION} /DBuildDir=${CMAKE_BINARY_DIR} /O${PICO_DIST_DIR} ${CMAKE_SOURCE_DIR}/installer/PicoTorrent.iss
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Building release files in ${PICO_DIST_DIR}"
        VERBATIM
    )
    add_dependencies(dist PicoTorrent)
else()
    message(STATUS "Inno Setup not found, there is no dist target")
endif()
