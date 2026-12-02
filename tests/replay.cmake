foreach(style IN ITEMS lf crlf)
    set(newline "\n")
    if(style STREQUAL "crlf")
        set(newline "\r\n")
    endif()
    set(input "${CMAKE_CURRENT_BINARY_DIR}/replay-${style}.csv")
    string(JOIN "${newline}" csv "kind,id,side,price,size" "gtc,1,sell,100,2"
        "gtc,2,sell,100,3" "market,3,buy,0,4" "")
    file(WRITE "${input}" "${csv}")
    execute_process(COMMAND "${REPLAY}" "${input}" RESULT_VARIABLE status
        OUTPUT_VARIABLE tape ERROR_VARIABLE summary)
    if(NOT status EQUAL 0 OR NOT tape STREQUAL "maker,taker,price,lots\n1,3,100,2\n2,3,100,2\n"
       OR NOT summary STREQUAL "commands=3 trades=2 rejects=0 levels=1\n")
        message(FATAL_ERROR "${style}: ${status}, ${tape}, ${summary}")
    endif()
endforeach()
