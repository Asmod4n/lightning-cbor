cmake_minimum_required(VERSION 3.28)
project(lightning-cbor VERSION 0.1.0 LANGUAGES CXX)

add_library(cbor STATIC src/edn.cpp src/edn_at_path.cpp src/edn_stream_parser.cpp src/ip.cpp
            src/parse_edn.cpp)
add_library(lightning-cbor::cbor ALIAS cbor)
set_target_properties(cbor PROPERTIES OUTPUT_NAME lightning-cbor CXX_SCAN_FOR_MODULES OFF)
target_include_directories(cbor PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                                       $<INSTALL_INTERFACE:include>)
target_include_directories(cbor SYSTEM PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party/pfr/include>
                                              $<INSTALL_INTERFACE:include/lightning-cbor/third_party/pfr>)
target_compile_features(cbor PUBLIC cxx_std_23)

find_package(simdutf QUIET)
if(simdutf_FOUND)
    target_link_libraries(cbor PUBLIC $<BUILD_INTERFACE:simdutf::simdutf>)
    target_compile_definitions(cbor PUBLIC $<BUILD_INTERFACE:CBOR_HAS_SIMDUTF>)
endif()

option(WITH_GMP "The mpz_class of GMP is a data item: a basic integer or a bignum" OFF)
if(WITH_GMP)
    target_compile_definitions(cbor PUBLIC WITH_GMP)
    target_link_libraries(cbor PUBLIC gmpxx gmp)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS cbor EXPORT lightning-cbor-targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/cbor DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY third_party/pfr/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lightning-cbor/third_party/pfr)
install(FILES third_party/pfr/LICENSE_1_0.txt third_party/pfr/ORIGIN.txt
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lightning-cbor/third_party/pfr)
install(EXPORT lightning-cbor-targets NAMESPACE lightning-cbor:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/lightning-cbor)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/lightning-cbor-config-version.cmake
                                 COMPATIBILITY SameMinorVersion)
install(FILES cmake/lightning-cbor-config.cmake ${CMAKE_CURRENT_BINARY_DIR}/lightning-cbor-config-version.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/lightning-cbor)

# Most tests are static_asserts, so a build of the library runs them. ctest runs the rest.
option(BUILD_TESTING "The tests are built" ${PROJECT_IS_TOP_LEVEL})
if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
    enable_testing()
    add_executable(cbor_test test/test.cpp test/declarations.cpp)
    add_test(NAME cbor_test COMMAND cbor_test)
    set_target_properties(cbor_test PROPERTIES CXX_SCAN_FOR_MODULES OFF)
    target_link_libraries(cbor_test PRIVATE cbor)
    file(STRINGS cmake/warnings-always.txt warnings)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        file(STRINGS cmake/warnings-clang.txt warnings_of_clang)
        list(APPEND warnings ${warnings_of_clang})
        file(STRINGS cmake/limits-of-a-constant-clang.txt limits)
    else()
        file(STRINGS cmake/limits-of-a-constant-gcc.txt limits)
    endif()
    target_compile_options(cbor PRIVATE ${warnings})
    target_compile_options(cbor_test PRIVATE ${warnings} ${limits})
endif()
