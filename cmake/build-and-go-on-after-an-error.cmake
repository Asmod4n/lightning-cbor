# usage: cmake -DBUILD_DIRECTORY=<dir> -DTARGETS=<a,b,c> -P build-and-go-on-after-an-error.cmake
# Builds every target of the list in one call that goes on after an error. A target that does not compile
# leaves no object file. The result of the build is not the result of this script.
string(REPLACE "," ";" targets "${TARGETS}")
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD_DIRECTORY} --target ${targets} -- -k 0
                OUTPUT_QUIET ERROR_QUIET)
