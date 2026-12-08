cmake_minimum_required(VERSION 3.28)
project(lightning-cbor LANGUAGES CXX)

add_library(cbor INTERFACE)
target_include_directories(cbor INTERFACE include)
target_compile_features(cbor INTERFACE cxx_std_23)
target_compile_definitions(cbor INTERFACE _GLIBCXX_ASSERTIONS)

option(WITH_UTF8CHECKS "A std::u8string is checked to be UTF-8 at the read and at the write, by simdutf" OFF)
if(WITH_UTF8CHECKS)
    add_library(cbor_simdutf STATIC third_party/simdutf/src/simdutf.cpp)
    target_include_directories(cbor_simdutf PRIVATE third_party/simdutf/src)
    target_include_directories(cbor_simdutf SYSTEM PUBLIC third_party/simdutf/include)
    target_compile_features(cbor_simdutf PUBLIC cxx_std_23)
    target_compile_definitions(cbor_simdutf PUBLIC SIMDUTF_FEATURE_UTF8=1 SIMDUTF_FEATURE_UTF16=0 SIMDUTF_FEATURE_UTF32=0
                                                   SIMDUTF_FEATURE_ASCII=0 SIMDUTF_FEATURE_LATIN1=0 SIMDUTF_FEATURE_BASE64=0
                                                   SIMDUTF_FEATURE_DETECT_ENCODING=0)
    target_link_libraries(cbor INTERFACE cbor_simdutf)
    target_compile_definitions(cbor INTERFACE WITH_UTF8CHECKS)
endif()

option(WITH_GMP "The mpz_class of GMP is a data item: a basic integer or a bignum" OFF)
if(WITH_GMP)
    target_compile_definitions(cbor INTERFACE WITH_GMP)
    target_link_libraries(cbor INTERFACE gmpxx gmp)
endif()

