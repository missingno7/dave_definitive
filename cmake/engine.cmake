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
        URL https://codeload.github.com/missingno7/definitive_engine/tar.gz/3b47c28931a04c798f85c2528de891a91b00e5c1
        URL_HASH SHA256=f5bca3a565f6b99a8af73b8ca71853feb7d3b51cab00701f3024bbf58dd51041
        TLS_VERIFY ON)
    FetchContent_MakeAvailable(definitive_engine)
    set(DEF_ENGINE "${definitive_engine_SOURCE_DIR}")
endif()
message(STATUS "Definitive Engine: ${DEF_ENGINE}")
