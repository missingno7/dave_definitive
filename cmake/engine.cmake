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
        URL https://codeload.github.com/missingno7/definitive_engine/tar.gz/a5f2bddc941ca5c83a79119ffb6bf4cd0a699660
        URL_HASH SHA256=7041acffe90a26a3366ec1e816761f68ec893c441685be9345bf3e8da32201be
        TLS_VERIFY ON)
    FetchContent_MakeAvailable(definitive_engine)
    set(DEF_ENGINE "${definitive_engine_SOURCE_DIR}")
endif()
message(STATUS "Definitive Engine: ${DEF_ENGINE}")
