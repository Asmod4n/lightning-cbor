# usage: cmake -DOBJECT=<file> -P the-object-does-not-exist.cmake
# Fails when the object file of a wrong use exists: the wrong use compiled.
if(EXISTS "${OBJECT}")
    message(FATAL_ERROR "the wrong use compiled: ${OBJECT}")
endif()
