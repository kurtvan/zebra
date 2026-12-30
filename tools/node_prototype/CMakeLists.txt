# A prototype of the node graph drawn in 3D, to try by hand. Nothing in Zebra uses it. See README.md.
add_library(gv_node_prototype_model STATIC
    Displays.cpp
    Dots.cpp
    Face.cpp
    Figures.cpp
    Graph.cpp
    Hands.cpp
    Places.cpp
    Route.cpp
    Seen.cpp
    Signals.cpp
    Sketch.cpp
    Trail.cpp
    View.cpp
    WireInHand.cpp
    Wiring.cpp)
target_include_directories(gv_node_prototype_model PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(gv_node_prototype_model PUBLIC cxx_std_20)
target_link_libraries(gv_node_prototype_model PRIVATE gv_warnings)

add_executable(gv_node_prototype
    main.cpp
    BigPixels.cpp
    Blocks.cpp
    DisplayPainter.cpp
    Drawing.cpp
    Filming.cpp
    GraphPicture.cpp
    Hud.cpp
    Landscape.cpp
    Lettering.cpp
    Lines.cpp
    NodeText.cpp
    Options.cpp
    Paper.cpp
    Pinch.mm
    Program.cpp
    Prototype.cpp
    Screens.cpp
    Solids.cpp
    Window.cpp
    Wires.cpp)
target_include_directories(gv_node_prototype SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_compile_definitions(gv_node_prototype PRIVATE
    GL_SILENCE_DEPRECATION
    PROTOTYPE_FONT="${CMAKE_SOURCE_DIR}/assets/fonts/FiraMono-Regular.ttf")
target_link_libraries(gv_node_prototype PRIVATE
    gv_node_prototype_model gv_warnings imgui SDL2::SDL2 OpenGL::GL "-framework AppKit")
