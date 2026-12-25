# Linux: the linker lets undefined symbols through for the game code's sake (__imp__sub_..., found in its library).
# Any other name of the runtime's own that nothing defines would end the program at its first call: an error here.
execute_process(COMMAND ${NM} -D --undefined-only ${FILE} OUTPUT_VARIABLE symbols RESULT_VARIABLE failed)
if(failed)
    message(FATAL_ERROR "${NM} cannot read ${FILE}")
endif()
string(REGEX MATCHALL " U [^\n]+" symbols "${symbols}")
foreach(symbol IN LISTS symbols)
    # those of the system's libraries carry a version: name@GLIBC_2.34
    if(NOT symbol MATCHES "@" AND NOT symbol MATCHES "__imp__sub_")
        string(APPEND missing "\n ${symbol}")
    endif()
endforeach()
if(missing)
    file(REMOVE ${FILE})
    message(FATAL_ERROR "nothing defines:${missing}")
endif()
