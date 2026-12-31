set(target_name water-fft)
set(shaders shaders/water.vert shaders/water.frag)
add_executable(${target_name} main.cpp ../FftWaves.h ${shaders})
source_group(shaders FILES ${shaders})
target_include_directories(${target_name} PRIVATE ${OSG_INCLUDE_DIR})
foreach(lib OSG_LIBRARY OPENTHREADS_LIBRARY OSGUTIL_LIBRARY OSGVIEWER_LIBRARY OSGGA_LIBRARY)
    target_link_libraries(${target_name} PRIVATE debug ${${lib}_DEBUG} optimized ${${lib}_RELEASE})
endforeach()
set_target_properties(${target_name} PROPERTIES FOLDER "osg/sample"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:water-fft>"
    VS_DEBUGGER_ENVIRONMENT "PATH=%PATH%;${runtime_dir}")