if(PROJECT_IS_TOP_LEVEL)
    enable_testing()
    include(CheckCXXCompilerFlag)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("int main() { return sizeof(unsigned __int128); }" the_compiler_has_an_integer_of_128_bits)
    check_cxx_compiler_flag(-freflection the_compiler_has_reflection)
    if(the_compiler_has_reflection AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_STANDARD GREATER_EQUAL 26)
        add_compile_options(-freflection)
    endif()
    file(STRINGS cmake/warnings-always.txt warnings)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        file(STRINGS cmake/warnings-clang.txt warnings_of_clang)
        list(APPEND warnings ${warnings_of_clang} -Wlifetime-safety -Wno-lifetime-safety-invalidation)
    endif()
    find_package(doctest REQUIRED)
    add_executable(cbor_test test/main.cpp test/unsigned_integer.cpp test/string.cpp test/scalar.cpp test/container.cpp test/path.cpp test/wildcard.cpp test/variant.cpp test/structure.cpp test/schema_numbers_and_texts.cpp test/schema_containers.cpp test/schema_tuples_and_tags.cpp test/schema_places.cpp test/schema_wildcard.cpp test/schema_variant.cpp test/schema_replace.cpp test/standard_tags.cpp test/extended_time.cpp test/preferred.cpp test/allocator_that_stops.cpp test/not_well_formed.cpp test/undefined.cpp test/schema_walk_by_value.cpp test/vector_of_numbers.cpp test/other_containers.cpp test/schema_other_containers.cpp test/schema_times.cpp test/encode_at_compile_time.cpp test/schema_sequences_of_structs.cpp test/tuple_and_pair.cpp test/optional.cpp test/several_paths.cpp test/character_types.cpp test/described_members.cpp test/doc_end.cpp)
    if(WITH_UTF8CHECKS)
        target_sources(cbor_test PRIVATE test/utf8.cpp)
    endif()
    # cbor::bignum and the integers of 128 bits exist where the compiler has an integer of 128 bits.
    if(the_compiler_has_an_integer_of_128_bits)
        target_sources(cbor_test PRIVATE test/bignum.cpp)
    endif()
    if(WITH_GMP)
        target_sources(cbor_test PRIVATE test/big_integer_of_a_library.cpp)
    endif()
    target_link_libraries(cbor_test PRIVATE cbor doctest::doctest)
    target_compile_options(cbor_test PRIVATE ${warnings})
    target_compile_definitions(cbor_test PRIVATE RFC8949_TEXT="${CMAKE_CURRENT_SOURCE_DIR}/refs/rfc8949.txt")
    add_test(NAME cbor_test COMMAND cbor_test)

    # The library writes a sequence of structs with vectors of the width that the processor has. One binary for
    # each width that the library can be told to prefer runs the same cases, so every form runs on one machine.
    foreach(bits 0 128)
        add_executable(sequences_of_structs_with_vectors_of_${bits}_bits test/main.cpp test/schema_sequences_of_structs.cpp)
        target_link_libraries(sequences_of_structs_with_vectors_of_${bits}_bits PRIVATE cbor doctest::doctest)
        target_compile_options(sequences_of_structs_with_vectors_of_${bits}_bits PRIVATE ${warnings})
        target_compile_definitions(sequences_of_structs_with_vectors_of_${bits}_bits PRIVATE CBOR_PREFER_VECTOR_WIDTH=${bits})
        add_test(NAME sequences_of_structs_with_vectors_of_${bits}_bits COMMAND sequences_of_structs_with_vectors_of_${bits}_bits)
    endforeach()

    option(WITH_INTEROP_TEST "The test that compares with nlohmann/json is built" ON)
    if(WITH_INTEROP_TEST)
        find_package(nlohmann_json REQUIRED)
        add_executable(interop_test test/interop.cpp)
        target_link_libraries(interop_test PRIVATE cbor doctest::doctest nlohmann_json::nlohmann_json)
        target_compile_options(interop_test PRIVATE ${warnings})
        add_test(NAME interop_test COMMAND interop_test)
    endif()

    add_library(u8string_with_no_utf8_check OBJECT EXCLUDE_FROM_ALL test/u8string_with_no_utf8_check.cpp)
    target_link_libraries(u8string_with_no_utf8_check PRIVATE cbor)
    target_compile_options(u8string_with_no_utf8_check PRIVATE ${warnings})
    add_test(NAME u8string_with_no_utf8_check
             COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target u8string_with_no_utf8_check)

    # A wrong use that must not compile is one file built twice. The allowed form is part of the build. The
    # wrong forms are built by one call that goes on after an error, and each test then finds no object file.
    set_property(GLOBAL PROPERTY wrong_uses "")
    function(the_wrong_use_does_not_compile name)
        cmake_parse_arguments(PARSE_ARGV 1 wrong_use "" "" "SAYS;OPTIONS")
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
    the_wrong_use_does_not_compile(result_of_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(result_that_is_ignored SAYS "nodiscard")
    the_wrong_use_does_not_compile(view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(value_of_a_temporary_owning SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(path_that_is_not_a_query SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(path_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(wildcard_with_a_value_that_is_no_function
                                   SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(function_with_a_path_that_names_one_item
                                   SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(slice_with_a_negative_step SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(function_with_a_generic_parameter SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(wildcard_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_path_with_a_wildcard SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(schema_replace_with_another_type
                                   SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_replace_of_a_text SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_replace_behind_a_vector
                                   SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_replace_in_const_bytes
                                   SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_replace_of_an_element_of_numbers
                                   SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_variant_with_two_alternatives_of_one_tag
                                   SAYS "cbor: the tag selects the alternative of a std::variant, so no two alternatives have one tag number")
    the_wrong_use_does_not_compile(schema_function_that_does_not_take_the_member
                                   SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(schema_wildcard_on_a_struct SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(schema_wildcard_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(struct_that_holds_itself SAYS "incomplete type")
    the_wrong_use_does_not_compile(struct_that_holds_itself_in_a_tuple SAYS "a struct that holds itself is not read" "incomplete type")
    the_wrong_use_does_not_compile(tuple_of_a_const_element SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(tuple_of_references SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(tuple_with_std_ignore SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(tuple_with_an_element_that_is_no_item SAYS "no matching function for call to 'append")
    the_wrong_use_does_not_compile(tuple_with_a_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(several_paths_with_one_value_too_few SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(several_paths_with_a_wildcard SAYS "no path holds a wildcard or a slice")
    the_wrong_use_does_not_compile(several_paths_with_an_argument SAYS "no path takes an index from an argument")
    the_wrong_use_does_not_compile(several_paths_that_name_the_same_item SAYS "two of the paths name the same item")
    the_wrong_use_does_not_compile(several_paths_of_which_one_starts_another SAYS "one of the paths is the start of another")
    the_wrong_use_does_not_compile(several_paths_with_a_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(fields_of_each_item_with_one_parameter_too_few SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(fields_of_each_item_into_a_generic_function SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(fields_of_each_item_into_a_reference_that_is_not_const SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(fields_of_each_item_with_a_wildcard_inside SAYS "no path holds a wildcard or a slice")
    the_wrong_use_does_not_compile(fields_of_each_item_as_views_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(optional_of_null SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(optional_of_an_optional SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(optional_of_an_optional_as_a_member SAYS "has no form: a key is absent or present")
    the_wrong_use_does_not_compile(optional_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(variant_with_two_alternatives_of_one_tag
                                   SAYS "cbor: the tag selects the alternative of a std::variant, so no two alternatives have one tag number")
    the_wrong_use_does_not_compile(variant_with_an_alternative_with_no_tag
                                   SAYS "no matching function for call to 'encode")
    # clang++-23 ends with a signal on this wrong use and gives no message, so the test is not made for it.
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        the_wrong_use_does_not_compile(variant_that_holds_itself SAYS "incomplete type")
    endif()
    the_wrong_use_does_not_compile(enumeration_with_no_fixed_underlying_type
                                   SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(enumeration_over_a_character SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(char_is_no_data_item SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_character SAYS "no matching function for call to 'decode")
    the_wrong_use_does_not_compile(described_private_member SAYS "private")
    the_wrong_use_does_not_compile(described_protected_member SAYS "protected")
    the_wrong_use_does_not_compile(described_static_member SAYS "names a non-static data member of the class itself")
    the_wrong_use_does_not_compile(described_member_function SAYS "names a non-static data member of the class itself")
    the_wrong_use_does_not_compile(described_member_of_a_base SAYS "names a non-static data member of the class itself")
    the_wrong_use_does_not_compile(described_member_twice SAYS "names each member once")
    the_wrong_use_does_not_compile(described_member_under_two_names SAYS "names each member once")
    the_wrong_use_does_not_compile(described_more_names_than_pointers SAYS "has one name for each pointer")
    the_wrong_use_does_not_compile(described_const_member SAYS "names no const member")
    the_wrong_use_does_not_compile(described_bit_field SAYS "bit-field" "bit field")
    the_wrong_use_does_not_compile(described_reference_member SAYS "reference")
    the_wrong_use_does_not_compile(described_name_of_no_member SAYS "no member named 'other'" "is not a member of" "has not been declared")
    the_wrong_use_does_not_compile(described_twice SAYS "redefinition")
    the_wrong_use_does_not_compile(described_inside_a_namespace SAYS "enclosing" "does not enclose" "outside")
    the_wrong_use_does_not_compile(described_after_the_first_use SAYS "after instantiation")
    the_wrong_use_does_not_compile(described_no_default_constructor SAYS "decode fills a T{}")
    the_wrong_use_does_not_compile(described_more_names_than_the_macro_takes SAYS "error")
    the_wrong_use_does_not_compile(described_with_no_tag SAYS "names the tag number of the class")
    the_wrong_use_does_not_compile(described_class_with_no_list SAYS "lists its members in its cbor::describe_members")
    the_wrong_use_does_not_compile(described_pointers_with_no_names SAYS "its pointers and its names together")
    the_wrong_use_does_not_compile(byte_as_a_number SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(view_into_a_const_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(path_view_into_a_const_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_view_into_a_const_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(owning_moved_between_two_memory_resources
                                   SAYS "deleted function"
                                        "deleted operator")
    if(WITH_GMP)
        the_wrong_use_does_not_compile(big_integer_of_a_library_as_a_key SAYS "no matching function for call to 'read")
        the_wrong_use_does_not_compile(variant_with_a_big_integer_of_a_library SAYS "no matching function for call to 'read")
        the_wrong_use_does_not_compile(expression_of_gmp_is_not_written SAYS "no matching function for call to 'encode")
    endif()
    the_wrong_use_does_not_compile(schema_span_as_a_destination SAYS "a std::span of elements is written and is not read")
    the_wrong_use_does_not_compile(schema_deque_of_bool SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_list_of_bytes SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_span_of_elements_that_are_not_const SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_replace_behind_a_list SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_duration_with_a_narrow_count SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_time_of_minutes SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_replace_with_another_duration SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(encode_at_compile_time_of_a_variable_that_is_not_constexpr
                                   SAYS "not usable in a constant expression" "not allowed in a constant expression")
    the_wrong_use_does_not_compile(encode_at_compile_time_of_a_date_that_is_no_date SAYS "throw_invalid_argument")
    the_wrong_use_does_not_compile(time_of_minutes SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(time_of_another_clock SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(duration_with_a_narrow_count SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(variant_with_two_times_of_one_tag
                                   SAYS "cbor: the tag selects the alternative of a std::variant, so no two alternatives have one tag number")
    the_wrong_use_does_not_compile(variant_with_a_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_member_of_another_type SAYS "no matching function for call to 'decode")
    the_wrong_use_does_not_compile(struct_with_a_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_struct_that_holds_itself
                                   SAYS "is not usable in a constant expression"
                                        "must be initialized by a constant expression")
    the_wrong_use_does_not_compile(schema_view_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_view_of_bytes_into_a_temporary SAYS "deleted function" "deleted operator")
    the_wrong_use_does_not_compile(schema_path_outside_a_std_array
                                   SAYS "cbor: the std::array has no element at the index of the path")
    the_wrong_use_does_not_compile(schema_path_into_a_byte_string SAYS "a byte string has no elements")
    the_wrong_use_does_not_compile(schema_byte_string_of_fixed_size_read_as_a_view
                                   SAYS "the value has the type of the member that the path names")
    the_wrong_use_does_not_compile(span_of_fixed_extent SAYS "no matching function for call to 'encode")
    the_wrong_use_does_not_compile(schema_replace_with_a_byte_string_of_another_size
                                   SAYS "no matching function for call to 'replace_at_path")
    the_wrong_use_does_not_compile(schema_enumeration_with_no_fixed_type
                                   SAYS "no matching function for call to 'decode")
    the_wrong_use_does_not_compile(schema_optional_of_an_optional SAYS "no matching function for call to 'decode")
    the_wrong_use_does_not_compile(schema_map_with_a_floating_key SAYS "no matching function for call to 'decode")
    the_wrong_use_does_not_compile(map_with_a_floating_key SAYS "no matching function for call to 'read")
    the_wrong_use_does_not_compile(set_with_a_floating_key SAYS "no matching function for call to 'read")
    the_wrong_use_does_not_compile(deque_of_bool SAYS "no matching function for call to 'read")
    if(the_compiler_has_an_integer_of_128_bits)
        the_wrong_use_does_not_compile(variant_with_an_integer_of_128_bits SAYS "no matching function for call to 'read")
        the_wrong_use_does_not_compile(map_with_a_key_of_128_bits SAYS "no matching function for call to 'read")
        the_wrong_use_does_not_compile(bignum_is_not_written SAYS "a cbor::bignum is read and is not written")
        the_wrong_use_does_not_compile(bignum_into_a_temporary SAYS "deleted function" "deleted operator")
        the_wrong_use_does_not_compile(bignum_is_set_by_decode_only SAYS "no matching function for call to" "no matching constructor")
    endif()
    the_wrong_use_does_not_compile(span_as_a_destination SAYS "a std::span of elements is written and is not read")
    the_wrong_use_does_not_compile(variant_with_a_set SAYS "no matching function for call to 'read")
    the_wrong_use_does_not_compile(path_with_braces_that_are_not_empty
                                   SAYS "no matching function for call to 'at_path")
    the_wrong_use_does_not_compile(schema_index_argument_into_a_tuple
                                   SAYS "cbor: the index of an element of a std::pair or of a std::tuple is written in the path")
    the_wrong_use_does_not_compile(schema_struct_with_a_tag_of_a_standard_type
                                   SAYS "cbor: this tag belongs to a type of the standard library")
    the_wrong_use_does_not_compile(schema_view_in_a_container_into_a_temporary
                                   SAYS "deleted function"
                                        "deleted operator")
    the_wrong_use_does_not_compile(schema_struct_with_no_tag
                                   SAYS "cbor: a struct or a class with no tag is not processed")
    the_wrong_use_does_not_compile(schema_member_struct_with_no_tag
                                   SAYS "cbor: a struct or a class with no tag is not processed")
    the_wrong_use_does_not_compile(tagged_item_of_a_struct
                                   SAYS "cbor: a struct names its own tag, and a cbor::tagged_item holds no struct")
    the_wrong_use_does_not_compile(struct_with_a_tag_of_a_standard_type
                                   SAYS "cbor: this tag belongs to a type of the standard library")
    the_wrong_use_does_not_compile(struct_with_a_base_class
                                   SAYS "cbor: a struct with a base class is not read"
                                        "both it and its base class")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        the_wrong_use_does_not_compile(view_that_outlives_its_bytes
                                   SAYS "does not live long enough"
                                   OPTIONS -Wlifetime-safety -Wno-lifetime-safety-invalidation)
    endif()
    get_property(wrong_uses GLOBAL PROPERTY wrong_uses)
    string(REPLACE ";" "," wrong_uses_in_one_argument "${wrong_uses}")
    get_property(objects_of_the_wrong_uses GLOBAL PROPERTY objects_of_the_wrong_uses)
    string(REPLACE ";" "," objects_in_one_argument "${objects_of_the_wrong_uses}")
    add_test(NAME the_wrong_uses_were_built
             COMMAND ${CMAKE_COMMAND} -DBUILD_DIRECTORY=${CMAKE_BINARY_DIR} -DTARGETS=${wrong_uses_in_one_argument}
                     -DOBJECTS=${objects_in_one_argument}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/build-and-go-on-after-an-error.cmake)
    set_tests_properties(the_wrong_uses_were_built PROPERTIES FIXTURES_SETUP the_wrong_uses_were_built)
endif()
