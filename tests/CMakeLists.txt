# One test file per node type (tests/nodes/test_<type>.cpp); test_node_types.cpp checks every type has one.
set(GV_NODE_TESTS
    nodes/test_video_source.cpp
    nodes/test_contrast.cpp
    nodes/test_saturation.cpp
    nodes/test_luma_gate.cpp
    nodes/test_opacity.cpp
    nodes/test_milkdrop_preset.cpp
    nodes/test_milkdrop_preset_favourites.cpp
    nodes/test_switcher.cpp
    nodes/test_viewport.cpp
    nodes/test_isf_shader.cpp
    nodes/test_lfo.cpp
    nodes/test_audio_in.cpp
    nodes/test_envelope.cpp
    nodes/test_band.cpp
    nodes/test_math.cpp
    nodes/test_threshold.cpp
    nodes/test_smooth.cpp
    nodes/test_speed.cpp
    nodes/test_logic.cpp
    nodes/test_box.cpp
    nodes/test_sphere.cpp
    nodes/test_plane.cpp
    nodes/test_torus.cpp
    nodes/test_transform.cpp
    nodes/test_join_objects.cpp
    nodes/test_material.cpp
    nodes/test_light.cpp
    nodes/test_camera.cpp
    nodes/test_particles.cpp
    nodes/test_position.cpp
    nodes/test_constant.cpp
    nodes/test_field_math.cpp
    nodes/test_noise.cpp
    nodes/test_draw_field.cpp
    nodes/test_octaves.cpp
    nodes/test_raymarch.cpp
    nodes/test_field_space.cpp
    nodes/test_cells.cpp
    nodes/test_field_distance.cpp
    nodes/test_expression.cpp
    nodes/test_group.cpp
    nodes/test_image.cpp

    nodes/test_beat.cpp
    nodes/test_invert.cpp
    nodes/test_colour_key.cpp
    nodes/test_field_shape.cpp
    nodes/test_field_ground.cpp
    nodes/test_blend.cpp
    nodes/test_text.cpp
    nodes/test_place_picture.cpp)

include(Catch) # catch_discover_tests, for the test programs below.

# The pure common-library tests, built and run on every system (no drawing). P1.4 moved them out of
# gv_tests so tests/common runs on Windows and Linux too.
add_executable(gv_pure_tests
    common/test_log.cpp
    common/test_ring_buffer.cpp
    common/test_file_status.cpp
    common/test_fit_rect.cpp
    common/test_thumbnail_visible.cpp
    common/test_folder_migration.cpp
    common/test_paths.cpp
    common/test_profiler.cpp
    common/test_trace_export.cpp
    common/test_metrics.cpp
    common/test_latency_ledger.cpp
    common/test_portable.cpp)
target_include_directories(gv_pure_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gv_pure_tests PRIVATE gv_warnings gv_common Catch2::Catch2WithMain nlohmann_json::nlohmann_json)
# The app executable's name, when the app is built (the Mac); the test checks it only when it exists.
if(TARGET zebra)
    target_compile_definitions(gv_pure_tests PRIVATE GV_APP_EXECUTABLE="$<TARGET_FILE_NAME:zebra>")
endif()
catch_discover_tests(gv_pure_tests)

if(GV_BUILD_DRAWING)

