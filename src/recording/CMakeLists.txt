target_sources(
  flameshot
  PRIVATE annotationhistory.h
          recordinggeometry.h
          recordinggeometry.cpp
          recordingoverlay.h
          recordingoverlay.cpp
          recordingsession.h
          recordingsession.cpp
          recordingtoolbar.h
          recordingtoolbar.cpp
          screencastclient.h
          screencastclient.cpp
          ../tools/record/recordtool.h
          ../tools/record/recordtool.cpp
)
target_compile_definitions(flameshot PRIVATE ENABLE_RECORDING=1)
target_include_directories(flameshot PRIVATE ${XCB_INCLUDE_DIR})
target_link_libraries(flameshot ${XCB_LIBRARY})
