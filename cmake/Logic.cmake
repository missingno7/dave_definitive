# Add after the game, data, sound, and platform C libraries have been defined.
add_library(simulation STATIC src/simulation.cpp)
target_include_directories(simulation PUBLIC src)
target_link_libraries(simulation PUBLIC dave_sound dave_platform)

add_executable(dave_logic src/logic_main.cpp)
target_link_libraries(dave_logic PRIVATE simulation)

if(BUILD_TESTING AND DAVE_DATA AND DAVE_LEVEL1)
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME logic_level1 COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/logic_level1.py"
        $<TARGET_FILE:dave_logic> "${DAVE_DATA}" "${DAVE_LEVEL1}")
endif()
