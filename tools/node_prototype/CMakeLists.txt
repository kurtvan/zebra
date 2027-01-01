# The 3D node graph (src/graphview/) as a program of its own, to try looks quickly. See README.md.

# Its made-up graph, apart from the program because the library's tests handle it too.
add_library(gv_node_prototype_demo STATIC DemoGraph.cpp DemoWiring.cpp)
target_include_directories(gv_node_prototype_demo PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gv_node_prototype_demo PUBLIC gv_graphview PRIVATE gv_warnings)

add_executable(gv_node_prototype
    main.cpp
    Filming.cpp
    FramePicture.cpp
    Hud.cpp
    Landscape.cpp
    Options.cpp
    Pinch.mm
    Prototype.cpp
    ShowScene.cpp
    Window.cpp)
target_compile_definitions(gv_node_prototype PRIVATE GL_SILENCE_DEPRECATION)
target_include_directories(gv_node_prototype SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(gv_node_prototype PRIVATE
    gv_node_prototype_demo gv_graphview_gl gv_app_nodes gv_engine gv_warnings SDL2::SDL2
    "-framework AppKit")
