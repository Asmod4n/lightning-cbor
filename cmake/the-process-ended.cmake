# usage: cmake -DPROGRAM=<file> -P the-process-ended.cmake
# Fails when the program returns 0: a wrong use must end the process.
execute_process(COMMAND "${PROGRAM}" RESULT_VARIABLE result)
if(result EQUAL 0)
    message(FATAL_ERROR "the wrong use did not end the process: ${PROGRAM}")
endif()
