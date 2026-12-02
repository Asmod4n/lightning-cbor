cmake_minimum_required(VERSION 3.28)
project(lightning-cbor LANGUAGES CXX)

add_library(cbor INTERFACE)
target_include_directories(cbor INTERFACE include)
target_compile_features(cbor INTERFACE cxx_std_23)
target_compile_definitions(cbor INTERFACE _GLIBCXX_ASSERTIONS)

if(PROJECT_IS_TOP_LEVEL)
    enable_testing()
    find_package(doctest REQUIRED)
    add_executable(cbor_test test/main.cpp test/unsigned_integer.cpp)
    target_link_libraries(cbor_test PRIVATE cbor doctest::doctest)
    target_compile_options(cbor_test PRIVATE -Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion
                                             -Wold-style-cast)
    target_compile_definitions(cbor_test PRIVATE RFC8949_TEXT="${CMAKE_CURRENT_SOURCE_DIR}/refs/rfc8949.txt")
    add_test(NAME cbor_test COMMAND cbor_test)
endif()
