find_package(Qt6 REQUIRED COMPONENTS Core Test)
set(CMAKE_AUTOMOC ON)
add_executable(test_recording test_recording.cpp
               ${CMAKE_SOURCE_DIR}/src/recording/recordinggeometry.cpp)
target_include_directories(test_recording PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_recording PRIVATE Qt6::Core Qt6::Test)
add_test(NAME recording COMMAND test_recording)
