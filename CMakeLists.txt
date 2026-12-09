cmake_minimum_required(VERSION 3.10)

project(sendspin-client)

# Set C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Add the sendspin-cpp submodule with client-only configuration
# Disable roles we don't need to minimize build dependencies
set(SENDSPIN_ENABLE_PLAYER ON CACHE BOOL "Enable player role" FORCE)
set(SENDSPIN_ENABLE_CONTROLLER OFF CACHE BOOL "Enable controller role" FORCE)
set(SENDSPIN_ENABLE_METADATA ON CACHE BOOL "Enable metadata role" FORCE)
set(SENDSPIN_ENABLE_COLOR OFF CACHE BOOL "Disable color role" FORCE)
set(SENDSPIN_ENABLE_ARTWORK OFF CACHE BOOL "Disable artwork role" FORCE)
set(SENDSPIN_ENABLE_VISUALIZER OFF CACHE BOOL "Disable visualizer role" FORCE)

# TLS for wss:// servers. Needs libssl-dev at build time and libssl3 at runtime; without it a
# wss:// CONNECT_URL is refused at startup (see src/main.cpp). Opt out with
# -DSENDSPIN_ENABLE_TLS=OFF for a build that only ever speaks ws://.
#
# This option does not exist upstream yet: sendspin-cpp's cmake/host.cmake hardcodes USE_TLS
# off, so the submodule carries a local patch (patches/sendspin-cpp-tls.patch) that turns it
# into this option and publishes SENDSPIN_HAS_TLS to consumers. The block below applies that
# patch when it is missing. Drop the patch and set this to OFF once the change is upstream.
set(SENDSPIN_ENABLE_TLS ON CACHE BOOL "Build with TLS support for wss:// servers")

# Disable building examples when using as submodule
set(BUILD_EXAMPLES OFF CACHE BOOL "Disable building sendspin-cpp examples" FORCE)

# Apply the TLS patch to the submodule when it is not already in place.
#
# The patch is a working-tree edit, so a fresh clone or `git submodule update` resets it and the
# build would silently come out without TLS while SENDSPIN_ENABLE_TLS reads ON. Check for the
# option the patch introduces and apply it when absent. Idempotent: a tree that already carries
# the patch is left alone, so a checkout that was patched by hand keeps working.
#
# git is required only for this step, and only when the patch is missing; a tarball without a
# .git directory cannot be patched this way, so say so plainly rather than failing later with a
# confusing "unknown option".
if(SENDSPIN_ENABLE_TLS)
    set(SENDSPIN_TLS_PATCH "${CMAKE_CURRENT_SOURCE_DIR}/patches/sendspin-cpp-tls.patch")
    set(SENDSPIN_HOST_CMAKE "${CMAKE_CURRENT_SOURCE_DIR}/sendspin-cpp/cmake/host.cmake")
    if(EXISTS "${SENDSPIN_HOST_CMAKE}")
        file(READ "${SENDSPIN_HOST_CMAKE}" SENDSPIN_HOST_CMAKE_TEXT)
        if(NOT SENDSPIN_HOST_CMAKE_TEXT MATCHES "SENDSPIN_ENABLE_TLS")
            if(NOT EXISTS "${SENDSPIN_TLS_PATCH}")
                message(FATAL_ERROR
                    "SENDSPIN_ENABLE_TLS is ON but ${SENDSPIN_TLS_PATCH} is missing, so the "
                    "submodule cannot be patched. Restore the patch file, or configure with "
                    "-DSENDSPIN_ENABLE_TLS=OFF for a build without TLS.")
            endif()
            find_package(Git QUIET)
            if(NOT GIT_FOUND)
                message(FATAL_ERROR
                    "SENDSPIN_ENABLE_TLS is ON but the sendspin-cpp submodule is not patched and "
                    "git is unavailable to apply ${SENDSPIN_TLS_PATCH}. Install git, apply the "
                    "patch by hand, or configure with -DSENDSPIN_ENABLE_TLS=OFF.")
            endif()
            message(STATUS "Applying TLS patch to the sendspin-cpp submodule")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" apply "${SENDSPIN_TLS_PATCH}"
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/sendspin-cpp"
                RESULT_VARIABLE SENDSPIN_PATCH_RESULT
                ERROR_VARIABLE SENDSPIN_PATCH_ERROR)
            if(NOT SENDSPIN_PATCH_RESULT EQUAL 0)
                message(FATAL_ERROR
                    "Failed to apply ${SENDSPIN_TLS_PATCH} to the sendspin-cpp submodule "
                    "(git apply exited ${SENDSPIN_PATCH_RESULT}): ${SENDSPIN_PATCH_ERROR}\n"
                    "The submodule is probably at a commit the patch does not apply to. Re-pin "
                    "the patch to the recorded submodule commit, or configure with "
                    "-DSENDSPIN_ENABLE_TLS=OFF.")
            endif()
        endif()
    endif()
