# libppuc-check: libppuc's validator as an executable of its own (README.md).
#
# Built from a libppuc checkout whose dependencies are staged (platforms/<os>/<arch>/external.sh
# in libppuc), exactly against what libppuc links: its yaml-cpp, its libserialport, its copy of
# io-boards' headers. It is a process of its own, so that its yaml-cpp never meets the core's in
# one process. Without such a checkout it is not built, and the tests that need it are skipped.

get_filename_component(ppuc_config_libppuc_default "${PROJECT_SOURCE_DIR}/../libppuc" ABSOLUTE)
set(PPUC_CONFIG_LIBPPUC_DIR "${ppuc_config_libppuc_default}" CACHE PATH
    "libppuc checkout with staged third-party/, for libppuc-check")

if(APPLE)
    set(libppuc_platform "macos")
elseif(WIN32)
    if(MINGW)
        set(libppuc_platform "win-mingw")
    else()
        set(libppuc_platform "win")
    endif()
else()
    set(libppuc_platform "linux")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
    if(APPLE)
        set(libppuc_arch "arm64")
    else()
        set(libppuc_arch "aarch64")
    endif()
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(libppuc_arch "x86")
else()
    set(libppuc_arch "x64")
endif()

set(libppuc_dir "${PPUC_CONFIG_LIBPPUC_DIR}")
set(libppuc_staged "${libppuc_dir}/third-party")
set(libppuc_lib_dirs
    "${libppuc_staged}/runtime-libs/${libppuc_platform}/${libppuc_arch}"
    "${libppuc_staged}/build-libs/${libppuc_platform}/${libppuc_arch}")

if(NOT EXISTS "${libppuc_dir}/src/PPUC.cpp" OR
   NOT EXISTS "${libppuc_staged}/include/yaml-cpp/yaml.h" OR
   NOT EXISTS "${libppuc_staged}/include/io-boards/PPUCBoardTypes.h")
    message(STATUS "libppuc-check: off (no staged libppuc in '${libppuc_dir}'; run its "
                   "platforms/${libppuc_platform}/${libppuc_arch}/external.sh)")
    return()
endif()

find_library(libppuc_yaml_cpp NAMES yaml-cpp PATHS ${libppuc_lib_dirs} NO_DEFAULT_PATH)
find_library(libppuc_serialport NAMES serialport libserialport serialport64 libserialport64
    PATHS ${libppuc_lib_dirs} NO_DEFAULT_PATH)
if(NOT libppuc_yaml_cpp OR NOT libppuc_serialport)
    message(STATUS "libppuc-check: off (libppuc's staged yaml-cpp or libserialport not found "
                   "in ${libppuc_lib_dirs})")
    return()
endif()

add_executable(libppuc-check
    main.cpp
    "${libppuc_dir}/src/PPUC.cpp"
    "${libppuc_dir}/src/RS485Comm.cpp"
)
# Since libppuc 538bfdf the bus is a transport of its own (a serial port, or the board
# simulator's socket); older checkouts have none.
if(EXISTS "${libppuc_dir}/src/BusTransport.cpp")
    target_sources(libppuc-check PRIVATE "${libppuc_dir}/src/BusTransport.cpp")
endif()
target_include_directories(libppuc-check PRIVATE
    "${libppuc_dir}/src"
    "${libppuc_staged}/include")
target_link_libraries(libppuc-check PRIVATE "${libppuc_yaml_cpp}" "${libppuc_serialport}")
if(APPLE)
    target_link_libraries(libppuc-check PRIVATE
        "-framework IOKit" "-framework CoreFoundation")
endif()
set_target_properties(libppuc-check PROPERTIES
    BUILD_RPATH "${libppuc_staged}/runtime-libs/${libppuc_platform}/${libppuc_arch}")
# libppuc's code: its warnings are not this project's to fix.
target_compile_options(libppuc-check PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>)

message(STATUS "libppuc-check: on (${libppuc_dir})")
