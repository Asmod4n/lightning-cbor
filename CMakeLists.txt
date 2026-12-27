cmake_minimum_required(VERSION 3.28)
project(lightning-cbor VERSION 0.1.0 LANGUAGES CXX)

add_library(cbor STATIC src/edn.cpp)
add_library(lightning-cbor::cbor ALIAS cbor)
set_target_properties(cbor PROPERTIES OUTPUT_NAME lightning-cbor CXX_SCAN_FOR_MODULES OFF)
target_include_directories(cbor PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                                       $<INSTALL_INTERFACE:include>)
target_compile_features(cbor PUBLIC cxx_std_23)
target_compile_definitions(cbor PUBLIC _GLIBCXX_ASSERTIONS)

option(WITH_UTF8CHECKS "A std::u8string is checked to be UTF-8 at the read and at the write, by simdutf" OFF)
if(WITH_UTF8CHECKS)
    add_library(cbor_simdutf STATIC third_party/simdutf/src/simdutf.cpp)
    target_include_directories(cbor_simdutf PRIVATE third_party/simdutf/src)
    target_include_directories(cbor_simdutf SYSTEM PUBLIC
                               $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party/simdutf/include>
                               $<INSTALL_INTERFACE:include>)
    target_compile_features(cbor_simdutf PUBLIC cxx_std_23)
    set_target_properties(cbor_simdutf PROPERTIES CXX_SCAN_FOR_MODULES OFF)
    target_compile_definitions(cbor_simdutf PUBLIC SIMDUTF_FEATURE_UTF8=1 SIMDUTF_FEATURE_UTF16=0 SIMDUTF_FEATURE_UTF32=0
                                                   SIMDUTF_FEATURE_ASCII=0 SIMDUTF_FEATURE_LATIN1=0 SIMDUTF_FEATURE_BASE64=0
                                                   SIMDUTF_FEATURE_DETECT_ENCODING=0)
    target_link_libraries(cbor PUBLIC cbor_simdutf)
    target_compile_definitions(cbor PUBLIC WITH_UTF8CHECKS)
endif()

option(WITH_GMP "The mpz_class of GMP is a data item: a basic integer or a bignum" OFF)
if(WITH_GMP)
    target_compile_definitions(cbor PUBLIC WITH_GMP)
    target_link_libraries(cbor PUBLIC gmpxx gmp)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
