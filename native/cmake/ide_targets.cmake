# IDE presentation only. Production ownership and link dependencies stay in the
# target declarations; static/object libraries are not test executables.
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER "90 CMake")
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT recvx_native)

function(recvx_ide_group folder)
  foreach(target IN LISTS ARGN)
    set_target_properties(${target} PROPERTIES FOLDER "${folder}")
  endforeach()
endfunction()

recvx_ide_group("00 Main"
  recvx_native)

recvx_ide_group("10 Gameplay"
  recvx_actor_graph_room
  recvx_door_request
  recvx_effect_resource
  recvx_effect_runtime
  recvx_event_room_motion
  recvx_frame_tail
  recvx_game_camera_gate
  recvx_game_camera_target
  recvx_game_event_skip
  recvx_game_event_timer
  recvx_game_flags
  recvx_game_input_gate
  recvx_game_inventory
  recvx_game_map_busy
  recvx_game_mercenaries
  recvx_inventory_combine
  recvx_inventory_context_use
  recvx_item_tables
  recvx_room_catalog
  recvx_room_directory
  recvx_room_prefetch
  recvx_room_resource
  recvx_title_state
  recvx_typewriter_menu)

recvx_ide_group("20 Host Resources"
  recvx_adxf
  recvx_content
  recvx_dc_extras
  recvx_expand
  recvx_host_archive
  recvx_host_disc
  recvx_memory
  recvx_original_files)

recvx_ide_group("30 Audio"
  recvx_arms_sound_bank
  recvx_audio_output
  recvx_audio_period_service
  recvx_midi_pcm_adapter
  recvx_ps2_midi_cpu
  recvx_ps2_sound_cpu
  recvx_sound_bank
  recvx_stereo_pcm_output
  recvx_title_adx)

recvx_ide_group("40 Input"
  recvx_input
  recvx_ps2_vibration)

recvx_ide_group("50 Presentation"
  recvx_adv_fade
  recvx_background
  recvx_cnk_packet_present
  recvx_cnk_strip
  recvx_door_present
  recvx_exit_prompt
  recvx_quad
  recvx_ps2_title_restart
  recvx_room_effect_present
  recvx_room_object_present
  recvx_title_draw
  recvx_title_present
  recvx_title_render
  recvx_typewriter_present
  recvx_ui_text)

recvx_ide_group("60 Video"
  recvx_movie_pss
  recvx_movie_video)

if(TARGET recvx-native${RECVX_SUFFIX}-release)
  recvx_ide_group("70 Release" recvx-native${RECVX_SUFFIX}-release)
endif()

recvx_ide_group("80 Source Objects"
  recvx_actor_source_generation
  recvx_effect_work_snapshot_generation
  recvx_weather_source_generation
  recvx_adx_original
  recvx_game_pad_original
  recvx_game_sound_original
  recvx_opening_original
  recvx_pad_original
  recvx_system_flow_original
  recvx_title_state_original)
