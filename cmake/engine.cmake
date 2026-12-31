# A local checkout is an explicit choice. Otherwise the engine is always this revision.
set(DEF_ENGINE "" CACHE PATH "Local Definitive Engine source directory")
if(DEF_ENGINE)
    add_subdirectory("${DEF_ENGINE}" engine EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(definitive_engine
        URL https://codeload.github.com/missingno7/definitive_engine/tar.gz/65f5d2b14c63221d4c972014beb1058475809638
        URL_HASH SHA256=ff0d3996f6919b00cff37bc35a95599d5e63e476c9717ad94a54745d98986d5c
        TLS_VERIFY ON)
    FetchContent_MakeAvailable(definitive_engine)
    set(DEF_ENGINE "${definitive_engine_SOURCE_DIR}")
endif()
message(STATUS "Definitive Engine: ${DEF_ENGINE}")
