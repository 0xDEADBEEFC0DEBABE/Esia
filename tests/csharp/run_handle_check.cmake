# Keep both intermediate and final outputs separate from a parallel esia_csharp_check build.
execute_process(COMMAND "${DOTNET}" build "${CMAKE_CURRENT_LIST_DIR}/HandleCheck/HandleCheck.csproj"
                -c Release --artifacts-path "${WORK}/artifacts" -o "${WORK}/bin" --nologo -v quiet
                RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "HandleCheck build failed (${rc}):\n${out}\n${err}")
endif()
set(ENV{PATH} "${LIB_DIR};$ENV{PATH}")
execute_process(COMMAND "${DOTNET}" "${WORK}/bin/HandleCheck.dll"
                RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "HandleCheck failed (${rc}):\n${out}\n${err}")
endif()
message(STATUS "${out}")
