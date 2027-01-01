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
        URL https://codeload.github.com/missingno7/definitive_engine/tar.gz/06b10522108b44858f0a2cd893a25404496c58a5
        URL_HASH SHA256=8066ba3d97d6da0ba4b1b0748a75c77e16121f4a1b6f9d8d1c58c8822cf04fb2
        TLS_VERIFY ON)
    FetchContent_MakeAvailable(definitive_engine)
    set(DEF_ENGINE "${definitive_engine_SOURCE_DIR}")
endif()
message(STATUS "Definitive Engine: ${DEF_ENGINE}")
