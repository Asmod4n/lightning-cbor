cmake_minimum_required(VERSION 3.28)
project(example_of_the_readme LANGUAGES CXX)

find_package(lightning-cbor 0.1 REQUIRED)
add_executable(example example.cpp)
target_link_libraries(example PRIVATE lightning-cbor::cbor)
