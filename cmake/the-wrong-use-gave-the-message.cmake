# usage: cmake -DOBJECT=<file> -DERRORS=<file> "-DMESSAGES=<text>[|<text>...]" -P the-wrong-use-gave-the-message.cmake
# Fails when the object file of a wrong use exists, or when what the compiler said holds none of the texts.
if(EXISTS "${OBJECT}")
    message(FATAL_ERROR "the wrong use compiled: ${OBJECT}")
endif()
file(READ "${ERRORS}" errors)
string(REPLACE "|" ";" messages "${MESSAGES}")
foreach(text IN LISTS messages)
    string(FIND "${errors}" "${text}" at)
    if(NOT at EQUAL -1)
        return()
    endif()
endforeach()
message(FATAL_ERROR "the compiler did not say one of: ${MESSAGES}\nIt said:\n${errors}")