endif()

add_subdirectory(sendspin-cpp)

# ALSA (libasound) for audio playback and hardware mixer control
find_package(ALSA REQUIRED)

# Create the client executable
add_executable(sendspin-client
    src/main.cpp
    src/common/alsa_sink.cpp
    src/config_parser.cpp
    src/utils.cpp
)

# Link against the sendspin library
if(TARGET sendspin)
    target_link_libraries(sendspin-client PRIVATE sendspin)
else()
    message(FATAL_ERROR "sendspin library target not found")
endif()

# For ARMv6, link libatomic explicitly (ARMv6 has no hardware atomics)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "armv6l")
    find_library(ARMv6_LIBATOMIC atomic
        HINTS /usr/lib/arm-linux-gnueabihf /usr/lib /lib)
    if(NOT ARMv6_LIBATOMIC)
        set(ARMv6_LIBATOMIC "/usr/lib/arm-linux-gnueabihf/libatomic.so.1")
    endif()
    target_link_libraries(sendspin-client PRIVATE ${ARMv6_LIBATOMIC})
    message(STATUS "ARMv6: Linked libatomic (${ARMv6_LIBATOMIC})")
endif()

# Link ALSA
target_include_directories(sendspin-client PRIVATE ${ALSA_INCLUDE_DIRS})
target_link_libraries(sendspin-client PRIVATE ${ALSA_LIBRARIES})

# mDNS service advertisement (for zeroconf discovery)
if(NOT APPLE)
    find_library(DNS_SD_LIBRARY dns_sd)
    if(DNS_SD_LIBRARY)
        target_link_libraries(sendspin-client PRIVATE ${DNS_SD_LIBRARY})
    endif()
endif()

# Include directories
target_include_directories(sendspin-client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/sendspin-cpp/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/common
)

# Read version from version.txt file
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PROJECT_VERSION)
string(STRIP "${PROJECT_VERSION}" PROJECT_VERSION)

# CPack configuration for Debian package
set(CPACK_GENERATOR "DEB")
set(CPACK_DEBIAN_PACKAGE_NAME "sendspin-client")
set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}")

# Pass version to C++ code as a compile definition
add_definitions(-DPROJECT_VERSION="${PROJECT_VERSION}")
# Use the actual build architecture instead of hardcoding
if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm" OR CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "arm64")
    else()
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armhf")
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "i.86")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "i386")
else()
    # Fallback to dpkg-architecture if available
    execute_process(COMMAND dpkg-architecture -qDEB_HOST_ARCH
                    OUTPUT_VARIABLE CPACK_DEBIAN_PACKAGE_ARCHITECTURE
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT CPACK_DEBIAN_PACKAGE_ARCHITECTURE)
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
    endif()
endif()
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "TermeHansen")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "SendSpin Client - Enhanced audio streaming client with ALSA hardware control")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libasound2 | libasound2t64, avahi-daemon, libatomic1")
set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/TermeHansen/sendspin-client")

# Include CPack module
include(CPack)

# Integration tests (opt-in: package and release builds stay untouched)
include(CTest)
if(BUILD_TESTING)
    # The fake server plays the Noise initiator over raw noise-c, so it needs the submodule's
    # private headers (crypto/constants.h, platform/base64.h), its test helper, and the noise_c
    # target. Both are provided by the sendspin-cpp build above.
    add_executable(reconnect_test tests/reconnect_test.cpp)
    target_include_directories(reconnect_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/sendspin-cpp/src
        ${CMAKE_CURRENT_SOURCE_DIR}/sendspin-cpp/tests
    )
    target_link_libraries(reconnect_test PRIVATE sendspin noise_c)

    add_test(
        NAME reconnect
        COMMAND reconnect_test $<TARGET_FILE:sendspin-client>
    )
    set_tests_properties(reconnect PROPERTIES TIMEOUT 180)

    # The volume-to-dB curve is pure math; compiled against the sink source so it needs no audio
    # device. ALSA is the only dependency, already required by the build.
    add_executable(mixer_curve_test tests/mixer_curve_test.cpp src/common/alsa_sink.cpp)
    target_include_directories(mixer_curve_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(mixer_curve_test PRIVATE ALSA::ALSA)
    # The test compiles alsa_sink.cpp, so it carries the same libatomic need as the client.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "armv6l")
        target_link_libraries(mixer_curve_test PRIVATE ${ARMv6_LIBATOMIC})
    endif()
    add_test(NAME mixer_curve COMMAND mixer_curve_test)
endif()
