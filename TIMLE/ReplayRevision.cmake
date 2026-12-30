execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${REPOSITORY}" rev-parse --verify HEAD
    OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks -C "${REPOSITORY}" status --porcelain --untracked-files=no
    OUTPUT_VARIABLE changes COMMAND_ERROR_IS_FATAL ANY)
if(changes)
    string(APPEND revision "-dirty")
endif()

file(CONFIGURE OUTPUT "${OUTPUT}"
    CONTENT "#define TIMLE_REVISION \"@revision@\"\n" @ONLY)
