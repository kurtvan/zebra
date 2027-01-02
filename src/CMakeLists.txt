configure_file(common/app_info.hpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/app_info.hpp" @ONLY)

add_library(gv_common STATIC
    common/log.cpp
    common/log.hpp
    common/Portable.hpp
    common/Portable.cpp
    common/paths.hpp
    common/FolderMigration.cpp
    common/FolderMigration.hpp
    common/memory.hpp
    common/metrics/FrameClock.hpp
    common/metrics/FrameStats.cpp
    common/metrics/FrameStats.hpp
    common/metrics/GlObjects.hpp
    common/metrics/Metrics.cpp
    common/metrics/LatencyLedger.hpp
    common/metrics/Metrics.hpp
    common/metrics/MetricsSample.cpp
    common/metrics/MetricsSample.hpp
    common/metrics/MetricsSampler.cpp
    common/metrics/MetricsSampler.hpp
    common/metrics/CpuByThreadName.cpp
    common/metrics/SystemStats.hpp
    common/SpscRingBuffer.hpp
    common/FileStatus.cpp
    common/FileStatus.hpp
    common/FitRect.hpp
    common/ThumbnailVisible.hpp
    common/Profiler.cpp
    common/Profiler.hpp
    common/ProfilerSystem.hpp
    common/ZoneRing.hpp
    common/TraceExport.cpp
    common/TraceExport.hpp)

# The system-specific implementations live in their own per-system folders.
if(APPLE)
    target_sources(gv_common PRIVATE
        common/macos/paths.mm
        common/macos/memory.cpp
        common/macos/SystemStats.cpp
        common/macos/ProfilerSystem.cpp)
    target_link_libraries(gv_common PRIVATE
        "-framework Foundation" "-framework IOKit" "-framework CoreFoundation")
    set_source_files_properties(common/macos/paths.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
elseif(WIN32)
    target_sources(gv_common PRIVATE
        common/windows/paths.cpp
        common/windows/memory.cpp
        common/windows/SystemStats.cpp
        common/windows/ProfilerSystem.cpp)
    target_link_libraries(gv_common PRIVATE shell32 ole32 psapi)
else()
    target_sources(gv_common PRIVATE
        common/linux/paths.cpp
        common/linux/memory.cpp
        common/linux/SystemStats.cpp
        common/linux/ProfilerSystem.cpp)
    target_link_libraries(gv_common PRIVATE pthread)
endif()

target_include_directories(gv_common PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(gv_common PUBLIC cxx_std_20)
target_link_libraries(gv_common PRIVATE gv_warnings)

if(GV_BUILD_DRAWING)

# The profiler's GPU zones (GL timer queries), kept apart so gv_common stays free of GL.
add_library(gv_profiler_gl STATIC
    common/GpuTimer.cpp
    common/GpuTimer.hpp)
target_compile_definitions(gv_profiler_gl PUBLIC GL_SILENCE_DEPRECATION)
target_link_libraries(gv_profiler_gl PUBLIC gv_common OpenGL::GL PRIVATE gv_warnings)

add_library(gv_model STATIC
    model/Arrange.cpp
    model/Arrange.hpp
    model/EditKind.cpp
    model/EditKind.hpp
    model/FormatMigrations.cpp
    model/FormatMigrations.hpp
    model/Graph.cpp
    model/WireInsert.cpp
    model/WireInsert.hpp
    model/Graph.hpp
    model/PictureDrag.cpp
    model/PictureDrag.hpp
    model/PicturePlacement.cpp
    model/PicturePlacement.hpp
    model/PictureSnap.cpp
    model/PictureSnap.hpp
    model/PicturesOnFrame.cpp
    model/PicturesOnFrame.hpp
    model/GraphJson.cpp
    model/GroupEdits.cpp
    model/GroupFlatten.cpp
    model/Groups.hpp
    model/Boxed.hpp
    model/Colour.cpp
    model/Colour.hpp
    model/BuiltInShaderPath.cpp
    model/BuiltInShaderPath.hpp
    model/GraphJson.hpp
    model/LegacyScene.cpp
    model/LegacyScene.hpp
    model/NodeList.cpp
    model/NodeList.hpp
    model/MissingFiles.cpp
    model/MissingFiles.hpp
    model/Performance.cpp
    model/Performance.hpp
    model/PerformanceJson.cpp
    model/PerformanceJson.hpp
    model/PerformanceValidation.cpp
    model/PerformanceValidation.hpp
    model/Timeline.cpp
    model/Timeline.hpp
    model/LivePreview.cpp
    model/LivePreview.hpp
    model/WebExport.cpp
    model/WebExport.hpp
    model/WebExportFolder.cpp
    model/WebExportFolder.hpp
    model/WebFallback.cpp
    model/WebFallback.hpp
    model/WebImage.cpp
    model/WebImage.hpp
    model/Document.cpp
    model/Document.hpp
    model/nodes/NodeColours.cpp
    model/nodes/NodeColours.hpp
    model/nodes/NodeDef.cpp
    model/nodes/NodeDef.hpp
    model/nodes/NodeHelp.cpp
    model/nodes/NodeHelp.hpp
    model/nodes/NodeJson.hpp
    model/nodes/VideoSourceNode.cpp
    model/nodes/ContrastNode.cpp
    model/nodes/SaturationNode.cpp
    model/nodes/LumaGateNode.cpp
    model/nodes/OpacityNode.cpp
    model/nodes/LfoNode.cpp
    model/nodes/LfoNode.hpp
    model/nodes/AudioInNode.cpp
    model/nodes/EnvelopeNode.cpp
    model/nodes/BandNode.cpp
    model/nodes/BandNode.hpp
    model/nodes/MathNode.cpp
    model/nodes/MathNode.hpp
    model/nodes/ThresholdNode.cpp
    model/nodes/ThresholdNode.hpp
    model/nodes/SmoothNode.cpp
    model/nodes/SmoothNode.hpp
    model/nodes/SpeedNode.cpp
    model/nodes/SpeedNode.hpp
    model/nodes/LogicNode.cpp
    model/nodes/LogicNode.hpp
    model/SceneObjects.cpp
    model/SceneObjects.hpp
    model/nodes/BoxNode.cpp
    model/nodes/SphereNode.cpp
    model/nodes/PlaneNode.cpp
    model/nodes/TorusNode.cpp
    model/nodes/TransformNode.cpp
    model/nodes/JoinObjectsNode.cpp
    model/nodes/MaterialNode.cpp
    model/nodes/LightNode.cpp
    model/nodes/CameraNode.cpp
    model/nodes/ParticlesNode.cpp
    model/nodes/PositionNode.cpp
    model/nodes/ConstantNode.cpp
    model/nodes/FieldMathNode.cpp
    model/nodes/FieldMathNode.hpp
    model/nodes/NoiseNode.cpp
    model/nodes/DrawFieldNode.cpp
    model/nodes/OctavesNode.cpp
    model/nodes/FieldSpaceNode.cpp
    model/nodes/FieldSpaceNode.hpp
    model/nodes/CellsNode.cpp
    model/nodes/FieldDistanceNode.cpp
    model/nodes/FieldDistanceNode.hpp
    model/nodes/ExpressionNode.cpp
    model/nodes/GroupNode.cpp
    model/nodes/ImageNode.cpp
    model/nodes/BeatNode.cpp
    model/nodes/InvertNode.cpp
    model/nodes/ColourKeyNode.cpp
    model/nodes/BlendNode.cpp
    model/nodes/BlendNode.hpp
    model/nodes/TextNode.cpp
    model/nodes/PlacePictureNode.cpp
    model/nodes/RaymarchNode.cpp
    model/nodes/FieldShapeNode.cpp
    model/nodes/FieldGroundNode.cpp
    model/nodes/MilkdropPresetNode.cpp
    model/nodes/SwitcherNode.cpp
    model/nodes/ViewportNode.cpp
    model/nodes/IsfShaderNode.cpp
    model/nodes/IsfShaderNode.hpp)
# Public: model/nodes/NodeDef.hpp names nlohmann::json in the node definitions' signatures, and
# model/nodes/IsfShaderNode.hpp the parsed ISF header.
target_link_libraries(gv_model PUBLIC gv_common gv_isf nlohmann_json::nlohmann_json PRIVATE gv_warnings)

# What a 3D Camera sees, described: pure, so tests check it without GL.
add_library(gv_scene3d STATIC
    scene3d/Scene3d.cpp
    scene3d/Scene3d.hpp
    scene3d/Geometry.cpp
    scene3d/Geometry.hpp
    scene3d/Flight.cpp
    scene3d/Flight.hpp
    scene3d/Aim.cpp
    scene3d/Aim.hpp
    scene3d/ObjectMiddle.cpp
    scene3d/ObjectMiddle.hpp
    scene3d/Ride.cpp
    scene3d/Ride.hpp
    scene3d/FieldSurfaces.cpp
    scene3d/FieldSurfaces.hpp
    scene3d/Framing.cpp
    scene3d/Framing.hpp
    scene3d/Meshes.cpp
    scene3d/Meshes.hpp
    scene3d/EmitSurface.cpp
    scene3d/EmitSurface.hpp
    scene3d/ParticleLedger.cpp
    scene3d/ParticleLedger.hpp
    scene3d/ParticlePush.cpp
    scene3d/ParticlePush.hpp)
target_link_libraries(gv_scene3d PUBLIC gv_model gv_field PRIVATE gv_warnings)

# Field patches compiled to one GLSL function (value and gradient): pure, so tests check it without GL.
add_library(gv_field STATIC
    field/FieldCompiler.cpp
    field/FieldCompiler.hpp
    field/FieldMaths.cpp
    field/FieldMaths.hpp
    field/FieldMathsGlsl.cpp
    field/FieldNoise.cpp
    field/FieldNoise.hpp
    field/FieldOctaves.cpp
    field/FieldOctaves.hpp
    field/FieldPeriod.cpp
    field/FieldSpace.cpp
    field/FieldSpace.hpp
    field/FieldCells.cpp
    field/FieldCells.hpp
    field/FieldDistance.cpp
    field/FieldDistance.hpp
    field/FieldExpression.cpp
    field/FieldExpression.hpp)
target_link_libraries(gv_field PUBLIC gv_model PRIVATE gv_warnings)

# What a 3D Camera sees, drawn: its passes, on a lane's GL context.
add_library(gv_scene3d_gl STATIC
    scene3d/CameraRenderer.cpp
    scene3d/CameraRenderer.hpp
    scene3d/CopiedDots.cpp
    scene3d/CopiedDots.hpp
    scene3d/FieldSurfacesPass.cpp
    scene3d/FieldSurfacesPass.hpp
    scene3d/GlProgram.cpp
    scene3d/GlProgram.hpp
    scene3d/Lighting.cpp
    scene3d/Lighting.hpp
    scene3d/SurfaceUniforms.cpp
    scene3d/SurfaceUniforms.hpp
    scene3d/ParticleGl.cpp
    scene3d/ParticleGl.hpp
    scene3d/ParticleSystem.cpp
    scene3d/ParticleSystem.hpp
    scene3d/ParticlesPass.cpp
    scene3d/ParticlesPass.hpp
    scene3d/MaterialUniforms.cpp
    scene3d/MaterialUniforms.hpp)
target_compile_definitions(gv_scene3d_gl PRIVATE GL_SILENCE_DEPRECATION)
target_link_libraries(gv_scene3d_gl PUBLIC gv_scene3d OpenGL::GL PRIVATE gv_common gv_field gv_warnings)

add_library(gv_library STATIC
    library/PresetParsing.cpp
    library/PresetParsing.hpp
    library/Library.cpp
    library/Library.hpp
    library/LibraryPane.cpp
    library/LibraryPane.hpp
    library/PresetStepping.cpp
    library/PresetStepping.hpp)
target_link_libraries(gv_library PUBLIC gv_common gv_model PRIVATE gv_io gv_isf gv_warnings nlohmann_json::nlohmann_json)

add_library(gv_thumbnails STATIC
    thumbnails/ThumbnailService.cpp
    thumbnails/ThumbnailService.hpp
    thumbnails/ShaderPreview.cpp
    thumbnails/ShaderPreview.hpp
    thumbnails/SlotPlan.hpp
    thumbnails/Tiles.hpp
    thumbnails/PreviewSchedule.cpp
    thumbnails/PreviewSchedule.hpp
    thumbnails/PreviewTriggers.cpp
    thumbnails/PreviewTriggers.hpp
    thumbnails/SignalHistory.cpp
    thumbnails/SignalHistory.hpp
    thumbnails/FieldPreview.cpp
    thumbnails/FieldPreview.hpp
    thumbnails/FieldPreviewShaders.cpp
    thumbnails/FieldPreviewShaders.hpp
    thumbnails/ObjectPreview.cpp
    thumbnails/ObjectPreview.hpp
    thumbnails/ObjectPreviewPainter.cpp
    thumbnails/ObjectPreviewPainter.hpp
    thumbnails/PreviewRenderer.cpp
    thumbnails/PreviewRenderer.hpp)
target_include_directories(gv_thumbnails SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_compile_definitions(gv_thumbnails PRIVATE GL_SILENCE_DEPRECATION)
target_link_libraries(gv_thumbnails PUBLIC gv_common gv_profiler_gl gv_field gv_scene3d_gl SDL2::SDL2 OpenGL::GL libprojectM::projectM
                      PRIVATE gv_io gv_isf_gl gv_warnings)

add_library(gv_io STATIC
    io/MidiInput.hpp
    io/MidiDecode.cpp
    io/macos/CoreMidiInput.mm
    io/AudioInput.hpp
    io/sdl/SdlAudioInput.cpp
    io/AudioTestBeat.cpp
    io/TestBeat.cpp
    io/TestBeat.hpp
    io/AudioOutput.hpp
    io/sdl/SdlAudioOutput.cpp
    io/VideoSource.hpp
    io/VideoProbe.hpp
    io/macos/VideoProbe.mm
    io/AudioFile.hpp
    io/macos/AudioFile.mm
    io/AudioClipCache.cpp
    io/AudioClipCache.hpp
    io/VideoFrames.hpp
    io/macos/VideoFrames.mm
    io/macos/RectToTexture.cpp
    io/macos/RectToTexture.hpp
    io/macos/FileVideoSource.mm
    io/VideoFrameReader.hpp
    io/macos/VideoFrameReader.mm
    io/VideoPlayhead.hpp
    io/VideoPlayhead.cpp
    io/macos/SteppedVideoSource.mm
    io/macos/SyphonVideoSource.mm
    io/VideoWriter.hpp
    io/macos/VideoWriter.mm
    io/HttpRequest.cpp
    io/HttpRequest.hpp
    io/LivePresetCache.cpp
    io/LivePresetCache.hpp
    io/LivePreviewServer.cpp
    io/LivePreviewServer.hpp
    io/LocalSockets.cpp
    io/LocalSockets.hpp
    io/WebPresetConverter.hpp
    io/macos/WebPresetConverter.mm
    io/WebImageWriter.hpp
    io/macos/WebImageWriter.mm)
target_compile_options(gv_io PRIVATE "-F${SYPHON_FRAMEWORK_DIR}")
target_compile_definitions(gv_io PRIVATE GL_SILENCE_DEPRECATION)
target_link_libraries(gv_io PUBLIC gv_common gv_model SDL2::SDL2 OpenGL::GL PRIVATE gv_warnings "${SYPHON_FRAMEWORK}"
    "-framework CoreMIDI" "-framework CoreFoundation" "-framework AudioToolbox" "-framework AVFoundation" "-framework CoreVideo"
    "-framework CoreMedia" "-framework CoreGraphics" "-framework QuartzCore" "-framework Foundation"
    "-framework JavaScriptCore" "-framework ImageIO" "-framework UniformTypeIdentifiers")

# ISF shaders: the header parser and GLSL translator are pure (unit tested); the program needs GL.
add_library(gv_isf STATIC
    isf/IsfHeader.cpp
    isf/IsfHeader.hpp
    isf/IsfSize.cpp
    isf/IsfSize.hpp)
target_link_libraries(gv_isf PUBLIC gv_common PRIVATE gv_warnings nlohmann_json::nlohmann_json)

add_library(gv_isf_gl STATIC
    isf/IsfBuffers.cpp
    isf/IsfBuffers.hpp
    isf/IsfProgram.cpp
    isf/IsfProgram.hpp)
target_compile_definitions(gv_isf_gl PRIVATE GL_SILENCE_DEPRECATION)
target_link_libraries(gv_isf_gl PUBLIC gv_isf OpenGL::GL PRIVATE gv_warnings)

add_library(gv_engine STATIC
    engine/ScenePool.cpp
    engine/ScenePool.hpp
    engine/Lane.cpp
    engine/Lane.hpp
    engine/LaneDraw.cpp
    engine/LanePrepare.cpp
    engine/LaneShaders.cpp
    engine/LaneShared.hpp
    engine/LaneTextures.cpp
    engine/LaneTick.cpp
    engine/PresetClock.cpp
    engine/PresetClock.hpp
    engine/ProjectmGlGauges.hpp
    engine/Engine.cpp
    engine/Engine.hpp
    engine/EngineAudio.cpp
    engine/EnginePerformance.cpp
    engine/EngineShared.hpp
    engine/EngineNodeCosts.cpp
    engine/EngineNodePictures.cpp
    engine/EngineStatus.cpp
    engine/EngineLostFiles.cpp
    engine/EngineSwitchers.cpp
    engine/EngineTick.cpp
    engine/FileWatcher.cpp
    engine/FileWatcher.hpp
    engine/EngineClock.cpp
    engine/EngineClock.hpp
    engine/SwitcherClock.cpp
    engine/FullScreenShader.cpp
    engine/FinishedFrames.cpp
    engine/FinishedFrames.hpp
    engine/PictureMixer.cpp
    engine/SwitcherClock.hpp
    engine/BeatHit.cpp
    engine/BeatHit.hpp
    engine/EnvelopeFollower.cpp
    engine/EnvelopeFollower.hpp
    engine/BandFilter.cpp
    engine/BandFilter.hpp
    engine/AudioSpectrum.cpp
    engine/AudioSpectrum.hpp
    engine/BeatTracker.cpp
    engine/BeatTracker.hpp
    engine/OnsetTempo.cpp
    engine/OnsetTempo.hpp
    engine/BeatPulse.cpp
    engine/BeatPulse.hpp
    engine/LfoBeatCounter.cpp
    engine/LfoBeatCounter.hpp
    engine/SmoothGlides.cpp
    engine/SmoothGlides.hpp
    engine/LiveNodeStates.hpp
    engine/SpeedPlaces.cpp
    engine/SpeedPlaces.hpp
    engine/SceneAudio.cpp
    engine/SceneAudio.hpp
    engine/SourceAudio.cpp
    engine/SourceAudio.hpp
    engine/TimelinePlayer.cpp
    engine/TimelinePlayer.hpp
    engine/VideoChain.cpp
    engine/PictureBlender.cpp
    engine/PicturePlacer.cpp
    engine/PicturePlacer.hpp
    engine/VideoChain.hpp
    engine/StepPictures.cpp
    engine/StepPictures.hpp
    engine/TargetStack.cpp
    engine/TargetStack.hpp
    engine/FieldPicture.cpp
    engine/FieldPicture.hpp
    engine/ImageFile.cpp
    engine/ImageFile.hpp
    engine/ImageTextures.cpp
    engine/ImageTextures.hpp
    engine/TextFont.cpp
    engine/TextFont.hpp
    engine/TextMask.cpp
    engine/TextMask.hpp
    engine/TextPicture.cpp
    engine/TextPicture.hpp
    engine/FieldTerrain.cpp
    engine/FieldTerrain.hpp
    engine/Measurements.cpp
    engine/Measurements.hpp
    engine/VideoRender.cpp
    engine/VideoRender.hpp
    engine/NodeCostMeter.cpp
    engine/NodeCostMeter.hpp
    engine/NodeCosts.cpp
    engine/NodeCosts.hpp
    engine/NodePictures.cpp
    engine/NodePictures.hpp
    engine/ParticleCopies.cpp
    engine/ParticleCopies.hpp
    engine/PictureSources.cpp
    engine/PictureSources.hpp
    engine/RenderPlan.cpp
    engine/MaterialPictures.cpp
    engine/MaterialPictures.hpp
    engine/RenderPlan.hpp)
target_link_libraries(gv_engine PUBLIC gv_common gv_profiler_gl gv_model gv_field gv_isf_gl gv_scene3d_gl SDL2::SDL2 OpenGL::GL libprojectM::projectM
    PRIVATE gv_warnings "-framework Accelerate")
target_compile_definitions(gv_engine PRIVATE GL_SILENCE_DEPRECATION)
target_include_directories(gv_engine SYSTEM PRIVATE "${stb_SOURCE_DIR}")

# The editor's theme: every colour, font and size it draws with, and theme.json's reading and
# writing, which are pure, so tests can try broken themes. And the help box, which every widget and
# node calls and which draws with the theme.
add_library(gv_app_theme STATIC
    app/Help.cpp
    app/Help.hpp
    app/HelpKey.hpp
    app/HelpPlacement.hpp
    app/Theme.cpp
    app/Theme.hpp
    app/ThemeJson.cpp
    app/ThemeJson.hpp)
target_link_libraries(gv_app_theme PUBLIC gv_common imgui PRIVATE gv_warnings nlohmann_json::nlohmann_json)

# The node graph in 3D (#654): places, wires, hands, the view and what displays show. Pure, so tests check it
# without GL. The Graph pane shows it (app/Graph3DPane), and so does tools/node_prototype.
add_library(gv_graphview STATIC
    graphview/Displays.cpp
    graphview/Displays.hpp
    graphview/Dots.cpp
    graphview/Dots.hpp
    graphview/Face.cpp
    graphview/Face.hpp
    graphview/FaceWords.cpp
    graphview/FaceWords.hpp
    graphview/Figures.cpp
    graphview/Figures.hpp
    graphview/Fronts.cpp
    graphview/Fronts.hpp
    graphview/Graph.hpp
    graphview/Ground.cpp
    graphview/Ground.hpp
    graphview/Hands.cpp
    graphview/Hands.hpp
    graphview/HandsGrabbing.cpp
    graphview/HandsPicking.cpp
    graphview/LayOut.cpp
    graphview/LayOut.hpp
    graphview/LayOutRows.cpp
    graphview/Picks.cpp
    graphview/Picks.hpp
    graphview/PicturesSeen.cpp
    graphview/PicturesSeen.hpp
    graphview/PinShapes.cpp
    graphview/PinShapes.hpp
    graphview/Places.cpp
    graphview/Places.hpp
    graphview/Route.cpp
    graphview/Route.hpp
    graphview/WireRoutes.cpp
    graphview/WireRoutes.hpp
    graphview/SceneBlocks.cpp
    graphview/SceneBlocks.hpp
    graphview/Backdrop.hpp
    graphview/BoxInHand.cpp
    graphview/BoxInHand.hpp
    graphview/ScreenPictures.hpp
    graphview/Seen.cpp
    graphview/Seen.hpp
    graphview/Signals.cpp
    graphview/Signals.hpp
    graphview/NodeInHand.cpp
    graphview/NodeInHand.hpp
    graphview/SliderInHand.cpp
    graphview/SliderInHand.hpp
    graphview/Sketch.cpp
    graphview/Sketch.hpp
    graphview/Space.hpp
    graphview/Timing.hpp
    graphview/Trail.cpp
    graphview/Trail.hpp
    graphview/View.cpp
    graphview/View.hpp
    graphview/Wishes.hpp
    graphview/WireInHand.cpp
    graphview/WireInHand.hpp
    graphview/Wiring.cpp
    graphview/Wiring.hpp
    graphview/Words.cpp
    graphview/Words.hpp)
target_include_directories(gv_graphview PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(gv_graphview PUBLIC cxx_std_20)
target_link_libraries(gv_graphview PRIVATE gv_warnings)
# Building it fails if any of it includes OpenGL, Dear ImGui, SDL or the part that draws.
add_custom_command(TARGET gv_graphview POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DCOMPILER=${CMAKE_CXX_COMPILER}"
        "-DSYSROOT=${CMAKE_OSX_SYSROOT}"
        "-DINCLUDES=$<JOIN:$<TARGET_PROPERTY:gv_graphview,INCLUDE_DIRECTORIES>,|>"
        "-DSOURCES=$<JOIN:$<TARGET_PROPERTY:gv_graphview,SOURCES>,|>"
        "-DFORBIDDEN=/OpenGL[.]framework/|/imgui[^/]*[.]h$|/SDL[^/]*[.]h$|graphview/draw/"
        -P "${PROJECT_SOURCE_DIR}/cmake/CheckPureIncludes.cmake"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

# The same, drawn. Dear ImGui only lends its pixel font.
add_library(gv_graphview_gl STATIC
    graphview/draw/BigPixels.cpp
    graphview/draw/BigPixels.hpp
    graphview/draw/Blocks.cpp
    graphview/draw/Blocks.hpp
    graphview/draw/DisplayPainter.cpp
    graphview/draw/DisplayPainter.hpp
    graphview/draw/Drawing.cpp
    graphview/draw/Drawing.hpp
    graphview/draw/FacePen.cpp
    graphview/draw/FacePen.hpp
    graphview/draw/GlStateGuard.cpp
    graphview/draw/GlStateGuard.hpp
    graphview/draw/GraphPainter.cpp
    graphview/draw/GraphPainter.hpp
    graphview/draw/GraphPicture.cpp
    graphview/draw/GraphPicture.hpp
    graphview/draw/Lettering.cpp
    graphview/draw/Lettering.hpp
    graphview/draw/Lines.cpp
    graphview/draw/Lines.hpp
    graphview/draw/NodeBlock.cpp
    graphview/draw/NodeBlock.hpp
    graphview/draw/NodeText.cpp
    graphview/draw/NodeText.hpp
    graphview/draw/Owned.hpp
    graphview/draw/Paper.cpp
    graphview/draw/Paper.hpp
    graphview/draw/PixelFont.cpp
    graphview/draw/PixelFont.hpp
    graphview/draw/Program.cpp
    graphview/draw/Program.hpp
    graphview/draw/Screens.cpp
    graphview/draw/Screens.hpp
    graphview/draw/Signs.cpp
    graphview/draw/Signs.hpp
    graphview/draw/Solids.cpp
    graphview/draw/Solids.hpp)
target_compile_definitions(gv_graphview_gl PRIVATE GL_SILENCE_DEPRECATION)
target_link_libraries(gv_graphview_gl PUBLIC gv_common gv_graphview OpenGL::GL PRIVATE gv_warnings imgui)

# The canvas's node types (and the widgets they draw with): a library of their own, so tests/nodes can draw
# them headless, with a fake NodeContext.
add_library(gv_app_nodes STATIC
    app/AddMenuPopup.cpp
    app/AddMenuPopup.hpp
    app/BlockRows.cpp
    app/BlockRows.hpp
    app/BlockContext.cpp
    app/BlockContext.hpp
    app/Graph3DBar.cpp
    app/Graph3DBar.hpp
    app/Graph3DMenus.cpp
    app/Graph3DMenus.hpp
    app/NodeMenu.cpp
    app/NodeMenu.hpp
    app/Graph3DControls.cpp
    app/Graph3DControls.hpp
    app/PaperLook.cpp
    app/PaperLook.hpp
    app/OffScreen.hpp
    app/SignalPlot.cpp
    app/SignalPlot.hpp
    app/CanvasNodeSize.cpp
    app/CanvasNodeSize.hpp
    app/Graph3DArrange.cpp
    app/Graph3DArrange.hpp
    app/Graph3DBarPlace.cpp
    app/Graph3DBarPlace.hpp
    app/Graph3DAdding.cpp
    app/Graph3DAdding.hpp
    app/Deleting.cpp
    app/Deleting.hpp
    app/SelectionEdits.cpp
    app/SelectionEdits.hpp
    app/Graph3DSelection.cpp
    app/Graph3DSelection.hpp
    app/Graph3DDropping.cpp
    app/Graph3DDropping.hpp
    app/Graph3DEdits.cpp
    app/Graph3DEdits.hpp
    app/Graph3DInput.cpp
    app/Graph3DInput.hpp
    app/Graph3DPane.cpp
    app/Graph3DPane.hpp
    app/SpaceKey.cpp
    app/SpaceKey.hpp
    app/Graph3DTyping.cpp
    app/Graph3DTyping.hpp
    app/Graph3DWireDrops.cpp
    app/Graph3DWireDrops.hpp
    app/Graph3DWires.cpp
    app/Graph3DWires.hpp
    app/LevelContext.hpp
    app/LevelEditor.cpp
    app/LevelEditor.hpp
    app/ReadSceneBlocks.cpp
    app/ReadSceneBlocks.hpp
    app/MediaDrops.cpp
    app/MediaDrops.hpp
    app/NodeMoves.cpp
    app/NodeMoves.hpp
    app/WireEdits.cpp
    app/WireEdits.hpp
    app/WireInWords.cpp
    app/WireInWords.hpp
    app/Widgets.cpp
    app/Widgets.hpp
    app/PictureEditor.cpp
    app/PictureEditor.hpp
    app/PictureEditorDrawing.cpp
    app/PictureHandles.cpp
    app/PictureHandles.hpp
    app/nodes/NodeUi.cpp
    app/nodes/NumberNow.cpp
    app/nodes/NodeUi.hpp
    app/nodes/SliderText.hpp
    app/nodes/ValueSlider.cpp
    app/nodes/ValueSlider.hpp
    app/nodes/NodePicture.cpp
    app/nodes/AddMenu.cpp
    app/nodes/AddMenu.hpp
    app/nodes/VideoSourceNode.cpp
    app/nodes/ContrastNode.cpp
    app/nodes/SaturationNode.cpp
    app/nodes/LumaGateNode.cpp
    app/nodes/OpacityNode.cpp
    app/nodes/LfoNode.cpp
    app/nodes/AudioInNode.cpp
    app/nodes/EnvelopeNode.cpp
    app/nodes/BandNode.cpp
    app/nodes/MathNode.cpp
    app/nodes/ThresholdNode.cpp
    app/nodes/SmoothNode.cpp
    app/nodes/SpeedNode.cpp
    app/nodes/LogicNode.cpp
    app/nodes/BoxNode.cpp
    app/nodes/SphereNode.cpp
    app/nodes/PlaneNode.cpp
    app/nodes/TorusNode.cpp
    app/nodes/TransformNode.cpp
    app/nodes/JoinObjectsNode.cpp
    app/nodes/MaterialNode.cpp
    app/nodes/LightNode.cpp
    app/nodes/CameraNode.cpp
    app/nodes/SettingFolds.cpp
    app/nodes/ParticlesNode.cpp
    app/nodes/PositionNode.cpp
    app/nodes/ConstantNode.cpp
    app/nodes/FieldMathNode.cpp
    app/nodes/NoiseNode.cpp
    app/nodes/DrawFieldNode.cpp
    app/nodes/OctavesNode.cpp
    app/nodes/FieldSpaceNode.cpp
    app/nodes/CellsNode.cpp
    app/nodes/FieldDistanceNode.cpp
    app/nodes/ExpressionNode.cpp
    app/nodes/GroupNode.cpp
    app/nodes/ImageNode.cpp
    app/nodes/BeatNode.cpp
    app/nodes/InvertNode.cpp
    app/nodes/ColourKeyNode.cpp
    app/nodes/BlendNode.cpp
    app/nodes/TextNode.cpp
    app/nodes/PlacePictureNode.cpp
    app/nodes/RaymarchNode.cpp
    app/nodes/FieldShapeNode.cpp
    app/nodes/FieldGroundNode.cpp
    app/nodes/MilkdropPresetNode.cpp
    app/nodes/SwitcherNode.cpp
    app/nodes/ChoiceRow.cpp
    app/nodes/ChoiceRow.hpp
    app/nodes/ColourPicker.cpp
    app/nodes/ColourPicker.hpp
    app/nodes/ColourRow.cpp
    app/nodes/ColourRow.hpp
    app/nodes/ColoursAtHand.cpp
    app/nodes/ColoursAtHand.hpp
    app/nodes/ViewportNode.cpp
    app/nodes/IsfShaderNode.cpp)
target_link_libraries(gv_app_nodes PUBLIC gv_common gv_model gv_graphview gv_library
                      gv_app_theme imgui
                      PRIVATE gv_scene3d gv_thumbnails gv_warnings
                      imgui_node_editor) # for its zooming canvas

# The user's settings, including which editor areas are collapsed, and the command line: pure, so
# tests can round-trip and parse them.
add_library(gv_app_settings STATIC
    app/AppOptions.cpp
    app/AppOptions.hpp
    app/OutputControl.cpp
    app/OutputControl.hpp
    app/PaneLayout.cpp
    app/PaneLayout.hpp
    app/Settings.cpp
    app/Settings.hpp)
target_link_libraries(gv_app_settings PUBLIC gv_common nlohmann_json::nlohmann_json PRIVATE gv_warnings)

add_executable(zebra
    app/main.cpp
    app/App.cpp
    app/App.hpp
    app/AppDocument.cpp
    app/AppEngine.cpp
    app/AppFrame.cpp
    app/AppLatency.cpp
    app/AppLibrary.cpp
    app/AppMenus.cpp
    app/AppRender.cpp
    app/AppLivePreview.cpp
    app/AppWebExport.cpp
    app/LivePreviewSession.cpp
    app/LivePreviewSession.hpp
    app/AppSmoke.cpp
    app/AppTheme.cpp
    app/AppTrace.cpp
    app/AppSmokeCanvas.cpp
    app/AppSmokeEdits.cpp
    app/Shell.cpp
    app/Shell.hpp
    app/MessageLog.hpp
    app/NewLiveScene.hpp
    app/ShellPanels.hpp
    app/FontFiles.hpp
    app/ShellTheme.cpp
    app/ShellScenes.cpp
    app/ShellSceneRows.cpp
    app/ShellSceneDrops.cpp
    app/ShellSceneProperties.cpp
    app/ShellSetup.cpp
    app/ShellOutput.cpp
    app/ShellLibrary.cpp
    app/ShellLibraryGrid.cpp
    app/ShellNodes.cpp
    app/ShellNodeSettings.cpp
    app/ShellStatus.cpp
    app/TimelineCues.cpp
    app/TimelinePane.cpp
    app/TimelinePane.hpp
    app/TimelineView.hpp
    app/CanvasPresets.hpp
    app/CanvasHelp.cpp
    app/CanvasHelp.hpp
    app/CanvasNodeContext.cpp
    app/CanvasNodeContext.hpp
    app/AppGraphArtist.cpp
    app/AppGraphArtist.hpp
    app/GraphEditor.cpp
    app/GraphEditor3D.cpp
    app/GraphEditor.hpp
    app/GraphEditorActions.cpp
    app/GraphEditorCreate.cpp
    app/GraphEditorGroups.cpp
    app/GraphEditorHelp.cpp
    app/GraphEditorInsert.cpp
    app/WireDrop.hpp
    app/GraphEditorLook.hpp
    app/GraphEditorNodes.cpp
    app/GraphEditorPicture.cpp
    app/GraphEditorPopups.cpp
    app/GraphEditorCosts.cpp
    app/GraphEditorView.cpp
    app/GraphEditorSettings.cpp
    app/PaneNodeContext.cpp
    app/PaneNodeContext.hpp
    app/SettingsHint.hpp
    app/GraphEditorPreviews.cpp
    app/ChainPreviews.cpp
    app/ChainPreviews.hpp
    app/Graph3DBackdrop.cpp
    app/Graph3DPreviews.cpp
    app/Graph3DPreviews.hpp
    app/NodePreviews.cpp
    app/ObjectPreviews.cpp
    app/ParticleDots.cpp
    app/ObjectPreviews.hpp
    app/ParticleDots.hpp
    app/PreviewFrame.hpp
    app/NodePreviews.hpp
    app/SignalPreviews.cpp
    app/SignalPreviews.hpp
    app/NodeCostBadge.hpp
    app/GraphEditorWires.cpp
    app/CleanViewKey.hpp
    app/StuckKeys.hpp
    app/CanvasZoom.hpp
    app/WireRoute.hpp
    app/EditorView.hpp
    app/MiniMap.hpp
    app/MiniMapWidget.hpp
    app/VideoManager.cpp
    app/VideoManager.hpp
    app/VideoPace.hpp
    app/RenderChoices.hpp
    app/RenderDialog.cpp
    app/RenderDialog.hpp
    app/RenderPresets.hpp
    app/VideoRenderJob.cpp
    app/WebFallbackRender.cpp
    app/WebFallbackRender.hpp
    app/VideoRenderJob.hpp
    app/FramePacer.hpp
    app/RefreshMisses.hpp
    app/WindowSwap.cpp
    app/WindowSwap.hpp
    app/AppOutput.cpp
    app/LiveOutput.cpp
    app/LiveOutput.hpp
    app/OutputPresenter.cpp
    app/OutputPresenter.hpp
    app/macos/OutputWindow.mm
    app/macos/OutputWindow.hpp
    app/macos/DisplayRefresh.mm
    app/macos/DisplayRefresh.hpp
    app/macos/Displays.mm
    app/macos/Displays.hpp
    app/macos/FileDialog.mm
    app/macos/FileDialog.hpp
    app/macos/Menu.mm
    app/macos/Menu.hpp
    app/macos/Window.mm
    app/macos/Window.hpp)
target_link_libraries(zebra PRIVATE
    gv_warnings
    gv_common
    gv_profiler_gl
    gv_model
    gv_io
    gv_engine
    gv_library
    gv_thumbnails
    gv_graphview_gl
    gv_app_nodes
    gv_app_settings
    imgui_node_editor # and imgui
    nlohmann_json::nlohmann_json
    SDL2::SDL2
    OpenGL::GL
    "-framework AppKit"
    "-framework CoreVideo"
    "-framework UniformTypeIdentifiers")
target_compile_definitions(zebra PRIVATE GL_SILENCE_DEPRECATION)
# The bundled font and its licence, next to the binary, where paths::ResourcesDir() looks.
# scripts/make-app.sh puts the same fonts/, shaders/ and web/ in Zebra.app's Contents/Resources.
foreach(font_file FiraMono-Regular.ttf OFL.txt)
    configure_file("${PROJECT_SOURCE_DIR}/assets/fonts/${font_file}"
        "${CMAKE_CURRENT_BINARY_DIR}/fonts/${font_file}" COPYONLY)
endforeach()
# The ISF shaders shipped with the app, copied to shaders/ next to the binary, where
# paths::BuiltInShadersDir() looks; the library lists them as a read-only folder.
file(GLOB builtin_shaders CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/shaders/*.fs")
foreach(shader_file ${builtin_shaders})
    get_filename_component(shader_name "${shader_file}" NAME)
    configure_file("${shader_file}" "${CMAKE_CURRENT_BINARY_DIR}/shaders/${shader_name}" COPYONLY)
endforeach()
# The web player and the preset converter Export Scene for Web runs, bundled from web/ into web/
# next to the binary, where paths::ResourcesDir() looks. Needs Node.js to
# build; without it the export says it has no player.
find_program(GV_NODE node)
find_program(GV_NPM npm)
set(GV_WEB_SOURCE_DIR "${PROJECT_SOURCE_DIR}/web")
set(GV_WEB_BUNDLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/web" PARENT_SCOPE)
set(web_bundles "${CMAKE_CURRENT_BINARY_DIR}/web/zebra-player.js"
    "${CMAKE_CURRENT_BINARY_DIR}/web/zebra-converter.js")
if(GV_NODE AND GV_NPM)
    get_filename_component(node_dir "${GV_NODE}" DIRECTORY)
    set(web_packages "${GV_WEB_SOURCE_DIR}/node_modules/.package-lock.json")
    file(GLOB_RECURSE web_sources CONFIGURE_DEPENDS
        "${GV_WEB_SOURCE_DIR}/src/*.ts" "${GV_WEB_SOURCE_DIR}/scripts/*.mjs")
    # npm is a Node script: it needs node on the PATH, which a build started from an app may lack.
    add_custom_command(OUTPUT "${web_packages}"
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${node_dir}:$ENV{PATH}"
            "${GV_NPM}" ci --no-audit --no-fund --loglevel=error
        WORKING_DIRECTORY "${GV_WEB_SOURCE_DIR}"
        DEPENDS "${GV_WEB_SOURCE_DIR}/package-lock.json"
        COMMENT "Installing the web player's packages")
    add_custom_command(OUTPUT ${web_bundles}
        COMMAND "${GV_NODE}" scripts/app-files.mjs "${CMAKE_CURRENT_BINARY_DIR}/web"
        WORKING_DIRECTORY "${GV_WEB_SOURCE_DIR}"
        DEPENDS ${web_sources} "${web_packages}"
        COMMENT "Bundling the web player and its preset converter")
    add_custom_target(zebra_web ALL DEPENDS ${web_bundles})
    add_dependencies(zebra zebra_web)
else()
    message(WARNING "Node.js not found: Export Scene for Web won't include the web player.")
endif()
# Syphon.framework's install name is @rpath-relative.
set_target_properties(zebra PROPERTIES BUILD_RPATH "${SYPHON_FRAMEWORK_DIR}")

# Objective-C++ sources use ARC.
set_source_files_properties(io/macos/CoreMidiInput.mm app/macos/FileDialog.mm app/macos/Menu.mm app/macos/Window.mm
    app/macos/DisplayRefresh.mm app/macos/Displays.mm app/macos/OutputWindow.mm
    io/macos/FileVideoSource.mm io/macos/SteppedVideoSource.mm io/macos/VideoFrameReader.mm io/macos/SyphonVideoSource.mm io/macos/VideoFrames.mm io/macos/VideoWriter.mm io/macos/WebPresetConverter.mm
    PROPERTIES COMPILE_OPTIONS "-fobjc-arc")

endif() # GV_BUILD_DRAWING