set(targets_to_install cbor)
if(WITH_UTF8CHECKS)
    list(APPEND targets_to_install cbor_simdutf)
    install(FILES third_party/simdutf/include/simdutf.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(DIRECTORY third_party/simdutf/include/simdutf DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
install(TARGETS ${targets_to_install} EXPORT lightning-cbor-targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/cbor DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT lightning-cbor-targets NAMESPACE lightning-cbor:: FILE lightning-cbor-config.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/lightning-cbor)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/lightning-cbor-config-version.cmake
                                 COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/lightning-cbor-config-version.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/lightning-cbor)

option(BUILD_TESTING "The tests are built; they need doctest and nlohmann_json" ${PROJECT_IS_TOP_LEVEL})
if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
    enable_testing()
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    include(CheckCXXCompilerFlag)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("int main() { return sizeof(unsigned __int128); }" the_compiler_has_an_integer_of_128_bits)
    check_cxx_compiler_flag(-freflection the_compiler_has_reflection)
    check_cxx_compiler_flag(-Wlifetime-safety the_compiler_has_lifetime_safety)
    if(the_compiler_has_reflection AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_STANDARD GREATER_EQUAL 26)
        add_compile_options(-freflection)
    endif()
    file(STRINGS cmake/warnings-always.txt warnings)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        file(STRINGS cmake/warnings-clang.txt warnings_of_clang)
        list(APPEND warnings ${warnings_of_clang})
    endif()
    if(the_compiler_has_lifetime_safety)
        list(APPEND warnings -Wlifetime-safety -Wno-lifetime-safety-invalidation)
    endif()
    target_compile_options(cbor PRIVATE ${warnings})
    target_precompile_headers(cbor PRIVATE <algorithm> <array> <charconv> <chrono> <cmath> <deque> <functional> <list> <memory>
                                           <numeric> <optional> <ranges> <set> <span> <stdexcept> <string> <string_view> <tuple>
                                           <unordered_set> <variant> <vector>)
    find_package(doctest REQUIRED)

    # A run builds the test files that the change touches. CBOR_TESTS lists them, or is "all".
    set(CBOR_TESTS all CACHE STRING "The test files that are built: all, or a list of paths such as test/rfc8949/3.1-integers.cpp")
    function(the_file_is_tested path result)
        if(CBOR_TESTS STREQUAL "all" OR path IN_LIST CBOR_TESTS)
            set(${result} TRUE PARENT_SCOPE)
        else()
            set(${result} FALSE PARENT_SCOPE)
        endif()
    endfunction()

    # One file for each chapter of a specification, and test/library for what no specification defines.
    set(test_sources
        test/rfc8949/3.1-integers.cpp
        test/rfc8949/3.1-byte-strings-and-text-strings.cpp
        test/rfc8949/3.1-arrays.cpp
        test/rfc8949/3.1-arrays-of-structs.cpp
        test/rfc8949/3.1-maps.cpp
        test/rfc8949/3.1-maps-of-structs.cpp
        test/rfc8949/3.3-floating-point-and-simple-values.cpp
        test/rfc8949/3.4-tagging.cpp
        test/rfc8949/3.4.2-epoch-based-date-time.cpp
        test/rfc8949/3.4.3-bignums.cpp
        test/rfc8949/3.4.6-self-described-cbor.cpp
        test/rfc8949/10-security-considerations.cpp
        test/rfc8949/appendix-a-examples.cpp
        test/rfc8949/appendix-f-not-well-formed.cpp
        test/rfc8742/2-cbor-sequence-format.cpp
        test/rfc8746/2-typed-arrays.cpp
        test/rfc8943/1.1-calendar-dates.cpp
        test/rfc9581/3-time-format.cpp
        test/cbor-sets/tag-258-sets.cpp
        test/rfc3629/3-utf-8-definition.cpp
        test/draft-ietf-cbor-edn-literals/2.2-numbers.cpp
        test/draft-ietf-cbor-edn-literals/2.3-strings.cpp
        test/draft-ietf-cbor-edn-literals/2.4-arrays-maps-tags-and-simple-values.cpp
        test/rfc9535/2.3-name-and-index-selectors.cpp
        test/rfc9535/2.3-wildcard-and-slice-selectors.cpp
        test/rfc9535/2.5-segments.cpp
        test/library/described-classes.cpp
        test/library/encode.cpp
        test/library/schema.cpp
        test/library/schema-paths.cpp
        test/library/schema-sequences.cpp
        test/library/schema-table-of-offsets.cpp
        test/library/several-paths.cpp
        test/library/variants.cpp
        test/library/wrong-uses.cpp)
    if(WITH_GMP)
        list(APPEND test_sources test/rfc8949/3.4.3-bignums-of-a-library.cpp)
    endif()
    set(tested_sources "")
    foreach(source IN LISTS test_sources)
        the_file_is_tested(${source} is_tested)
        if(is_tested)
            list(APPEND tested_sources ${source})
        endif()
    endforeach()
    if(tested_sources)
        add_executable(cbor_test test/main.cpp ${tested_sources})
        target_link_libraries(cbor_test PRIVATE cbor doctest::doctest)
        target_include_directories(cbor_test PRIVATE test)
        target_precompile_headers(cbor_test PRIVATE test/headers_of_the_dependencies.hpp)
        set_source_files_properties(test/main.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
        target_compile_options(cbor_test PRIVATE ${warnings})
        # One static_assert of a test runs every way of the API, and clang stops at 1048576 steps.
        set(greatest_count_of_steps_of_a_constant_expression 4194304)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            target_compile_options(cbor_test PRIVATE
                                   -fconstexpr-steps=${greatest_count_of_steps_of_a_constant_expression})
        endif()
        target_compile_definitions(cbor_test PRIVATE RFC8949_TEXT="${CMAKE_CURRENT_SOURCE_DIR}/refs/rfc8949.txt")
        add_test(NAME cbor_test COMMAND cbor_test)
    endif()

    option(WITH_INTEROP_TEST "The test that compares with nlohmann/json is built" ON)
    the_file_is_tested(test/interop.cpp is_tested)
    if(WITH_INTEROP_TEST AND is_tested)
        find_package(nlohmann_json REQUIRED)
        add_executable(interop_test test/interop.cpp)
        target_link_libraries(interop_test PRIVATE cbor doctest::doctest nlohmann_json::nlohmann_json)
        target_compile_options(interop_test PRIVATE ${warnings})
        add_test(NAME interop_test COMMAND interop_test)
    endif()

    the_file_is_tested(test/u8string_with_no_utf8_check.cpp is_tested)
    if(is_tested)
        add_library(u8string_with_no_utf8_check OBJECT EXCLUDE_FROM_ALL test/u8string_with_no_utf8_check.cpp)
        target_link_libraries(u8string_with_no_utf8_check PRIVATE cbor)
        target_compile_options(u8string_with_no_utf8_check PRIVATE ${warnings})
        add_test(NAME u8string_with_no_utf8_check
                 COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target u8string_with_no_utf8_check)
    endif()

    # Where exceptions are off, a wrong use ends the process. The allowed form ends with 0.
    the_file_is_tested(test/wrong_use_without_exceptions.cpp is_tested)
    if(is_tested)
        foreach(wrong_use 0 1 2)
            add_executable(wrong_use_without_exceptions_${wrong_use} test/wrong_use_without_exceptions.cpp)
            target_link_libraries(wrong_use_without_exceptions_${wrong_use} PRIVATE cbor)
            target_compile_options(wrong_use_without_exceptions_${wrong_use} PRIVATE ${warnings} -fno-exceptions)
            target_compile_definitions(wrong_use_without_exceptions_${wrong_use} PRIVATE WRONG_USE=${wrong_use})
        endforeach()
        add_test(NAME wrong_use_without_exceptions_0 COMMAND wrong_use_without_exceptions_0)
        foreach(wrong_use 1 2)
            add_test(NAME wrong_use_without_exceptions_${wrong_use}
                     COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:wrong_use_without_exceptions_${wrong_use}>
                             -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/the-process-ended.cmake)
        endforeach()
    endif()

    # A wrong use that must not compile is one file built twice. The allowed form is part of the build. The
    # wrong forms are built by one call that goes on after an error, and each test then finds no object file.
    set_property(GLOBAL PROPERTY wrong_uses "")
    function(the_wrong_use_does_not_compile name)
        cmake_parse_arguments(PARSE_ARGV 1 wrong_use "" "" "SAYS;OPTIONS")
        the_file_is_tested(test/does_not_compile/${name}.cpp is_tested)
        if(NOT is_tested)
            return()
        endif()
        add_library(${name}_good OBJECT test/does_not_compile/${name}.cpp)
        add_library(${name}_wrong OBJECT EXCLUDE_FROM_ALL test/does_not_compile/${name}.cpp)
        foreach(use good wrong)
            target_link_libraries(${name}_${use} PRIVATE cbor)
            target_compile_options(${name}_${use} PRIVATE ${warnings} ${wrong_use_OPTIONS})
        endforeach()
        target_compile_definitions(${name}_wrong PRIVATE WRONG_USE)
        set_target_properties(${name}_wrong PROPERTIES CXX_COMPILER_LAUNCHER
                              "${CMAKE_CURRENT_SOURCE_DIR}/cmake/keep-the-errors.sh;${CMAKE_BINARY_DIR}/${name}_wrong.errors")
        list(JOIN wrong_use_SAYS "|" messages)
        add_test(NAME ${name}_good COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${name}_good)
        add_test(NAME ${name}_wrong COMMAND ${CMAKE_COMMAND} -DOBJECT=$<TARGET_OBJECTS:${name}_wrong>
                                            -DERRORS=${CMAKE_BINARY_DIR}/${name}_wrong.errors "-DMESSAGES=${messages}"
                                            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/the-wrong-use-gave-the-message.cmake)
        set_tests_properties(${name}_wrong PROPERTIES FIXTURES_REQUIRED the_wrong_uses_were_built)
        set_property(GLOBAL APPEND PROPERTY wrong_uses ${name}_wrong)
        set_property(GLOBAL APPEND PROPERTY objects_of_the_wrong_uses $<TARGET_OBJECTS:${name}_wrong>)
    endfunction()
    # One file for each static_assert and each attribute of the library. A call that overload resolution refuses stands in
    # test/library/wrong-uses.cpp.
    the_wrong_use_does_not_compile(result_that_is_ignored SAYS "nodiscard")
    the_wrong_use_does_not_compile(encode_result_that_is_ignored SAYS "nodiscard")
    the_wrong_use_does_not_compile(schema_encode_result_that_is_ignored SAYS "nodiscard")
    the_wrong_use_does_not_compile(schema_encode_result_of_dynamic_size_that_is_ignored SAYS "nodiscard")
    the_wrong_use_does_not_compile(several_paths_with_a_wildcard SAYS "no path holds a wildcard or a slice")
    the_wrong_use_does_not_compile(several_paths_with_an_argument SAYS "no path takes an index from an argument")
    the_wrong_use_does_not_compile(several_paths_that_name_the_same_item SAYS "two of the paths name the same item")
    the_wrong_use_does_not_compile(several_paths_of_which_one_starts_another SAYS "one of the paths is the start of another")
    the_wrong_use_does_not_compile(struct_that_holds_itself SAYS "a struct that holds itself is not read")
    the_wrong_use_does_not_compile(variant_that_holds_itself SAYS "a struct that holds itself is not read")
    the_wrong_use_does_not_compile(struct_with_a_base_class
                                   SAYS "cbor: a struct with a base class is not read"
                                        "both it and its base class")
    the_wrong_use_does_not_compile(optional_of_an_optional_as_a_member SAYS "has no form: a key is absent or present")
    the_wrong_use_does_not_compile(span_as_a_destination SAYS "a std::span of elements is written and is not read")
    the_wrong_use_does_not_compile(variant_with_two_unsigned_integers SAYS "no two alternatives take one head")
    the_wrong_use_does_not_compile(variant_with_two_arrays_of_one_large_count SAYS "no two alternatives take one head")
    the_wrong_use_does_not_compile(variant_with_two_alternatives_of_one_tag SAYS "no two alternatives take one head")
    the_wrong_use_does_not_compile(variant_with_an_optional_tag_and_a_map SAYS "no two alternatives take one head")
    if(the_compiler_has_an_integer_of_128_bits)
        the_wrong_use_does_not_compile(bignum_is_not_written SAYS "a cbor::bignum is read and is not written")
    endif()
    the_wrong_use_does_not_compile(described_member_of_a_base SAYS "names a non-static data member of the class itself")
    the_wrong_use_does_not_compile(described_member_under_two_names SAYS "names each member once")
    the_wrong_use_does_not_compile(described_more_names_than_pointers SAYS "has one name for each pointer")
    the_wrong_use_does_not_compile(described_const_member SAYS "names no const member")
    the_wrong_use_does_not_compile(described_no_default_constructor SAYS "decode fills a T{}")
    the_wrong_use_does_not_compile(described_more_names_than_the_macro_takes SAYS "error")
    the_wrong_use_does_not_compile(described_with_no_tag SAYS "names the tag number of the class")
    the_wrong_use_does_not_compile(described_with_the_member_tag_number SAYS "has no member tag_number")
    the_wrong_use_does_not_compile(described_class_with_no_list SAYS "lists its members in its cbor::describe_members")
    the_wrong_use_does_not_compile(described_pointers_with_no_names SAYS "and its names together")
    the_wrong_use_does_not_compile(described_pointers_and_elements SAYS "not both")
    the_wrong_use_does_not_compile(struct_with_a_tag_of_a_standard_type SAYS "this tag belongs to a type of the standard library")
    the_wrong_use_does_not_compile(tagged_item_of_a_struct SAYS "a cbor::tagged_item holds no struct")
    the_wrong_use_does_not_compile(define_type_of_a_range SAYS "CBOR_DEFINE_TYPE takes an enumeration or an aggregate")
    the_wrong_use_does_not_compile(define_type_with_untagged SAYS "CBOR_DEFINE_TYPE with cbor::untagged changes nothing")
    the_wrong_use_does_not_compile(define_type_members_with_no_list SAYS "CBOR_DEFINE_TYPE_MEMBERS lists one member or more")
    the_wrong_use_does_not_compile(member_entry_with_three_parts SAYS "an entry with a tag is (member, tag)")
    the_wrong_use_does_not_compile(member_entry_with_a_tag_of_the_standard SAYS "belongs to a type of the standard library")
    the_wrong_use_does_not_compile(member_entry_untagged_on_a_type_with_no_tag SAYS "takes away the tag of the member's type")
    the_wrong_use_does_not_compile(schema_struct_with_no_tag SAYS "a struct or a class with no tag is not processed")
    the_wrong_use_does_not_compile(schema_struct_that_is_untagged SAYS "cbor::schema takes no struct with cbor::untagged")
    the_wrong_use_does_not_compile(schema_member_with_a_tag SAYS "cbor::schema takes no member with a tag of its entry")
    the_wrong_use_does_not_compile(schema_enumeration_with_a_tag SAYS "cbor::schema takes no enumeration with a tag")
    the_wrong_use_does_not_compile(schema_span_as_a_destination SAYS "a std::span of elements is written and is not read")
    the_wrong_use_does_not_compile(schema_variant_with_two_alternatives_of_one_tag SAYS "no two alternatives have one tag number")
    the_wrong_use_does_not_compile(schema_path_outside_a_std_array SAYS "the std::array has no element at the index of the path")
    the_wrong_use_does_not_compile(schema_path_into_a_byte_string SAYS "a byte string has no elements")
    the_wrong_use_does_not_compile(schema_byte_string_of_fixed_size_read_as_a_view
                                   SAYS "the value has the type of the member that the path names")
    the_wrong_use_does_not_compile(schema_index_argument_into_a_tuple
                                   SAYS "the index of an element of a std::pair or of a std::tuple is written in the path")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        the_wrong_use_does_not_compile(several_paths_with_a_span_of_a_temporary
                                       SAYS "will be destroyed at the end of the full-expression")
    endif()
    if(the_compiler_has_lifetime_safety)
        the_wrong_use_does_not_compile(view_that_outlives_its_bytes
                                   SAYS "does not live long enough"
                                   OPTIONS -Wlifetime-safety -Wno-lifetime-safety-invalidation)
    endif()
    get_property(wrong_uses GLOBAL PROPERTY wrong_uses)
    if(wrong_uses)
        string(REPLACE ";" "," wrong_uses_in_one_argument "${wrong_uses}")
        get_property(objects_of_the_wrong_uses GLOBAL PROPERTY objects_of_the_wrong_uses)
        string(REPLACE ";" "," objects_in_one_argument "${objects_of_the_wrong_uses}")
        add_test(NAME the_wrong_uses_were_built
                 COMMAND ${CMAKE_COMMAND} -DBUILD_DIRECTORY=${CMAKE_BINARY_DIR} -DTARGETS=${wrong_uses_in_one_argument}
                         -DOBJECTS=${objects_in_one_argument}
                         -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/build-and-go-on-after-an-error.cmake)
        set_tests_properties(the_wrong_uses_were_built PROPERTIES FIXTURES_SETUP the_wrong_uses_were_built)
    endif()
endif()
