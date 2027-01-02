# Add after the game, data, sound, and platform C libraries have been defined.
add_library(simulation STATIC src/simulation.cpp)
target_include_directories(simulation PUBLIC src)
target_link_libraries(simulation PUBLIC dave_sound dave_platform)

add_executable(dave_logic src/logic_main.cpp)
target_link_libraries(dave_logic PRIVATE simulation def::engine)
