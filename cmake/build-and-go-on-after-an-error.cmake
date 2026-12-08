# usage: cmake -DBUILD_DIRECTORY=<dir> -DTARGETS=<a,b,c> -DOBJECTS=<file,file,file> -P build-and-go-on-after-an-error.cmake
# Removes the object file of every target, then builds every target of the list in one call that goes on after
# an error. A compiler that fails leaves an object file of an earlier build where it is, so without the removal
# a wrong use that compiled once would count as compiled for ever. A target that does not compile leaves no
# object file. The result of the build is not the result of this script.
string(REPLACE "," ";" targets "${TARGETS}")
string(REPLACE "," ";" objects "${OBJECTS}")
file(REMOVE ${objects})
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD_DIRECTORY} --target ${targets} -- -k 0
                OUTPUT_QUIET ERROR_QUIET)