add_executable(gv_tests
    model/test_performance_json.cpp
    model/test_builtin_shader_path.cpp
    model/test_example_shows.cpp
    model/test_format_migrations.cpp
    model/test_document.cpp
    model/test_graph.cpp
    model/test_picture_drag.cpp
    model/test_picture_placement.cpp
    model/test_pictures_on_frame.cpp
    model/test_group_edits.cpp
    model/test_node_outputs.cpp
    model/TwoOutputDef.hpp
    model/test_colour.cpp
    model/test_edit_kind.cpp
    model/test_modulation.cpp
    model/test_arrange.cpp
    model/test_wire_insert.cpp
    model/test_node_list.cpp
    model/test_timeline.cpp
    model/test_web_export.cpp
    model/test_live_preview.cpp
    model/test_missing_files.cpp
    model/ClassicView.cpp
    model/ClassicView.hpp
    io/test_midi_decode.cpp
    io/test_audio_file.cpp
    io/test_audio_input.cpp
    io/test_test_beat.cpp
    io/test_video_playhead.cpp
    io/test_http_request.cpp
    io/test_live_preset_cache.cpp
    io/test_live_preview_server.cpp
    io/test_web_preset_converter.cpp
    io/test_web_image_writer.cpp
    app/test_canvas_zoom.cpp
    app/test_minimap.cpp
    app/test_messages.cpp
    app/test_pane_layout.cpp
    app/test_pane_docking.cpp
    app/test_canvas_picture.cpp
    app/test_wire_route.cpp
    app/test_wire_drop.cpp
    app/test_picture_editor.cpp
    app/test_picture_handles.cpp
    app/test_settings_hint.cpp
    app/test_pin_pill.cpp
    app/test_add_menu.cpp
    app/test_scene_blocks.cpp
    app/test_graph3d_adding.cpp
    app/test_graph3d_arrange.cpp
    app/test_graph3d_collapsing.cpp
    app/test_graph3d_colours.cpp
    app/test_graph3d_deleting.cpp
    app/test_graph3d_dropping.cpp
    app/test_graph3d_folding.cpp
    app/test_graph3d_hiding_sliders.cpp
    app/test_graph3d_rest.cpp
    app/test_graph3d_pane.cpp
    app/test_graph3d_menus.cpp
    app/test_graph3d_moves.cpp
    app/test_graph3d_previews.cpp
    app/test_graph3d_controls.cpp
    app/test_graph3d_selection.cpp
    app/test_graph3d_bar.cpp
    app/test_graph3d_grabbing.cpp
    app/test_graph3d_several.cpp
    app/test_graph3d_sliders.cpp
    app/test_graph3d_wire_drops.cpp
    app/test_graph3d_wires.cpp
    app/test_wire_edits.cpp
    app/test_canvas_presets.cpp
    app/test_duplicate_key.cpp
    app/test_timeline_view.cpp
    app/test_render_choices.cpp
    app/test_render_presets.cpp
    app/test_frame_pacer.cpp
    app/test_output_control.cpp
    app/test_tick_timing.cpp
    app/test_refresh_misses.cpp
    app/test_app_options.cpp
    app/test_live_preview_session.cpp
    app/test_node_cost_badge.cpp
    app/test_theme.cpp
    app/test_help.cpp
    app/test_value_slider.cpp
    app/test_stuck_keys.cpp
    app/test_chain_previews.cpp
    app/test_object_previews.cpp
    app/test_video_pace.cpp
    engine/test_scene_pool.cpp
    engine/test_switcher_clock.cpp
    engine/test_file_watcher.cpp
    engine/test_beat_hit.cpp
    engine/test_envelope_follower.cpp
    engine/test_beat_tracker.cpp
    engine/test_beat_pulse.cpp
    engine/test_lfo_beat_counter.cpp
    engine/test_band_filter.cpp
    engine/test_scene_audio.cpp
    engine/test_timeline_playback.cpp
    engine/test_render_plan.cpp
    engine/test_image_file.cpp
    engine/test_text_mask.cpp
    engine/test_node_costs.cpp
    engine/test_render_program.cpp
    engine/test_isf_image_branches.cpp
    engine/test_picture_sources.cpp
    engine/test_measurements.cpp
    engine/test_engine_clock.cpp
    engine/test_preset_clock.cpp
    engine/test_camera_plan.cpp
    engine/test_material_plan.cpp
    engine/test_modulation_uniforms.cpp
    engine/test_video_render.cpp
    library/test_library.cpp
    library/test_media_library.cpp
    library/test_library_pane.cpp
    library/test_builtin_shaders.cpp
    thumbnails/test_slot_plan.cpp
    thumbnails/test_tiles.cpp
    thumbnails/test_node_previews.cpp
    thumbnails/test_object_previews.cpp
    thumbnails/test_signal_history.cpp
    nodes/test_colour_picker.cpp
    nodes/test_colour_rows.cpp
    nodes/test_node_colours.cpp
    nodes/test_node_help.cpp
    nodes/test_node_types.cpp
    isf/test_isf_header.cpp
    isf/test_isf_size.cpp
    scene3d/test_scene3d.cpp
    scene3d/test_geometry.cpp
    scene3d/test_flight.cpp
    scene3d/test_aim.cpp
    scene3d/test_object_middle.cpp
    scene3d/test_ride.cpp
    scene3d/test_field_surfaces.cpp
    scene3d/test_meshes.cpp
    scene3d/test_framing.cpp
    scene3d/test_transforms.cpp
    scene3d/test_particle_ledger.cpp
    scene3d/test_emit_surface.cpp
    scene3d/test_materials.cpp
    tools/test_image_stats.cpp
    field/test_field_compiler.cpp
    field/test_field_maths.cpp
    field/test_field_noise.cpp
    field/test_field_space.cpp
    field/test_field_cells.cpp
    field/test_field_distance.cpp
    field/test_field_expression.cpp
    graphview/test_graphview_colours.cpp
    graphview/test_graphview_displays.cpp
    graphview/test_graphview_face.cpp
    graphview/test_graphview_font.cpp
    graphview/test_graphview_fronts.cpp
    graphview/test_graphview_ground.cpp
    graphview/test_graphview_grabbing.cpp
    graphview/test_graphview_hands.cpp
    graphview/test_graphview_layout.cpp
    graphview/test_graphview_picking.cpp
    graphview/test_graphview_pin_shapes.cpp
    graphview/test_graphview_pictures.cpp
    graphview/test_graphview_renew.cpp
    graphview/test_graphview_rest.cpp
    graphview/test_graphview_route.cpp
    graphview/test_graphview_wiring.cpp
    tools/test_perf_report.cpp
    "${PROJECT_SOURCE_DIR}/src/app/LivePreviewSession.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ChainPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/NodePreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ObjectPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ParticleDots.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/Graph3DBackdrop.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/Graph3DPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/SignalPreviews.cpp" # the canvas graphs' recording, tested without ImGui
    ${GV_NODE_TESTS})
