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
        URL https://codeload.github.com/missingno7/definitive_engine/tar.gz/dacb667a4eaf0e827ee76024ad057c0377bbfcb7
        URL_HASH SHA256=2e0ae7044f3f8dc4225fd9c251ad8e9b5bfadb85ee4e0abce754fc24fa4fb902
        TLS_VERIFY ON)
    FetchContent_MakeAvailable(definitive_engine)
    set(DEF_ENGINE "${definitive_engine_SOURCE_DIR}")
endif()
message(STATUS "Definitive Engine: ${DEF_ENGINE}")
