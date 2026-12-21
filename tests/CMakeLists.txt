find_package(doctest CONFIG REQUIRED)

add_executable(
    PicoTorrentTests

    main.cpp
    filesize_test.cpp
    ipfilterline_test.cpp
    localefallback_test.cpp
    version_test.cpp
)

target_include_directories(PicoTorrentTests PRIVATE ${CMAKE_SOURCE_DIR}/src/picotorrent)
target_compile_options(PicoTorrentTests PRIVATE /W4 /WX)
target_link_libraries(PicoTorrentTests PRIVATE PicoTorrentLogic doctest::doctest)

add_test(NAME unit COMMAND PicoTorrentTests)
