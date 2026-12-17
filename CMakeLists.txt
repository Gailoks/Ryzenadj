#cmake version
CMAKE_MINIMUM_REQUIRED(VERSION 3.10)

#define project name
PROJECT(ryzenadj)

include(GNUInstallDirs)

set(CMAKE_C_VISIBILITY_PRESET hidden)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

option(BUILD_SHARED_LIBS "Build using shared libraries" ON)
option(PREFER_STATIC_LINKING "Prefer static linking for the ryzenadj executable" OFF)

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

#Enable LTO
include(CheckIPOSupported)
check_ipo_supported(RESULT supported OUTPUT error)
if( supported )
    message(STATUS "IPO / LTO enabled")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

if(WIN32)
set(OS_SOURCE lib/win32/osdep_win32.cpp)
find_library(WINRING0_LIBRARY NAMES WinRing0x64)
if(NOT WINRING0_LIBRARY)
    message(FATAL_ERROR "WinRing0 import library not found; set WINRING0_LIBRARY to its absolute path.")
endif()
set(OS_LINK_LIBRARY ${WINRING0_LIBRARY})
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
set(OS_SOURCE lib/linux/osdep_linux.c lib/linux/osdep_linux_mem.c lib/linux/osdep_linux_smu_kernel_module.c)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBPCI REQUIRED libpci)

add_library(ryzenadj_libpci INTERFACE)
add_library(RyzenAdj::Libpci ALIAS ryzenadj_libpci)
target_include_directories(ryzenadj_libpci INTERFACE ${LIBPCI_INCLUDE_DIRS})
target_compile_options(ryzenadj_libpci INTERFACE ${LIBPCI_CFLAGS_OTHER})
target_link_libraries(ryzenadj_libpci INTERFACE ${LIBPCI_LDFLAGS})

add_library(ryzenadj_libpci_static INTERFACE)
add_library(RyzenAdj::LibpciStatic ALIAS ryzenadj_libpci_static)
target_include_directories(ryzenadj_libpci_static INTERFACE ${LIBPCI_STATIC_INCLUDE_DIRS})
target_compile_options(ryzenadj_libpci_static INTERFACE ${LIBPCI_STATIC_CFLAGS_OTHER})
target_link_libraries(ryzenadj_libpci_static INTERFACE ${LIBPCI_STATIC_LDFLAGS})

set(OS_LINK_LIBRARY RyzenAdj::Libpci)
set(OS_STATIC_LINK_LIBRARY RyzenAdj::LibpciStatic)
else()
message(FATAL_ERROR "Unsupported operating system: ${CMAKE_SYSTEM_NAME}")
endif()

set(COMMON_SOURCES lib/nb_smu_ops.c lib/api.c lib/cpuid.c)
add_definitions(-D_LIBRYZENADJ_INTERNAL)

# Catch accidental switch-case fallthrough (e.g. missing break after a
# _do_adjust() in a command routing switch). See lib/api.c set_stapm_time().
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:/std:c11>")
else()
    add_compile_options(-Wimplicit-fallthrough)
endif()

ADD_EXECUTABLE(${PROJECT_NAME} ${OS_SOURCE} ${COMMON_SOURCES} lib/adjust_status.c argparse.c main.c)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND (PREFER_STATIC_LINKING OR NOT BUILD_SHARED_LIBS))
    if(PREFER_STATIC_LINKING)
        set_property(TARGET ${PROJECT_NAME} APPEND_STRING PROPERTY LINK_FLAGS " -static")
    endif()
    target_link_libraries(${PROJECT_NAME} ${OS_STATIC_LINK_LIBRARY})
else()
    target_link_libraries(${PROJECT_NAME} ${OS_LINK_LIBRARY})
endif()
ADD_LIBRARY (libryzenadj ${OS_SOURCE} ${COMMON_SOURCES})
set_target_properties(libryzenadj PROPERTIES PREFIX "")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT BUILD_SHARED_LIBS)
    target_link_libraries(libryzenadj ${OS_STATIC_LINK_LIBRARY})
else()
    target_link_libraries(libryzenadj ${OS_LINK_LIBRARY})
endif()
install(TARGETS ${PROJECT_NAME} DESTINATION ${CMAKE_INSTALL_BINDIR})

# --- Hardware-free tests -----------------------------------------------------
# These test the real getter/bounds/status code against an in-memory PM-table
# buffer and the pure adjust_status module, so they run with NO AMD hardware or
# kernel module. Enable with -DBUILD_TESTS=ON.
option(BUILD_TESTS "Build hardware-free tests" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_executable(test_adjust_status test/adjust_status_tests.c
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/adjust_status.c)
    target_include_directories(test_adjust_status PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lib)

    add_executable(test_pm_api test/pm_api_tests.c)
    target_include_directories(test_pm_api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lib)
    target_link_libraries(test_pm_api libryzenadj)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(test_adjust_status m)
        target_link_libraries(test_pm_api m)
    endif()

    add_test(NAME adjust_status COMMAND test_adjust_status)
    add_test(NAME pm_api COMMAND test_pm_api)

    add_custom_target(tests DEPENDS test_adjust_status test_pm_api)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(test_cli main.c argparse.c lib/api.c lib/nb_smu_ops.c
            lib/adjust_status.c test/mock_smu.c)
        target_include_directories(test_cli PRIVATE lib)
        if(CMAKE_VERSION VERSION_LESS 3.12)
            find_package(PythonInterp 3 REQUIRED)
            set(Python3_EXECUTABLE "${PYTHON_EXECUTABLE}")
        else()
            find_package(Python3 3 REQUIRED COMPONENTS Interpreter)
        endif()
        add_test(NAME cli COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/test/cli_tests.py" $<TARGET_FILE:test_cli>)
        add_executable(test_kmod test/kmod_tests.c lib/linux/osdep_linux_smu_kernel_module.c)
        target_include_directories(test_kmod PRIVATE lib)
        target_link_libraries(test_kmod "-Wl,--wrap=read,--wrap=lseek,--wrap=open,--wrap=close,--wrap=flock,--wrap=malloc")
        add_test(NAME kmod COMMAND test_kmod)
        add_dependencies(tests test_cli test_kmod)
    endif()
endif()