target_include_directories(gv_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# stb_image_write, to make test pictures.
target_include_directories(gv_tests SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(gv_tests PRIVATE gv_warnings gv_common gv_model gv_io gv_engine gv_thumbnails gv_library gv_app_nodes gv_app_settings gv_scene3d gv_field gv_image_stats gv_graphview_gl gv_node_prototype_demo gv_perf_report imgui_node_editor Catch2::Catch2WithMain nlohmann_json::nlohmann_json)
list(JOIN GV_NODE_TESTS "," GV_NODE_TEST_LIST)
target_compile_definitions(gv_tests PRIVATE
    GV_NODE_TEST_FILES="${GV_NODE_TEST_LIST}"
    GV_APP_EXECUTABLE="$<TARGET_FILE_NAME:zebra>")
if(TARGET zebra_web)
    add_dependencies(gv_tests zebra_web)
endif()

# The app's font, next to the tests as it is next to the app (paths::BundledFont).
configure_file("${PROJECT_SOURCE_DIR}/assets/fonts/FiraMono-Regular.ttf"
    "${CMAKE_CURRENT_BINARY_DIR}/fonts/FiraMono-Regular.ttf" COPYONLY)

catch_discover_tests(gv_tests)

# GPU tests (N2.6): need a GL 4.1 context from a hidden window; each test skips itself if there's none.
add_executable(gv_gl_tests gl/test_video_chain.cpp gl/test_effect_nodes.cpp gl/test_node_pictures.cpp gl/test_isf_program.cpp gl/test_video_steps.cpp gl/test_isf_buffers.cpp
    gl/test_example_shaders.cpp gl/test_preset_chain.cpp gl/test_lane_jobs.cpp gl/test_portrait_canvas.cpp gl/test_video_fit.cpp
    gl/test_shader_preview.cpp gl/test_preset_frame_time.cpp gl/test_camera_draw.cpp gl/test_camera_fields.cpp gl/test_field_shadows.cpp gl/test_material_draw.cpp gl/test_material_pictures.cpp gl/test_particle_motion.cpp gl/test_particle_push.cpp gl/test_particle_draw.cpp gl/test_field_glsl.cpp
    gl/test_video_render.cpp gl/Mp4Info.mm gl/Mp4Info.hpp gl/test_draw_field_picture.cpp
    gl/test_raymarch_terrain.cpp gl/test_frame_exact_video.cpp gl/test_gpu_timer.cpp gl/test_gl_objects.cpp gl/test_field_preview.cpp gl/test_node_costs_gl.cpp
    gl/test_image_node.cpp gl/test_isf_image_inputs.cpp gl/test_blend_gl.cpp gl/test_picture_mixer.cpp
    gl/test_switcher_fade.cpp gl/test_several_videos.cpp gl/test_missing_files.cpp gl/test_video_manager.cpp gl/ColourVideos.hpp gl/test_text_node.cpp gl/test_place_picture_gl.cpp
    gl/test_finished_frames.cpp
    gl/test_graph_drawing.cpp
    gl/test_graph_painter.cpp
    gl/test_graph3d_on_picture_gl.cpp
    gl/test_graph3d_frame_gl.cpp
    gl/test_graph3d_pane_gl.cpp
    gl/test_graph3d_previews_gl.cpp
    gl/test_object_previews_gl.cpp
    gl/test_particle_previews_gl.cpp
    gl/test_builtin_shaders_gl.cpp
    "${PROJECT_SOURCE_DIR}/src/app/AppGraphArtist.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ChainPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/NodePreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ObjectPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/ParticleDots.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/Graph3DPreviews.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/VideoManager.cpp") # the app's video rules, played on a render's clock
set_source_files_properties(gl/Mp4Info.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
target_include_directories(gv_gl_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gv_gl_tests PRIVATE gv_warnings gv_engine gv_io gv_thumbnails gv_field gv_graphview_gl
    gv_app_nodes gv_node_prototype_demo Catch2::Catch2WithMain
    "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework Foundation")
target_compile_definitions(gv_gl_tests PRIVATE GL_SILENCE_DEPRECATION)
catch_discover_tests(gv_gl_tests PROPERTIES LABELS gl)

# ISF shaders (D1): the parser in gv_tests, the GL program in gv_gl_tests, both reading tests/fixtures/isf.
target_link_libraries(gv_tests PRIVATE gv_isf)
target_link_libraries(gv_gl_tests PRIVATE gv_isf_gl)

# The folders the tests read (GV_TEST_FIXTURES_DIR and the like). Their full paths differ in each
# worktree, so only TestDirs.cpp holds them and every other test file can come from the cache.
configure_file(TestDirs.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/TestDirs.cpp" @ONLY)
foreach(test_target gv_tests gv_gl_tests)
    target_sources(${test_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/TestDirs.cpp")
    target_compile_options(${test_target} PRIVATE
        "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/TestDirs.hpp")
endforeach()

# Metrics (K2): a short smoke run writes a metrics file that perf_report summarises.
add_test(NAME perf_metrics_smoke
    COMMAND "${CMAKE_COMMAND}" -DZEBRA=$<TARGET_FILE:zebra> -DREPORT=$<TARGET_FILE:gv_perf_report_tool>
            -DSHOW=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/govtech-nov-6th.json
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/perf_metrics_smoke
            -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke/perf_metrics_smoke.cmake")
set_tests_properties(perf_metrics_smoke PROPERTIES LABELS smoke TIMEOUT 120 RESOURCE_LOCK zebra_app)

# The output window opens hidden, closes when its display is unplugged and comes back with it.
add_test(NAME output_window_smoke
    COMMAND "${CMAKE_COMMAND}" -DZEBRA=$<TARGET_FILE:zebra>
            -DSHOW=${PROJECT_SOURCE_DIR}/examples/shapes/shapes.json
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/output_window_smoke
            -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke/output_window_smoke.cmake")
set_tests_properties(output_window_smoke PROPERTIES LABELS smoke TIMEOUT 120 RESOURCE_LOCK zebra_app)

# Memory soak (#408): presets cut every second for 100 s; fails when memory rises faster than
# MAX_MB_PER_MINUTE after warm-up or projectM's programs keep growing.
add_test(NAME memory_soak_smoke
    COMMAND "${CMAKE_COMMAND}" -DZEBRA=$<TARGET_FILE:zebra> -DREPORT=$<TARGET_FILE:gv_perf_report_tool>
            -DPRESETS=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/presets
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/memory_soak_smoke -DMAX_MB_PER_MINUTE=8
            -P "${CMAKE_CURRENT_SOURCE_DIR}/smoke/memory_soak_smoke.cmake")
set_tests_properties(memory_soak_smoke PROPERTIES LABELS "smoke;soak" TIMEOUT 200 RESOURCE_LOCK zebra_app)

# scripts/make-app.sh, on a tiny app of its own.
add_test(NAME make_app_script
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_make_app.sh"
            "${PROJECT_SOURCE_DIR}/scripts/make-app.sh")
set_tests_properties(make_app_script PROPERTIES LABELS scripts TIMEOUT 60)

# Big pixels are for nodes: the picture behind and the previews are never touched by them. Skipped where
# there's no OpenGL.
add_test(NAME "Node prototype: pictures are as they are without big pixels"
    COMMAND gv_node_prototype --check-pictures)
set_tests_properties("Node prototype: pictures are as they are without big pixels"
    PROPERTIES LABELS gl SKIP_RETURN_CODE 77 TIMEOUT 60)

# A real scene drawn by the 3D graph: every shader and every kind of block, on an example.
add_test(NAME "Node prototype: draws an example show"
    COMMAND gv_node_prototype --show "${PROJECT_SOURCE_DIR}/examples/shapes/shapes.json"
            --snapshot "${CMAKE_CURRENT_BINARY_DIR}/shapes-in-3d.png")
set_tests_properties("Node prototype: draws an example show"
    PROPERTIES LABELS gl SKIP_RETURN_CODE 77 TIMEOUT 60)

# scripts/check.sh's number of jobs, with a stand-in for cmake.
add_test(NAME check_script_jobs
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_check.sh"
            "${PROJECT_SOURCE_DIR}/scripts/check.sh")
set_tests_properties(check_script_jobs PROPERTIES LABELS scripts TIMEOUT 60)

endif() # GV_BUILD_DRAWING
