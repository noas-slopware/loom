# readelf -d shows no Qt library among arcd's dependencies.
execute_process(COMMAND readelf -d ${BIN} OUTPUT_VARIABLE out RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "readelf failed")
endif()
if(out MATCHES "libQt")
    message(FATAL_ERROR "arcd links Qt:\n${out}")
endif()
message(STATUS "no Qt in arcd")
