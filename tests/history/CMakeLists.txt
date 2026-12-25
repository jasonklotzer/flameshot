find_package(Qt6 REQUIRED COMPONENTS Core Gui Test)
set(CMAKE_AUTOMOC ON)
add_executable(test_history test_history.cpp
               ${CMAKE_SOURCE_DIR}/src/history/capturehistory.cpp
               ${CMAKE_SOURCE_DIR}/src/history/capturesource.cpp)
target_include_directories(test_history PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_history PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
add_test(NAME history COMMAND test_history)
