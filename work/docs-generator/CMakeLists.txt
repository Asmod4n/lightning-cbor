cmake_minimum_required(VERSION 3.25)
project(lightning-cbor-docs LANGUAGES CXX)

set(DOCS_MUSTACHE_DIR "" CACHE PATH "The checkout of mbedded-mustache")
find_package(simdjson REQUIRED)
find_program(DOCS_JQ jq REQUIRED)

set(DOCS_CONSTEXPR_OPS_LIMIT 2000000000 CACHE STRING "the limit of the operations of a constant evaluation")
set(DOCS_CONSTEXPR_LOOP_LIMIT 2000000000 CACHE STRING "the limit of the iterations of a loop of a constant evaluation")
set(DOCS_OUTPUT_DIR ${CMAKE_BINARY_DIR}/site)
set(DOCS_PAGES index structs path errors)

set(DOCS_TEMPLATES head foot entries group errors index)
set(templates_text "#pragma once\n#include <mustache/mustache.hpp>\n")
foreach(template IN LISTS DOCS_TEMPLATES)
  file(READ ${CMAKE_SOURCE_DIR}/templates/${template}.mustache template_text)
  string(APPEND templates_text "inline constexpr mustache::fixed_string template_${template}{R\"mustache(${template_text})mustache\"};\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/templates/${template}.mustache)
endforeach()
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/templates.hpp CONTENT "${templates_text}")

set(pages_text "#pragma once\n#include <string_view>\n")
foreach(page IN LISTS DOCS_PAGES)
  string(APPEND pages_text "std::string_view page_${page}();\n")
endforeach()
string(APPEND pages_text "struct page_function {\n    std::string_view name;\n    std::string_view (*make)();\n};\ninline constexpr page_function pages[] = {\n")
foreach(page IN LISTS DOCS_PAGES)
  string(APPEND pages_text "    {\"${page}\", page_${page}},\n")
endforeach()
string(APPEND pages_text "};\n")
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/pages.hpp CONTENT "${pages_text}")

set(DOCS_OBJECTS)
foreach(page IN LISTS DOCS_PAGES)
  set(page_dir ${CMAKE_BINARY_DIR}/pages/${page})
  file(MAKE_DIRECTORY ${page_dir})
  add_custom_command(
    OUTPUT ${page_dir}/data.hpp
    COMMAND ${DOCS_JQ} -rf ${CMAKE_SOURCE_DIR}/jq/hpp.jq ${CMAKE_SOURCE_DIR}/data/${page}.json > ${page_dir}/data.hpp
    DEPENDS ${CMAKE_SOURCE_DIR}/data/${page}.json ${CMAKE_SOURCE_DIR}/jq/hpp.jq
    COMMENT "The data of the page ${page} as a header"
    VERBATIM)
  if(page STREQUAL "index" OR page STREQUAL "errors")
    set(page_template template_${page})
  else()
    set(page_template template_group)
  endif()
  add_library(page_${page} OBJECT src/page.cpp ${page_dir}/data.hpp)
  target_include_directories(page_${page} PRIVATE ${page_dir} ${CMAKE_BINARY_DIR} ${DOCS_MUSTACHE_DIR}/include)
  target_compile_features(page_${page} PRIVATE cxx_std_26)
  target_compile_definitions(page_${page} PRIVATE SIMDJSON_STATIC_REFLECTION=1 PAGE_FUNCTION=page_${page} PAGE_TEMPLATE=${page_template})
  target_compile_options(page_${page} PRIVATE -freflection -Wall -Wextra -Werror
    -fconstexpr-ops-limit=${DOCS_CONSTEXPR_OPS_LIMIT}
    -fconstexpr-loop-limit=${DOCS_CONSTEXPR_LOOP_LIMIT})
  target_link_libraries(page_${page} PRIVATE simdjson::simdjson)
  list(APPEND DOCS_OBJECTS $<TARGET_OBJECTS:page_${page}>)
endforeach()

add_executable(write_pages src/write_pages.cpp ${DOCS_OBJECTS})
target_include_directories(write_pages PRIVATE ${CMAKE_BINARY_DIR})
target_compile_features(write_pages PRIVATE cxx_std_26)
target_compile_options(write_pages PRIVATE -Wall -Wextra -Werror)
target_link_libraries(write_pages PRIVATE simdjson::simdjson)

add_custom_target(site ALL
  COMMAND write_pages ${DOCS_OUTPUT_DIR}
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/site/style.css ${DOCS_OUTPUT_DIR}
  DEPENDS write_pages ${CMAKE_SOURCE_DIR}/site/style.css
  COMMENT "The pages"
  VERBATIM)
