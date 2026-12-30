# Existing production target closure; validation/research targets are intentionally separate.

# Exact source identity and imported helpers also invalidate generated production inputs.
set(RECVX_SOURCE_INPUT_DEPENDENCIES
  tools/generate/project_paths.py
  tools/generate/source_inputs.py
  deps/manifests/source-inputs.json
  deps/manifests/ps2-source-files.json
  deps/manifests/enhanced-source-files.json
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/camera.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/cut.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/event.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/MdlPut.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/njplus.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/player.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_dummy.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_NaTextureFunction.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_texture.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/pwksub.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/room.c
  deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/sub1.c
  deps/sources/recvx-enhanced-port/decomp/include/ps2/veronica/prog/player.h
  deps/sources/recvx-enhanced-port/decomp/LICENSE)

add_library(recvx_host_archive STATIC native/src/host/archive/afs_table.c)

target_compile_options(recvx_host_archive PRIVATE /W4 /WX /std:c11)

add_library(recvx_quad STATIC native/src/platform/pc/modern/renderer/vulkan_temporal.cpp native/src/platform/pc/modern/renderer/native_temporal.cpp native/src/platform/pc/modern/renderer/backend_device.cpp native/src/platform/pc/modern/renderer/d3d11/quad.cpp native/src/platform/pc/modern/renderer/d3d11/movie_draw.cpp native/src/platform/pc/modern/renderer/d3d11/postprocess_pass.cpp)

target_include_directories(recvx_quad PUBLIC native/include/platform/pc/modern/renderer/d3d11)

target_compile_features(recvx_quad PUBLIC cxx_std_17)

target_compile_options(recvx_quad PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_quad PRIVATE d3d11 d3dcompiler recvx_host_disc)

include(native/cmake/renderer_sdks.cmake)

include(native/cmake/audio_targets.cmake)

# rc.exe does not produce a depfile for embedded ICON data on every generator.
foreach(icon IN ITEMS veronica claire claire_racing chris steve wesker rodrigo alfred alexia alexia_form zombie)
    set_property(SOURCE native/resources/icons/native_icons.rc APPEND PROPERTY
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/native/resources/icons/${icon}.ico")
endforeach()
set_property(SOURCE native/resources/icons/native_icons.rc APPEND PROPERTY
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/native/resources/icons/travel.png")
foreach(jacket IN ITEMS Claire Chris Steve)
    set_property(SOURCE native/resources/icons/native_icons.rc APPEND PROPERTY
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/native/resources/wardrobe/${jacket}.ice")
endforeach()
enable_language(RC)
add_executable(recvx_native native/src/platform/pc/modern/app/main.cpp
    native/resources/icons/native_icons.rc)
target_link_libraries(recvx_native PRIVATE bcrypt)
# LiveSplit v0.13.0 static C API. Never download during configure or build.
set(RECVX_LIVESPLIT "${RECVX_WORKSPACE}/source/sdk/livesplit-core")
if(NOT EXISTS "${RECVX_LIVESPLIT}/livesplit_core.h" OR NOT EXISTS "${RECVX_LIVESPLIT}/livesplit_core.lib")
  message(FATAL_ERROR "Stage the LiveSplit SDK with python source/private/tools/build/prepare_livesplit.py --download")
endif()
file(SHA256 "${RECVX_LIVESPLIT}/livesplit_core.h" RECVX_LS_HEADER)
file(SHA256 "${RECVX_LIVESPLIT}/livesplit_core.lib" RECVX_LS_LIB)
if(NOT RECVX_LS_HEADER STREQUAL "74813a3c93411d8611d64186780a4fbdfe61bcffec2cecb5457636937ba28cd7" OR
   NOT RECVX_LS_LIB STREQUAL "c3a6e47b854e782d0ef01e6d417141e34061fc4ad822b4bc9ab1b43660d26642")
  message(FATAL_ERROR "Unexpected LiveSplit SDK identity")
endif()
target_include_directories(recvx_native SYSTEM PRIVATE "${RECVX_LIVESPLIT}")
target_link_libraries(recvx_native PRIVATE "${RECVX_LIVESPLIT}/livesplit_core.lib"
  userenv ws2_32 advapi32 ntdll gdi32 user32 ole32 shell32 crypt32)
if(RECVX_EXTENSIONS)
  include("${CMAKE_CURRENT_SOURCE_DIR}/native/extensions/targets.cmake")
endif()

target_link_libraries(recvx_native PRIVATE recvx_content recvx_quad user32 imm32)

target_include_directories(recvx_native PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/native/resources/icons")
target_compile_options(recvx_native PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/EHsc>")

target_compile_definitions(recvx_native PRIVATE NOMINMAX UNICODE _UNICODE)

add_library(recvx_game_inventory STATIC native/src/game/inventory_navigation.c)

target_include_directories(recvx_game_inventory PUBLIC native/include)

target_compile_options(recvx_game_inventory PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_camera_target STATIC native/src/game/camera_target.c)

target_include_directories(recvx_game_camera_target PUBLIC native/include)

target_compile_options(recvx_game_camera_target PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_flags STATIC native/src/game/bit_flags.c)

target_include_directories(recvx_game_flags PUBLIC native/include)

target_compile_options(recvx_game_flags PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_input_gate STATIC native/src/game/input_gate.c)

target_include_directories(recvx_game_input_gate PUBLIC native/include)

target_compile_options(recvx_game_input_gate PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_event_timer STATIC native/src/game/event_timer.c)

target_include_directories(recvx_game_event_timer PUBLIC native/include)

target_compile_options(recvx_game_event_timer PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_event_skip STATIC native/src/game/event_skip.c)

target_include_directories(recvx_game_event_skip PUBLIC native/include)

target_compile_options(recvx_game_event_skip PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_map_busy STATIC native/src/game/map_busy.c)

target_include_directories(recvx_game_map_busy PUBLIC native/include)

target_compile_options(recvx_game_map_busy PRIVATE /W4 /WX /std:c11)

add_library(recvx_game_camera_gate STATIC native/src/game/camera_gate.c)

target_include_directories(recvx_game_camera_gate PUBLIC native/include)

target_compile_options(recvx_game_camera_gate PRIVATE /W4 /WX /std:c11)

add_library(recvx_movie_pss STATIC native/src/versions/ps2/content/movie_pss.cpp)

target_include_directories(recvx_movie_pss PUBLIC native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content)

target_compile_features(recvx_movie_pss PUBLIC cxx_std_17)

target_compile_options(recvx_movie_pss PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_movie_pss)

include(native/cmake/movie_ffmpeg.cmake)

add_library(recvx_frame_tail STATIC native/src/versions/ps2/runtime/frame_tail.c)

target_include_directories(recvx_frame_tail PUBLIC native/include/versions/ps2/runtime)

target_compile_options(recvx_frame_tail PRIVATE /W4 /WX /std:c11)

add_library(recvx_ui_text STATIC native/src/platform/pc/modern/app/ui_text.cpp
  native/src/platform/pc/modern/app/ui_art.cpp
  native/src/platform/pc/modern/app/game_text.cpp
  native/src/platform/pc/modern/app/host_overlay.cpp)

target_include_directories(recvx_ui_text PUBLIC native/include)
# The private licensed atlas survives build-tree cleanup. Track installation
# and removal at configure time as well as updates to the included bytes.
file(GLOB RECVX_PROMPT_ATLAS CONFIGURE_DEPENDS "${RECVX_WORKSPACE}/source/sdk/input-prompts/input_prompts.inc")
if(RECVX_PROMPT_ATLAS)
  target_include_directories(recvx_ui_text PRIVATE "${RECVX_WORKSPACE}/source/sdk/input-prompts")
  target_compile_definitions(recvx_ui_text PRIVATE RECVX_INPUT_ART)
endif()

target_link_libraries(recvx_ui_text PUBLIC recvx_quad PRIVATE recvx_host_disc gdi32 user32 usp10 dwrite d2d1 windowscodecs ole32)

target_compile_features(recvx_ui_text PUBLIC cxx_std_17)

target_compile_options(recvx_ui_text PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_ui_text)

set(RECVX_PAD_SOURCE "${RECVX_WORKSPACE}/source/build/generated/pad_source.c")

set(RECVX_PAD_TYPES "${RECVX_WORKSPACE}/source/build/generated/pad_types.h")

add_custom_command(OUTPUT "${RECVX_PAD_SOURCE}" "${RECVX_PAD_TYPES}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_pad_source.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/padman.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_sg_pad.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/padman.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/ps2_sg_pad.h
  VERBATIM)

add_library(recvx_pad_original OBJECT "${RECVX_PAD_SOURCE}")

target_include_directories(recvx_pad_original PRIVATE native/include/versions/ps2/input "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_pad_original PRIVATE /W4 /std:c11)

add_library(recvx_input STATIC native/src/versions/ps2/input/pad.c native/src/platform/pc/modern/input/input.cpp native/src/platform/pc/modern/input/keyboard.cpp
    $<TARGET_OBJECTS:recvx_pad_original>)

add_dependencies(recvx_input recvx_pad_original)

target_sources(recvx_input PRIVATE native/src/platform/pc/modern/input/vibration.cpp
    native/src/platform/pc/modern/input/controller.cpp
    native/src/platform/pc/modern/app/host_console.cpp)

target_include_directories(recvx_input PUBLIC native/include/versions/ps2/input native/include/platform/pc/modern/input "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_input PRIVATE /W4 /WX "$<$<COMPILE_LANGUAGE:C>:/std:c11>" "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>")

target_compile_features(recvx_input PUBLIC cxx_std_17)


target_link_libraries(recvx_native PRIVATE recvx_input)

target_compile_definitions(recvx_native PRIVATE RECVX_INPUT)

set(RECVX_TITLE_SOURCE "${RECVX_WORKSPACE}/source/build/generated/title_draw.c")

add_custom_command(OUTPUT "${RECVX_TITLE_SOURCE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_title_draw.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_title_draw.py deps/sources/recvx-decomp/src/ps2/veronica/prog/adv.c
  VERBATIM)

add_library(recvx_title_draw STATIC "${RECVX_TITLE_SOURCE}" native/src/versions/ps2/ninja/title_draw.c)

target_include_directories(recvx_title_draw PUBLIC native/include/versions/ps2/ninja)

target_compile_options(recvx_title_draw PRIVATE /W4 /WX /std:c11)

set(RECVX_ADV_FADE "${RECVX_WORKSPACE}/source/build/generated/adv_fade.c")

set(RECVX_ADV_TYPES "${RECVX_WORKSPACE}/source/build/generated/adv_types.h")

add_custom_command(OUTPUT "${RECVX_ADV_FADE}" "${RECVX_ADV_TYPES}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_adv_fade.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_adv_fade.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/adv.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/adv.h
  VERBATIM)

add_library(recvx_adv_fade STATIC "${RECVX_ADV_FADE}")

target_include_directories(recvx_adv_fade PUBLIC native/include/versions/ps2/ninja "${RECVX_WORKSPACE}/source/build/generated")

target_link_libraries(recvx_adv_fade PUBLIC recvx_title_draw)

target_compile_options(recvx_adv_fade PRIVATE /W4 /std:c11 /fp:strict)

add_library(recvx_title_render STATIC native/src/versions/ps2/ninja/title_render.cpp)

target_link_libraries(recvx_title_render PUBLIC recvx_title_draw recvx_quad)

target_compile_options(recvx_title_render PRIVATE /W4 /WX /EHsc /fp:strict)

target_link_libraries(recvx_native PRIVATE recvx_title_render)

target_link_libraries(recvx_native PRIVATE recvx_adv_fade)

target_compile_definitions(recvx_native PRIVATE RECVX_TITLE_DRAW)

add_library(recvx_memory STATIC native/src/host/memory/arena.c)

target_include_directories(recvx_memory PUBLIC native/include/host/memory)

target_compile_options(recvx_memory PRIVATE /W4 /WX /std:c11)

add_library(recvx_expand STATIC native/src/versions/ps2/runtime/expand.c)

target_include_directories(recvx_expand PUBLIC native/include/versions/ps2/runtime)

target_compile_options(recvx_expand PRIVATE /W4 /WX /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/room_catalog.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_room_catalog.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_room_catalog.py deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_dvd_image.c
  VERBATIM)

add_library(recvx_room_catalog STATIC "${RECVX_WORKSPACE}/source/build/generated/room_catalog.c")

target_include_directories(recvx_room_catalog PUBLIC native/include)

target_compile_options(recvx_room_catalog PRIVATE /W4 /WX /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/room_directory.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/native/include/versions/ps2/runtime/room_directory.h"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_room_directory.py"
  DEPENDS tools/generate/make_room_directory.py
    "${RECVX_WORKSPACE}/source/build/generated/room_catalog.c" tools/generate/room-names.csv tools/generate/room-travel.csv
  VERBATIM)

add_library(recvx_room_directory STATIC "${RECVX_WORKSPACE}/source/build/generated/room_directory.c")

target_include_directories(recvx_room_directory PUBLIC native/include)

target_compile_options(recvx_room_directory PRIVATE /W4 /WX /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/item_tables.c"
    "${RECVX_WORKSPACE}/source/build/generated/item_model_scale.inc"
    "${RECVX_WORKSPACE}/source/build/generated/item_camera.inc"
    "${RECVX_WORKSPACE}/source/build/generated/item_display_profile.inc"
    "${RECVX_WORKSPACE}/source/build/generated/cnk_geometry_material.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_item_tables.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_item_tables.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/item.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sub1.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/itemview.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NinjaCnk.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

add_library(recvx_item_tables STATIC "${RECVX_WORKSPACE}/source/build/generated/item_tables.c")

target_include_directories(recvx_item_tables PUBLIC native/include)

add_library(recvx_room_resource STATIC native/src/versions/ps2/runtime/room_resource.c native/src/versions/ps2/runtime/room_model_transaction.c native/src/versions/ps2/runtime/event_runtime.c native/src/versions/ps2/runtime/message_runtime.c)

target_link_libraries(recvx_room_resource PUBLIC recvx_room_catalog recvx_room_directory)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/cnk_geometry_material.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/cnk_geometry_material.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/cut_area_triangle.inc"
    "${RECVX_WORKSPACE}/source/build/generated/cut_area_triangle.json"
    "${RECVX_WORKSPACE}/source/build/generated/cut_area_triangle.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_cut_area_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_cut_area_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/cut.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/cut_area_triangle.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/cut_area_triangle.inc")

add_library(recvx_event_room_motion STATIC native/src/versions/ps2/runtime/event_room_motion.c)

add_library(recvx_ps2_vibration STATIC native/src/versions/ps2/input/vibration.c)

target_include_directories(recvx_ps2_vibration PUBLIC native/include)

target_compile_options(recvx_ps2_vibration PRIVATE /W4 /WX /std:c11)

target_include_directories(recvx_event_room_motion PUBLIC native/include)

target_compile_options(recvx_event_room_motion PRIVATE /W4 /WX /std:c11)

target_link_libraries(recvx_room_resource PRIVATE recvx_event_room_motion)

target_link_libraries(recvx_room_resource PUBLIC recvx_game_flags recvx_game_input_gate recvx_game_event_timer recvx_game_event_skip recvx_game_map_busy recvx_game_camera_gate)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/player_knife_wall.c)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/gun_spark.c)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/knife_box_source.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_knife_box_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_knife_box_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaColi.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/knife_box_source.c")

target_link_libraries(recvx_room_resource PUBLIC recvx_item_tables)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/player_event.c)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/player_knife.c)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/weapon_resource.c native/src/versions/ps2/runtime/player_resource.c native/src/versions/ps2/runtime/model_textures.c native/src/versions/ps2/runtime/player_weapon.c native/src/versions/ps2/runtime/item_display_resource.c)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_weapon_object.inc")
set_property(SOURCE native/src/versions/ps2/runtime/player_weapon.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_weapon_object.inc;${RECVX_WORKSPACE}/source/build/generated/player_weapon_action.inc;${RECVX_WORKSPACE}/source/build/generated/player_weapon_install.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/item_model_scale.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/item_camera.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/item_display_profile.inc")

set_property(SOURCE native/src/versions/ps2/runtime/item_display_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/item_display_profile.inc")

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/inventory_resource.c)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/inventory_context_use.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_inventory_context_use.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_inventory_context_use.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/include/ps2/veronica/prog/sub1.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sub1.c deps/sources/recvx-decomp/src/ps2/veronica/prog/item.c
  VERBATIM)

add_library(recvx_inventory_context_use STATIC "${RECVX_WORKSPACE}/source/build/generated/inventory_context_use.c")

target_include_directories(recvx_inventory_context_use PUBLIC native/include)

target_link_libraries(recvx_inventory_context_use PRIVATE recvx_item_tables)

target_compile_options(recvx_inventory_context_use PRIVATE /W3 /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/inventory_combine.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_inventory_combine.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_inventory_combine.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sub1.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/item.c deps/sources/recvx-decomp/LICENSE VERBATIM)

add_library(recvx_inventory_combine STATIC "${RECVX_WORKSPACE}/source/build/generated/inventory_combine.c"
  native/src/versions/ps2/runtime/inventory_types.c)

target_include_directories(recvx_inventory_combine PUBLIC native/include)

target_link_libraries(recvx_inventory_combine PRIVATE recvx_item_tables recvx_game_inventory recvx_inventory_context_use)

target_compile_options(recvx_inventory_combine PRIVATE /W3 /std:c11)

add_library(recvx_arms_sound_bank STATIC native/src/versions/ps2/runtime/arms_sound_bank.c)

target_include_directories(recvx_arms_sound_bank PUBLIC native/include/versions/ps2/runtime "${RECVX_WORKSPACE}/source/build/generated")

target_link_libraries(recvx_arms_sound_bank PUBLIC recvx_content recvx_adxf)

target_compile_options(recvx_arms_sound_bank PRIVATE /W4 /WX /std:c11)

target_include_directories(recvx_room_resource PUBLIC native/include/versions/ps2/runtime)

target_link_libraries(recvx_room_resource PUBLIC recvx_effect_resource recvx_effect_runtime)

target_link_libraries(recvx_room_resource PRIVATE recvx_game_camera_target)

target_compile_options(recvx_room_resource PRIVATE /W4 /WX /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/actor_source_family.c"
    "${RECVX_WORKSPACE}/source/build/generated/actor_source_types.h"
    "${RECVX_WORKSPACE}/source/build/generated/player_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_reset.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_reset.patch"
    "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.inc"
    "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.json"
    "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_actor_source_family.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en09.h
    tools/generate/make_anatomist_source.py
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en26.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en26.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en21.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/zonzon.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub2.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub0.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en01b.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en03.c
    tools/generate/actor_diff.py
    tools/generate/make_spider_source.py
    tools/generate/make_giant_spider_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en23.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en10.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en20.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en71.c
    tools/generate/make_hunter_source.py
    tools/generate/make_spotter_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en11.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en05.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en05sub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en05.h
    tools/generate/make_moth_source.py
    tools/generate/make_core53_source.py
    tools/generate/make_nosferatu_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/playpch2.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en15.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en15.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en06.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en06sub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub2.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en03.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en03sub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en03sub.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en24.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en24.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en07.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en08.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en09.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en16.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en21.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/light.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/objitm.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pl_evt.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/rutchk.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sdfunc.c
    tools/generate/make_actor_source_family.py "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_water_object_source.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_water_effect_source.py" tools/generate/make_bandersnatch_source.py tools/generate/make_gulp_worm_source.py tools/generate/make_tyrant_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en19.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en19.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en02.c deps/sources/recvx-decomp/src/ps2/veronica/prog/en02sub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en02.h deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub6.h tools/generate/make_crossbow_source.py tools/generate/make_albinoid_source.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub1.h
    tools/generate/make_adult_albinoid_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en22.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en22.h
    tools/generate/make_tentacle_source.py
    tools/generate/make_rap_blood_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en25.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en54.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en55.c
    tools/generate/make_alexia_final_source.py
    native/src/versions/ps2/runtime/actor_alexia_final.inc
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en13.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en30.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en13sub.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en14.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en18.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en18.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/njplus.h
    tools/generate/make_alexia_source.py
    tools/generate/make_mutant_steve_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en17.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en17sub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en17.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en12.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en12.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en29.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en29.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/eneset.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaMatrix.c deps/sources/recvx-decomp/LICENSE
    deps/sources/recvx-decomp/src/ps2/veronica/prog/flag.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/room.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en01.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en01sub.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/en04.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en04.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/en01.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/subpl.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/MdlPut.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchkl.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/zonzon.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaColi.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/player.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/playpch.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/playpch.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/zonzon1.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effect.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub0.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub4.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub5.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub6.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub5.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub4.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub3.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub1.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub3.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchk.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pwksub.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/pwksub.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/weapon.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/zonzon1.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/Motion.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/macros.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h VERBATIM)

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/actor_source_family.c"
  PROPERTIES COMPILE_OPTIONS "/wd4101;/wd4100;/wd4018;/wd4389;/wd4244;/wd4090;/wd4456")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/actor_morph_source.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_actor_morph_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_actor_morph_source.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py tools/generate/source_inputs.py
    deps/manifests/source-inputs.json deps/manifests/ps2-source-files.json
    deps/manifests/enhanced-source-files.json
    deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/eneset.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c VERBATIM)

set_source_files_properties(native/src/versions/ps2/runtime/actor_morph.c PROPERTIES COMPILE_OPTIONS /fp:strict)

# Multiple targets include actor_source_types.h before the actor library links.
# Order their compiles on the generator, avoiding a link cycle through effects.
add_custom_target(recvx_actor_source_generation DEPENDS
  "${RECVX_WORKSPACE}/source/build/generated/actor_source_family.c"
  "${RECVX_WORKSPACE}/source/build/generated/actor_source_types.h")

add_library(recvx_actor_graph_room STATIC
  "${RECVX_WORKSPACE}/source/build/generated/actor_source_family.c"
  native/src/versions/ps2/runtime/actor_morph.c
  native/src/versions/ps2/runtime/actor_graph_host.c
  native/src/versions/ps2/runtime/actor_graph_room.c)

target_include_directories(recvx_actor_graph_room PUBLIC native/include
  "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_actor_graph_room PRIVATE /W4 /WX /std:c11)

set_source_files_properties(native/src/versions/ps2/runtime/actor_morph.c
  PROPERTIES COMPILE_OPTIONS "/fp:strict;/wd4101;/wd4244")

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/actor_source_family.c"
  PROPERTIES COMPILE_OPTIONS "/wd4101;/wd4100;/wd4018;/wd4389;/wd4244;/wd4090;/wd4456")

add_dependencies(recvx_actor_graph_room recvx_actor_source_generation)
target_link_libraries(recvx_actor_graph_room PUBLIC recvx_host_disc recvx_expand recvx_effect_runtime recvx_inventory_combine)

add_library(recvx_dc_extras STATIC native/src/versions/ps2/runtime/dc_extras.cpp)
target_compile_features(recvx_dc_extras PRIVATE cxx_std_17)
target_compile_options(recvx_dc_extras PRIVATE /W4 /WX /EHsc)
target_link_libraries(recvx_dc_extras PUBLIC recvx_host_disc)
target_link_libraries(recvx_ui_text PRIVATE recvx_dc_extras)

add_library(recvx_room_prefetch STATIC native/src/versions/ps2/runtime/room_prefetch.cpp)

target_include_directories(recvx_room_prefetch PUBLIC native/include)

target_compile_options(recvx_room_prefetch PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_room_prefetch PUBLIC recvx_dc_extras recvx_room_resource recvx_host_disc recvx_expand recvx_adxf)

target_link_libraries(recvx_room_resource PUBLIC recvx_actor_graph_room)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_light_parameters.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_light_init.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_light_parameters.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_light_parameters.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaMath.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/light.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_light_parameters.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_light_init.inc")


add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_effect_snapshot.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_effect_work_snapshot.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_effect_work_snapshot.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effect.c VERBATIM)
add_custom_target(recvx_effect_work_snapshot_generation
  DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_effect_snapshot.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.patch")
add_dependencies(recvx_room_resource recvx_effect_work_snapshot_generation)
set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_effect_snapshot.inc")
set_property(SOURCE native/src/versions/ps2/runtime/monitor.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/effect_work_snapshot.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_enemy_sound.inc"
    "${RECVX_WORKSPACE}/source/build/generated/direct_enemy_sound.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_enemy_sound.json"
    "${RECVX_WORKSPACE}/source/build/generated/event_enemy_sound.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_enemy_sound.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_enemy_sound.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sdfunc.c VERBATIM)
target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_enemy_sound.inc")
set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_enemy_sound.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_blood_set.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_blood_set.json"
    "${RECVX_WORKSPACE}/source/build/generated/event_blood_set.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_blood_set.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_blood_set.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c VERBATIM)
target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_blood_set.inc")
set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_blood_set.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_ground_position.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_ground_position.json"
    "${RECVX_WORKSPACE}/source/build/generated/event_ground_position.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_ground_position.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_ground_position.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_ground_position.inc")
set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_ground_position.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_room_case.inc"
    "${RECVX_WORKSPACE}/source/build/generated/door_request.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_collision_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_effect_clear.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_finish_motion.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_table.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_palette_cursor.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_palette_cursor.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_palette_cursor.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_registration.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_registration.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_registration.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_cnk_flat_off.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_cnk_flat_off.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_cnk_flat_off.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_retirement.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_retirement.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_retirement.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_link.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_finish_player_placement.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_finish_player_placement.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_finish_player_placement.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_player_change.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_player_initial.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_player_initial.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_player_initial.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_initial_player_floor.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_initial_player_floor.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_initial_player_floor.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_startup.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_startup.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_startup.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_work_bind.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_work_bind.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_work_bind.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_player_pouch.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_trans_z.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_trans_z.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_trans_z.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_dimensions.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_motion_remap.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mnb_realize.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mnb_bridge.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_motion_bank.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_model_work.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_model.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_model.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_model.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_alpha_material.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_alpha_material.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_alpha_material.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_tree.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_tree.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_calc_tree.patch"
    "${RECVX_WORKSPACE}/source/build/generated/room_finish_models.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_absent.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_request.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_controls.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_continuous.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_sample.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_state.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_mode.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_context_walk.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_parts.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_face_resource.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_actor_tail.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_room_case.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_room_case.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/MdlPut.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/objitm.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/room.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/playpch.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effect.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub2.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub3.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/binfunc.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/dread.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/face.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/face_bh.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchk.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/room.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/pwksub.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_texture.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_texture.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_cnk_flat_off.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_cnk_flat_off.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_controls.inc")

set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_controls.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_face_resource.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_face_resource.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_parts.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_parts.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_context_walk.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_context_walk.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_mode.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_mode.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_actor_tail.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_actor_tail.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_alpha_material.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_model_transaction.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_alpha_material.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_calc_model.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_calc_model.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_calc_tree.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_calc_tree.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_state.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_init_state.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_continuous.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_continuous.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_sample.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_sample.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_effect_clear.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mask_absent.inc" "${RECVX_WORKSPACE}/source/build/generated/room_mask_request.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mask_absent.inc;${RECVX_WORKSPACE}/source/build/generated/room_mask_request.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_finish_models.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_finish_models.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_model_work.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_model_work.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_effect_table.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_effect_registration.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_effect_registration.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_effect_link.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_trans_z.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_trans_z.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_dimensions.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_motion_remap.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_control.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_dimensions.inc;${RECVX_WORKSPACE}/source/build/generated/player_motion_remap.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_startup.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_startup.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_initial_player_floor.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_initial_player_floor.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_finish_player_placement.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_finish_player_placement.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_work_bind.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_work_bind.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_player_pouch.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_player_pouch.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_player_initial.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_player_initial.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_player_change.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_room_attach.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_player_change.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_effect_table.inc;${RECVX_WORKSPACE}/source/build/generated/room_effect_link.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mnb_bridge.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mnb_bridge.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_mnb_realize.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_mnb_realize.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_motion_bank.inc")

set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_motion_bank.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_room_case.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_collision_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_effect_clear.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_links.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_common_type.h"
    "${RECVX_WORKSPACE}/source/build/generated/event_enemy_links.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_motion_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_obj_dpos.inc"
    "${RECVX_WORKSPACE}/source/build/generated/equipment_link_fields.h"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_links.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_links.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_links.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_weapon.c
    native/src/versions/ps2/runtime/player_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/equipment_link_fields.h")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/screen_event.inc")

set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/screen_event.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_common_type.h"
    "${RECVX_WORKSPACE}/source/build/generated/event_enemy_links.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_motion_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/event_obj_dpos.inc")
set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_room.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_enemy_links.inc;${RECVX_WORKSPACE}/source/build/generated/event_motion_init.inc;${RECVX_WORKSPACE}/source/build/generated/event_obj_dpos.inc")

target_include_directories(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated")

set_source_files_properties(native/src/versions/ps2/runtime/event_runtime.c PROPERTIES COMPILE_OPTIONS /fp:strict)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/message_font.c"
    "${RECVX_WORKSPACE}/source/build/generated/message_item_name.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_item_name.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_item_name.patch"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_polygon.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_polygon.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_polygon.patch"
    "${RECVX_WORKSPACE}/source/build/generated/message_static.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_static.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_static.patch"
    "${RECVX_WORKSPACE}/source/build/generated/message_control.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_control.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_control.patch"
    "${RECVX_WORKSPACE}/source/build/generated/message_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_init.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_init.patch"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_scale.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_scale.json"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_scale.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_message_font.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_message_font.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py deps/sources/recvx-decomp/LICENSE
    deps/sources/recvx-decomp/src/ps2/veronica/prog/message.c
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/message_font.c"
  "${RECVX_WORKSPACE}/source/build/generated/message_item_name.inc"
  "${RECVX_WORKSPACE}/source/build/generated/message_font_polygon.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_static.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_control.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_scale.inc")

set_property(SOURCE native/src/versions/ps2/runtime/message_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/message_item_name.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_polygon.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_static.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_control.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/message_font_scale.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/event_camera_clip.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_event_camera_clip.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_event_camera_clip.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/event.h
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_camera_clip.c")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_stand_source.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_stand_source.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_stand_source.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_stand_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_stand_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_stand_source.inc")

set_source_files_properties(native/src/versions/ps2/runtime/player_event.c PROPERTIES
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_stand_source.inc")

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/player_control.c)

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/player_collision.c)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_pad_owner.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_pad_owner.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_pad_owner.json"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_pad_owner.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_pad_owner.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_pad_owner.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_control.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_pad_owner.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_subpack_source.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_subpack_source.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_subpack_source.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_subpack_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_subpack_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_subpack_source.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_control.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_subpack_source.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_box.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_box.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_box.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_floor.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_floor.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_floor.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_box_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_box_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchk.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_box.inc"
  "${RECVX_WORKSPACE}/source/build/generated/player_floor.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_collision.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_box.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_floor.inc")

add_library(recvx_effect_resource STATIC native/src/versions/ps2/runtime/effect_resource.c)

target_include_directories(recvx_effect_resource PUBLIC native/include/versions/ps2/runtime)

target_compile_options(recvx_effect_resource PRIVATE /W4 /WX /std:c11)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/weather_source.c"
    "${RECVX_WORKSPACE}/source/build/generated/effect_trs_draw.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_trs_draw.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_trs_draw.patch"
    "${RECVX_WORKSPACE}/source/build/generated/screen_draw_source.c"
    "${RECVX_WORKSPACE}/source/build/generated/screen_draw_source.json"
    "${RECVX_WORKSPACE}/source/build/generated/screen_draw_source.patch"
    "${RECVX_WORKSPACE}/source/build/generated/effect_mirror.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_mirror.patch"
    "${RECVX_WORKSPACE}/source/build/reports/data/effect_mirror.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_extra_work.inc"
    "${RECVX_WORKSPACE}/source/build/generated/effect_extra_work.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_extra_work.patch"
    "${RECVX_WORKSPACE}/source/build/generated/effect_lighter.inc"
    "${RECVX_WORKSPACE}/source/build/generated/screen_player.inc"
    "${RECVX_WORKSPACE}/source/build/generated/screen_player.json"
    "${RECVX_WORKSPACE}/source/build/generated/screen_player.patch"
    "${RECVX_WORKSPACE}/source/build/generated/screen_event.inc"
    "${RECVX_WORKSPACE}/source/build/generated/screen_event.json"
    "${RECVX_WORKSPACE}/source/build/generated/screen_event.patch"
    "${RECVX_WORKSPACE}/source/build/generated/screen_effects.inc"
    "${RECVX_WORKSPACE}/source/build/generated/screen_effects.json"
    "${RECVX_WORKSPACE}/source/build/generated/screen_effects.patch"
    "${RECVX_WORKSPACE}/source/build/generated/effect_lighter.json"
    "${RECVX_WORKSPACE}/source/build/generated/effect_lighter.patch"
    "${RECVX_WORKSPACE}/source/build/generated/crane_draw_source.inc"
    "${RECVX_WORKSPACE}/source/build/generated/crane_draw_source.json"
    "${RECVX_WORKSPACE}/source/build/generated/crane_draw_source.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_weather_source.py"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_crane_draw_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_weather_source.py tools/generate/make_snow_source.py
    tools/generate/make_screen_effects.py tools/generate/make_pad_source.py
    tools/generate/make_trs_draw_source.py tools/generate/make_screen_draw_source.py
    tools/generate/make_crane_draw_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub1b.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaDraw2D.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/screen.c
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effect.c deps/sources/recvx-decomp/LICENSE
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub0.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub1.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub5.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaDraw.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub5.h VERBATIM)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/weapon_fire_source.c"
    "${RECVX_WORKSPACE}/source/build/generated/room_light_table.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_light_table.json"
    "${RECVX_WORKSPACE}/source/build/generated/room_light_table.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_object.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_object.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_object.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_action.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_action.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_action.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_install.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_install.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_weapon_install.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_weapon_fire_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub4.c
    tools/generate/make_weapon_fire_source.py tools/generate/make_pad_source.py
    tools/generate/make_knife_box_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/objitm.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/light.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchk.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaColi.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pwksub.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/weapon.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effect.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub1.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/effsub5.h
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub0.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub1.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/effsub5.c VERBATIM)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/texture_registry.inc"
    "${RECVX_WORKSPACE}/source/build/generated/texture_registry.json"
    "${RECVX_WORKSPACE}/source/build/generated/texture_registry.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_texture_registry_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_texture_registry_source.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaTextureFunction.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_dummy.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_texture.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_dummy.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_texture.c
    deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/ps2_NaTextureFunction.c
    deps/sources/recvx-decomp/LICENSE VERBATIM)

# One owner drives this multi-output recipe for both consuming libraries.
# The target has no COMMAND: up-to-date outputs do not rerun the generator.
add_custom_target(recvx_weather_source_generation DEPENDS
  "${RECVX_WORKSPACE}/source/build/generated/weather_source.c"
  "${RECVX_WORKSPACE}/source/build/generated/screen_event.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/cnk_strip_source.c"
    "${RECVX_WORKSPACE}/source/build/generated/cnk_strip_evidence.json"
    "${RECVX_WORKSPACE}/source/build/generated/cnk_strip_portability.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_cnk_strip_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_cnk_strip_source.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_Vu1Strip.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NinjaCnk.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_Vu1Scissor2.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaView.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_dummy.c
    deps/sources/recvx-decomp/vsm/ps2_vu0.vsm
    deps/sources/recvx-decomp/vsm/ps2_vu1.vsm
    deps/sources/recvx-decomp/LICENSE VERBATIM)

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/cnk_strip_source.c"
  PROPERTIES HEADER_FILE_ONLY TRUE)
add_library(recvx_cnk_strip STATIC native/src/versions/ps2/runtime/cnk_strip_host.c
  "${RECVX_WORKSPACE}/source/build/generated/cnk_strip_source.c")
set_property(SOURCE native/src/versions/ps2/runtime/cnk_strip_host.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/cnk_strip_source.c")
target_include_directories(recvx_cnk_strip PUBLIC native/include PRIVATE "${RECVX_WORKSPACE}/source/build/generated")
target_compile_options(recvx_cnk_strip PRIVATE /W4 /WX /std:c11)

add_library(recvx_effect_runtime STATIC native/src/versions/ps2/runtime/effect_runtime.c
  native/src/versions/ps2/runtime/weather_source_host.c "${RECVX_WORKSPACE}/source/build/generated/weather_source.c"
  native/src/versions/ps2/runtime/effect_trs_draw_host.c
  native/src/versions/ps2/runtime/screen_draw_host.c
  native/src/versions/ps2/runtime/crane_draw_host.c "${RECVX_WORKSPACE}/source/build/generated/crane_draw_source.inc")

add_dependencies(recvx_room_resource recvx_weather_source_generation)
add_dependencies(recvx_effect_runtime recvx_weather_source_generation recvx_actor_source_generation)

set_property(SOURCE native/src/versions/ps2/runtime/screen_draw_host.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/screen_draw_source.c")

set_property(SOURCE native/src/versions/ps2/runtime/crane_draw_host.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/crane_draw_source.inc")

set_property(SOURCE native/src/versions/ps2/runtime/effect_trs_draw_host.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/effect_trs_draw.inc")

target_sources(recvx_effect_runtime PRIVATE "${RECVX_WORKSPACE}/source/build/generated/effect_extra_work.inc"
  "${RECVX_WORKSPACE}/source/build/generated/effect_mirror.inc"
  "${RECVX_WORKSPACE}/source/build/generated/effect_trs_draw.inc"
  "${RECVX_WORKSPACE}/source/build/generated/effect_lighter.inc"
  "${RECVX_WORKSPACE}/source/build/generated/room_effect_palette_cursor.inc"
  "${RECVX_WORKSPACE}/source/build/generated/texture_registry.inc")

set_property(SOURCE native/src/versions/ps2/runtime/effect_runtime.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/effect_mirror.inc;${RECVX_WORKSPACE}/source/build/generated/effect_extra_work.inc;${RECVX_WORKSPACE}/source/build/generated/effect_lighter.inc;${RECVX_WORKSPACE}/source/build/generated/room_effect_palette_cursor.inc;${RECVX_WORKSPACE}/source/build/generated/texture_registry.inc")

target_sources(recvx_room_resource PRIVATE
  native/src/versions/ps2/runtime/weapon_fire_source_host.c "${RECVX_WORKSPACE}/source/build/generated/weapon_fire_source.c"
  "${RECVX_WORKSPACE}/source/build/generated/room_light_table.inc")

set_property(SOURCE native/src/versions/ps2/runtime/weapon_fire_source_host.c
  APPEND PROPERTY OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_light_table.inc")

target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.inc")

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.inc")

set_property(SOURCE native/src/versions/ps2/runtime/actor_graph_host.c
  native/src/versions/ps2/runtime/weapon_fire_source_host.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/matrix_rotate_xyz.inc")

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/weapon_fire_source.c" PROPERTIES COMPILE_OPTIONS "/wd4244;/wd4245;/wd4305;/wd4146;/wd4701;/wd4100")

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/weather_source.c" PROPERTIES COMPILE_OPTIONS "/wd4244;/wd4305;/wd4146")

target_include_directories(recvx_effect_runtime PUBLIC native/include/versions/ps2/runtime
  PRIVATE "${RECVX_WORKSPACE}/source/build/generated")

target_link_libraries(recvx_effect_runtime PUBLIC recvx_effect_resource)

target_compile_options(recvx_effect_runtime PRIVATE /W4 /WX /std:c11)

add_library(recvx_adxf STATIC native/src/versions/ps2/cri/adxf.c)

target_include_directories(recvx_adxf PUBLIC native/include/versions/ps2/cri)

target_link_libraries(recvx_adxf PUBLIC recvx_content recvx_memory)

target_compile_options(recvx_adxf PRIVATE /W4 /WX /std:c11)

set(RECVX_WRAPPERS "${RECVX_WORKSPACE}/source/build/generated/afs_wrappers.c")

add_custom_command(OUTPUT "${RECVX_WRAPPERS}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_afs_wrappers.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_afs_wrappers.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/adxwrap.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/adxwrap.h
  VERBATIM)

add_library(recvx_original_files STATIC "${RECVX_WRAPPERS}" native/src/versions/ps2/cri/wrapper_runtime.c native/src/versions/ps2/cri/title_load.c)

target_link_libraries(recvx_original_files PUBLIC recvx_adxf)

target_compile_options(recvx_original_files PRIVATE /W4 /WX /std:c11)

target_compile_definitions(recvx_original_files PRIVATE _CRT_SECURE_NO_WARNINGS)

target_link_libraries(recvx_native PRIVATE recvx_original_files)

target_compile_definitions(recvx_native PRIVATE RECVX_AFS_ORIGINAL_WRAPPERS)

set(RECVX_TITLE_STATE "${RECVX_WORKSPACE}/source/build/generated/title_state${RECVX_SUFFIX}.c")

add_custom_command(OUTPUT "${RECVX_TITLE_STATE}" "${RECVX_WORKSPACE}/source/build/generated/card_types.h"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_title_state.py" --edition "${edition}"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES} "${edition_stamp}" ${ext_generator}
    tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/adv.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/sdfunc.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_MemoryCard..c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
  VERBATIM)

add_library(recvx_title_state_original OBJECT "${RECVX_TITLE_STATE}")

set(RECVX_OPENING "${RECVX_WORKSPACE}/source/build/generated/opening.c")

set(RECVX_OPENING_TYPES "${RECVX_WORKSPACE}/source/build/generated/opening_types.h")

add_custom_command(OUTPUT "${RECVX_OPENING}" "${RECVX_OPENING_TYPES}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_opening.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_opening.py tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/main.h
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/objitm.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/camera.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/bup_00.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/njplus.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaView.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaDraw2D.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaSystem.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaTextureFunction.c
  VERBATIM)

add_library(recvx_opening_original OBJECT "${RECVX_OPENING}")

set(RECVX_GAME_SOUND "${RECVX_WORKSPACE}/source/build/generated/game_sound.c")

add_custom_command(OUTPUT "${RECVX_GAME_SOUND}" "${RECVX_WORKSPACE}/source/build/generated/game_sound_types.h"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_request.json"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_request.patch"
      "${RECVX_WORKSPACE}/source/build/generated/spq_environment.inc"
      "${RECVX_WORKSPACE}/source/build/generated/spq_environment.json"
      "${RECVX_WORKSPACE}/source/build/generated/spq_environment.patch"
      "${RECVX_WORKSPACE}/source/build/generated/sound_bank_monitor.inc"
      "${RECVX_WORKSPACE}/source/build/generated/sound_bank_monitor.json"
      "${RECVX_WORKSPACE}/source/build/generated/sound_bank_monitor.patch"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_finish.inc"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_finish.json"
      "${RECVX_WORKSPACE}/source/build/generated/room_sound_finish.patch"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_request.json"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_request.patch"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_transfer.inc"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_transfer.json"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_transfer.patch"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_request.json"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_request.patch"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_transfer.inc"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_transfer.json"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_transfer.patch"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_request.json"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_request.patch"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_transfer.inc"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_transfer.json"
      "${RECVX_WORKSPACE}/source/build/generated/arms_sound_transfer.patch"
      "${RECVX_WORKSPACE}/source/build/generated/native_event_se.inc"
      "${RECVX_WORKSPACE}/source/build/generated/native_event_se.json"
      "${RECVX_WORKSPACE}/source/build/generated/native_event_se.patch"
      "${RECVX_WORKSPACE}/source/build/generated/event_sound_controls.inc"
      "${RECVX_WORKSPACE}/source/build/generated/sound_user_controls.inc"
      "${RECVX_WORKSPACE}/source/build/generated/sound_user_controls.json"
      "${RECVX_WORKSPACE}/source/build/generated/sound_user_controls.patch"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_game_sound.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_sg_sd.c
    tools/generate/make_game_sound.py tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/sdfunc.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/sdc.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/sdfunc.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/sdc.h
  VERBATIM)

add_library(recvx_game_sound_original OBJECT "${RECVX_GAME_SOUND}")
# One generation owner for the complete sound family and its event callers.
add_dependencies(recvx_room_resource recvx_game_sound_original)
set_property(SOURCE native/src/versions/ps2/runtime/event_runtime.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/event_sound_controls.inc")
set_property(SOURCE native/src/versions/ps2/runtime/game_sound.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/sound_user_controls.inc"
      "${RECVX_WORKSPACE}/source/build/generated/native_event_se.inc")

add_dependencies(recvx_arms_sound_bank recvx_game_sound_original)

add_dependencies(recvx_game_sound_original recvx_adv_fade)

set(RECVX_GAME_PAD "${RECVX_WORKSPACE}/source/build/generated/game_pad.c")

add_custom_command(OUTPUT "${RECVX_GAME_PAD}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_game_pad.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_game_pad.py tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/pad.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
  VERBATIM)

add_library(recvx_game_pad_original OBJECT "${RECVX_GAME_PAD}")

add_dependencies(recvx_game_pad_original recvx_title_state_original)

target_include_directories(recvx_game_pad_original PRIVATE native/include/versions/ps2/runtime native/include/versions/ps2/ninja native/include/versions/ps2/input native/include/versions/ps2/cri native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_game_pad_original PRIVATE /W4 /std:c11 /fp:strict)

target_include_directories(recvx_game_sound_original PRIVATE native/include/versions/ps2/runtime native/include/versions/ps2/ninja native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_game_sound_original PRIVATE /W4 /std:c11 /fp:strict)

add_dependencies(recvx_opening_original recvx_title_state_original recvx_actor_source_generation)
# Both consumers include opening_types.h on a clean build.
add_dependencies(recvx_effect_runtime recvx_opening_original)
add_dependencies(recvx_actor_graph_room recvx_opening_original)

target_include_directories(recvx_opening_original PRIVATE native/include/versions/ps2/runtime
    native/include/versions/ps2/ninja native/include/versions/ps2/input native/include/versions/ps2/cri native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_opening_original PRIVATE /W4 /std:c11 /fp:strict)

add_dependencies(recvx_title_state_original recvx_adv_fade recvx_pad_original)

target_include_directories(recvx_title_state_original PRIVATE native/include/versions/ps2/runtime
    native/include/versions/ps2/ninja native/include/versions/ps2/input native/include/versions/ps2/cri native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_title_state_original PRIVATE /W4 /std:c11 /fp:strict)

add_library(recvx_title_state STATIC native/src/versions/ps2/runtime/title_state.c native/src/versions/ps2/runtime/monitor.c native/src/versions/ps2/runtime/save_format.c native/src/platform/pc/modern/storage/ps2_save_store.cpp native/src/platform/pc/modern/storage/room_state_store.cpp native/src/versions/ps2/runtime/inventory_types.c native/src/versions/ps2/runtime/sound_monitor.c native/src/versions/ps2/runtime/screen_saver.c native/src/versions/ps2/runtime/system_sound.cpp native/src/versions/ps2/runtime/card_query.cpp
    native/src/versions/ps2/runtime/opening.c native/src/versions/ps2/runtime/camera.c native/src/versions/ps2/runtime/game_sound.c native/src/versions/ps2/runtime/game_pad.c $<TARGET_OBJECTS:recvx_game_pad_original> $<TARGET_OBJECTS:recvx_game_sound_original> $<TARGET_OBJECTS:recvx_opening_original>
    $<TARGET_OBJECTS:recvx_title_state_original>)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/ranking_source.inc"
      "${RECVX_WORKSPACE}/source/build/generated/ranking_types.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_ranking_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES} tools/generate/make_ranking_source.py tools/generate/make_exit_chain.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ranking.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/event.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/message.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sdfunc.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/sub1.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/ranking.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
    deps/sources/recvx-decomp/LICENSE)
target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/ranking_source.inc"
      "${RECVX_WORKSPACE}/source/build/generated/ranking_types.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/gameover_source.inc"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_gameover_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES} tools/generate/make_gameover_source.py tools/generate/make_exit_chain.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/gameover.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/gameover.h
    deps/sources/recvx-decomp/LICENSE)
target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/gameover_source.inc")
add_dependencies(recvx_title_state recvx_effect_work_snapshot_generation)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/file_view.inc"
      "${RECVX_WORKSPACE}/source/build/generated/file_view_types.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_file_view.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    deps/sources/recvx-decomp/src/ps2/veronica/prog/item.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaMatrix.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/ranking.c
    tools/generate/make_file_view.py tools/generate/make_pad_source.py
      tools/generate/make_inventory_context_use.py tools/generate/make_inventory_combine.py
      tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/fileview.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NinjaCnk.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_NaSystem.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/sub1.c deps/sources/recvx-decomp/src/ps2/veronica/prog/itemview.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/dread.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/sub1.h deps/sources/recvx-decomp/LICENSE VERBATIM)

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/file_view.inc"
    "${RECVX_WORKSPACE}/source/build/generated/file_view_types.inc")

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/event_init.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_effect_retirement.inc")

set_property(SOURCE native/src/versions/ps2/runtime/monitor.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_effect_retirement.inc")

set(RECVX_EXIT_CHAIN "${RECVX_WORKSPACE}/source/build/generated/exit_chain.c")

add_custom_command(OUTPUT "${RECVX_EXIT_CHAIN}"
    "${RECVX_WORKSPACE}/source/build/reports/data/exit_chain_source.json"
    "${RECVX_WORKSPACE}/source/build/reports/exit_chain_changes.diff"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_exit_chain.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
      tools/generate/make_exit_chain.py tools/generate/source_inputs.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
  VERBATIM)

target_sources(recvx_title_state PRIVATE "${RECVX_EXIT_CHAIN}")

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/room_finish_motion.inc"
    "${RECVX_WORKSPACE}/source/build/generated/direct_enemy_sound.inc")
set_property(SOURCE native/src/versions/ps2/runtime/game_sound.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/direct_enemy_sound.inc")

set_property(SOURCE native/src/versions/ps2/runtime/game_sound.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_sound_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/spq_environment.inc"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/voice_bank_transfer.inc")

set_property(SOURCE native/src/versions/ps2/runtime/game_sound.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/door_bank_request.inc"
      "${RECVX_WORKSPACE}/source/build/generated/door_bank_transfer.inc")

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/door_bank_request.inc"
    "${RECVX_WORKSPACE}/source/build/generated/door_bank_transfer.inc")

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/voice_bank_request.inc"
    "${RECVX_WORKSPACE}/source/build/generated/voice_bank_transfer.inc")

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/sound_bank_monitor.inc"
    "${RECVX_WORKSPACE}/source/build/generated/room_sound_finish.inc")

set_property(SOURCE native/src/versions/ps2/runtime/sound_monitor.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/sound_bank_monitor.inc")

set_property(SOURCE native/src/versions/ps2/runtime/monitor.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/room_sound_finish.inc")

add_dependencies(recvx_title_state recvx_opening_original recvx_game_sound_original recvx_game_pad_original)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/sp_evt.inc"
      "${RECVX_WORKSPACE}/source/build/generated/sp_evt_types.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_sp_evt.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_sp_evt.py tools/generate/make_pad_source.py
      tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/sp_evt.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h deps/sources/recvx-decomp/LICENSE VERBATIM)

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/sp_evt.inc"
    "${RECVX_WORKSPACE}/source/build/generated/sp_evt_types.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/options.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_options.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_options.py tools/generate/make_pad_source.py
      tools/generate/make_title_state.py deps/sources/recvx-decomp/src/ps2/veronica/prog/adv.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h deps/sources/recvx-decomp/LICENSE VERBATIM)

target_sources(recvx_title_state PRIVATE "${RECVX_WORKSPACE}/source/build/generated/options.inc")

add_library(recvx_typewriter_menu STATIC native/src/versions/ps2/runtime/typewriter_menu.c)

target_include_directories(recvx_typewriter_menu PUBLIC native/include)

target_compile_options(recvx_typewriter_menu PRIVATE /W4 /WX /std:c11)

target_link_libraries(recvx_title_state PRIVATE recvx_typewriter_menu)

target_link_libraries(recvx_title_state PRIVATE recvx_inventory_context_use recvx_inventory_combine)

target_sources(recvx_title_state PRIVATE native/src/versions/ps2/runtime/typewriter_screen.c)

set(RECVX_ACTIVE_CAMERA "${RECVX_WORKSPACE}/source/build/generated/active_camera_source.inc")

set(RECVX_CAMERA_VIEW "${RECVX_WORKSPACE}/source/build/generated/camera_view_source.inc")
add_custom_command(OUTPUT "${RECVX_ACTIVE_CAMERA}" "${RECVX_CAMERA_VIEW}"
    BYPRODUCTS "${RECVX_WORKSPACE}/source/build/generated/active_camera_source.json"
      "${RECVX_WORKSPACE}/source/build/generated/active_camera_source.patch"
      "${RECVX_WORKSPACE}/source/build/generated/camera_view_source.json"
      "${RECVX_WORKSPACE}/source/build/generated/camera_view_source.patch"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_active_camera_source.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pwksub.c
    tools/generate/make_active_camera_source.py tools/generate/make_pad_source.py
      tools/generate/make_title_state.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/cut.c deps/sources/recvx-decomp/src/ps2/veronica/prog/camera.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
      deps/sources/recvx-decomp/include/ps2/veronica/prog/player.h
      deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/camera.c
      deps/sources/recvx-enhanced-port/decomp/src/ps2/veronica/prog/cut.c
      deps/sources/recvx-enhanced-port/decomp/include/ps2/veronica/prog/player.h
  VERBATIM)

target_sources(recvx_title_state PRIVATE "${RECVX_ACTIVE_CAMERA}" native/src/versions/ps2/runtime/active_camera.inc)

# Lower camera math cannot depend on the upper title/Monitor runtime.
target_sources(recvx_room_resource PRIVATE "${RECVX_CAMERA_VIEW}"
    native/src/versions/ps2/runtime/camera_view_host.inc)
set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
    OBJECT_DEPENDS "${RECVX_CAMERA_VIEW}")
set_property(SOURCE native/src/versions/ps2/runtime/room_resource.c APPEND PROPERTY
    COMPILE_OPTIONS /fp:strict)

target_compile_options(recvx_title_state PRIVATE /fp:strict)

set(RECVX_SCREEN_FADE "${RECVX_WORKSPACE}/source/build/generated/screen_fade.c")

add_custom_command(OUTPUT "${RECVX_SCREEN_FADE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_screen_fade.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_screen_fade.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/screen.c
  VERBATIM)

target_sources(recvx_title_state PRIVATE native/src/versions/ps2/runtime/screen_fade.c "${RECVX_SCREEN_FADE}")

set(RECVX_BACKGROUND "${RECVX_WORKSPACE}/source/build/generated/background.c")

add_custom_command(OUTPUT "${RECVX_BACKGROUND}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_background.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_background.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/ps2_event.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/ps2_event.h
  VERBATIM)

add_library(recvx_background STATIC native/src/versions/ps2/runtime/background.c "${RECVX_BACKGROUND}")

target_include_directories(recvx_background PUBLIC native/include/versions/ps2/runtime)

target_compile_options(recvx_background PRIVATE /W4 /std:c11)

target_link_libraries(recvx_title_state PUBLIC recvx_background)

add_library(recvx_game_mercenaries STATIC native/src/game/mercenaries.c)
target_include_directories(recvx_game_mercenaries PUBLIC native/include)
target_compile_options(recvx_game_mercenaries PRIVATE /W4 /WX /std:c11)
target_sources(recvx_title_state PRIVATE native/src/versions/ps2/runtime/mercenaries_route.c)
target_link_libraries(recvx_title_state PUBLIC recvx_game_mercenaries)

target_link_libraries(recvx_title_state PUBLIC recvx_game_inventory)

add_library(recvx_door_request STATIC native/src/versions/ps2/runtime/door_request.c)

target_sources(recvx_door_request PRIVATE "${RECVX_WORKSPACE}/source/build/generated/door_request.inc")

target_include_directories(recvx_door_request PRIVATE "${RECVX_WORKSPACE}/source/build/generated")

target_include_directories(recvx_door_request PUBLIC native/include)

target_compile_options(recvx_door_request PRIVATE /W4 /WX /std:c11)

target_link_libraries(recvx_title_state PRIVATE recvx_door_request)

set_source_files_properties("${RECVX_SCREEN_FADE}" PROPERTIES COMPILE_OPTIONS /wd4244)

target_include_directories(recvx_title_state PUBLIC native/include/versions/ps2/runtime)

target_link_libraries(recvx_title_state PUBLIC recvx_adv_fade recvx_input recvx_original_files)

target_link_libraries(recvx_title_state PUBLIC recvx_frame_tail)

target_link_libraries(recvx_title_state PUBLIC recvx_sound_bank recvx_audio_output)

target_link_libraries(recvx_title_state PRIVATE recvx_stereo_pcm_output recvx_midi_pcm_adapter)

target_link_libraries(recvx_title_state PRIVATE recvx_audio_period_service)

target_link_libraries(recvx_title_state PUBLIC recvx_effect_resource)

target_link_libraries(recvx_title_state PUBLIC recvx_effect_runtime)

target_link_libraries(recvx_title_state PUBLIC recvx_expand recvx_room_resource recvx_arms_sound_bank)

target_link_libraries(recvx_title_state PRIVATE recvx_room_prefetch)

target_link_libraries(recvx_title_state PUBLIC recvx_actor_graph_room)

set(RECVX_ADX_DECODER "${RECVX_WORKSPACE}/source/build/generated/adx_decoder.c")

add_custom_command(OUTPUT "${RECVX_ADX_DECODER}" "${RECVX_WORKSPACE}/source/build/generated/adx_fade_source.c" "${RECVX_WORKSPACE}/source/build/generated/adx_fade_source.h"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_adx_decoder.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_adx_decoder.py tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/cri/mwlib/ee/lib/libadxe/adx_dcd.c
      deps/sources/recvx-decomp/src/cri/mwlib/ee/lib/libadxe/adx_dcd3.c
      deps/sources/recvx-decomp/src/cri/mwlib/ee/lib/libadxe/adx_qtbl.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/adxwrap.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/adxwrap.h
  VERBATIM)

add_library(recvx_adx_original OBJECT "${RECVX_ADX_DECODER}" "${RECVX_WORKSPACE}/source/build/generated/adx_fade_source.c")

target_include_directories(recvx_adx_original PRIVATE native/include/versions/ps2/cri)

target_compile_options(recvx_adx_original PRIVATE /W4 /std:c11 /fp:strict)

add_library(recvx_title_adx STATIC native/src/versions/ps2/content/title_adx.cpp native/src/versions/ps2/content/bgm_adx.cpp native/src/versions/ps2/content/voice_adx.cpp native/src/versions/ps2/content/adx_lifecycle.cpp $<TARGET_OBJECTS:recvx_adx_original>)

# voice_adx.cpp includes title_state_host.h, which requires generated card_types.h.
add_dependencies(recvx_title_adx recvx_adx_original recvx_title_state_original)

target_include_directories(recvx_title_adx PUBLIC "${RECVX_WORKSPACE}/source/build/generated")

target_link_libraries(recvx_title_adx PUBLIC recvx_content recvx_audio_output)

target_include_directories(recvx_title_adx PRIVATE native/include/versions/ps2/cri native/include/platform/pc/modern/audio native/include/versions/ps2/audio)

target_compile_features(recvx_title_adx PUBLIC cxx_std_17)

target_compile_options(recvx_title_adx PRIVATE /W4 /WX /EHsc)

target_sources(recvx_title_state PRIVATE native/src/versions/ps2/runtime/title_media.cpp)

target_link_libraries(recvx_title_state PRIVATE recvx_ps2_vibration)

target_link_libraries(recvx_title_state PUBLIC recvx_title_adx PRIVATE Xinput9_1_0)

set(RECVX_SYSTEM_FLOW "${RECVX_WORKSPACE}/source/build/generated/system_flow.c")

set(RECVX_SYSTEM_TASKS "${RECVX_WORKSPACE}/source/build/generated/system_tasks.c")

add_custom_command(OUTPUT "${RECVX_SYSTEM_FLOW}" "${RECVX_SYSTEM_TASKS}"
    "${RECVX_WORKSPACE}/source/build/generated/opening_layout.c"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_system_flow.py"
    DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_system_flow.py tools/generate/make_title_state.py tools/generate/make_pad_source.py
      deps/sources/recvx-decomp/src/ps2/veronica/prog/main.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/system.c
      deps/sources/recvx-decomp/src/ps2/veronica/prog/sync.c
      deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h
  VERBATIM)

add_library(recvx_system_flow_original OBJECT "${RECVX_SYSTEM_FLOW}")

add_dependencies(recvx_system_flow_original recvx_title_state_original)

target_include_directories(recvx_system_flow_original PRIVATE native/include/versions/ps2/runtime
    native/include/versions/ps2/ninja native/include/versions/ps2/input native/include/versions/ps2/cri native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content "${RECVX_WORKSPACE}/source/build/generated")

target_compile_options(recvx_system_flow_original PRIVATE /W4 /std:c11)

target_sources(recvx_title_state PRIVATE native/src/versions/ps2/runtime/system_flow.c
    native/src/versions/ps2/runtime/subtask.c
    native/src/versions/ps2/runtime/monitor_queue.c
    "${RECVX_SYSTEM_TASKS}" $<TARGET_OBJECTS:recvx_system_flow_original>)

target_compile_options(recvx_title_state PRIVATE /W4 /WX $<$<COMPILE_LANGUAGE:C>:/std:c11> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)

add_library(recvx_door_present STATIC native/src/platform/pc/modern/app/door_present.cpp)

target_include_directories(recvx_door_present PUBLIC native/include)

target_link_libraries(recvx_door_present PUBLIC recvx_quad recvx_room_resource)

target_compile_options(recvx_door_present PRIVATE /W4 /WX /EHsc)

add_library(recvx_typewriter_present STATIC native/src/platform/pc/modern/app/typewriter_present.cpp)

add_library(recvx_title_present STATIC native/src/platform/pc/modern/app/ps2_title_present.cpp)

target_include_directories(recvx_title_present PUBLIC native/include)

target_link_libraries(recvx_title_present PUBLIC recvx_title_render recvx_ui_text)

target_compile_options(recvx_title_present PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_title_present)

target_include_directories(recvx_typewriter_present PUBLIC native/include)

target_link_libraries(recvx_typewriter_present PUBLIC recvx_quad recvx_title_state recvx_ui_text)

target_compile_options(recvx_typewriter_present PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_typewriter_present)

add_library(recvx_exit_prompt STATIC native/src/platform/pc/modern/app/exit_prompt.cpp)

target_include_directories(recvx_exit_prompt PUBLIC native/include)

target_link_libraries(recvx_exit_prompt PUBLIC recvx_quad recvx_input PRIVATE gdi32 user32)

target_compile_options(recvx_exit_prompt PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_exit_prompt)

add_library(recvx_ps2_title_restart STATIC native/src/platform/pc/modern/app/ps2_title_restart.cpp)

target_include_directories(recvx_ps2_title_restart PUBLIC native/include)

target_link_libraries(recvx_ps2_title_restart PUBLIC recvx_door_present recvx_typewriter_present)

target_compile_options(recvx_ps2_title_restart PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_ps2_title_restart)

target_link_libraries(recvx_native PRIVATE recvx_door_present)

add_library(recvx_room_effect_present STATIC native/src/platform/pc/modern/app/room_effect_present.cpp)

target_include_directories(recvx_room_effect_present PUBLIC native/include)

target_link_libraries(recvx_room_effect_present PUBLIC recvx_quad recvx_title_state PRIVATE recvx_ui_text)

target_compile_options(recvx_room_effect_present PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_native PRIVATE recvx_room_effect_present)

target_link_libraries(recvx_ps2_title_restart PUBLIC recvx_room_effect_present)

add_library(recvx_cnk_packet_present STATIC native/src/platform/pc/modern/app/cnk_packet_present.cpp)
target_include_directories(recvx_cnk_packet_present PUBLIC native/include)
target_link_libraries(recvx_cnk_packet_present PUBLIC recvx_quad recvx_cnk_strip recvx_title_state)
target_compile_options(recvx_cnk_packet_present PRIVATE /W4 /WX /EHsc)
target_link_libraries(recvx_room_effect_present PUBLIC recvx_cnk_strip recvx_cnk_packet_present)

add_library(recvx_room_object_present STATIC native/src/platform/pc/modern/app/room_object_present.cpp)

target_include_directories(recvx_room_object_present PUBLIC native/include)

target_link_libraries(recvx_room_object_present PUBLIC recvx_quad recvx_title_state recvx_cnk_packet_present)

target_compile_options(recvx_room_object_present PRIVATE /W4 /WX /EHsc)

target_compile_definitions(recvx_room_object_present PRIVATE _CRT_SECURE_NO_WARNINGS)

target_link_libraries(recvx_native PRIVATE recvx_room_object_present)

target_link_libraries(recvx_native PRIVATE recvx_title_state)

target_sources(recvx_title_state PRIVATE native/src/versions/ps2/content/movie_runtime.cpp)

target_link_libraries(recvx_title_state PUBLIC recvx_movie_video)

target_compile_definitions(recvx_title_state PRIVATE RECVX_MOVIE_DECODER)

target_compile_definitions(recvx_ps2_title_restart PRIVATE RECVX_MOVIE_DECODER)

target_compile_definitions(recvx_native PRIVATE RECVX_MOVIE_DECODER)

target_link_libraries(recvx_native PRIVATE recvx_expand recvx_room_resource)

target_compile_definitions(recvx_native PRIVATE RECVX_TITLE_STATE)

set_property(TARGET recvx_native APPEND PROPERTY LINK_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/tools/build/write_native_features.cmake")

# Share the reviewed font and notice inventory with the QA bundle.
set(recvx_font_dir "${CMAKE_CURRENT_SOURCE_DIR}/native/resources/fonts")
set(recvx_font_files "${recvx_font_dir}/manifest-runtime.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${recvx_font_files}")
file(READ "${recvx_font_files}" recvx_font_manifest)
string(JSON recvx_font_count LENGTH "${recvx_font_manifest}" files)
math(EXPR recvx_font_last "${recvx_font_count} - 1")
foreach(recvx_font_index RANGE ${recvx_font_last})
  string(JSON recvx_font_name MEMBER "${recvx_font_manifest}" files ${recvx_font_index})
  list(APPEND recvx_font_files "${recvx_font_dir}/${recvx_font_name}")
endforeach()
set_property(TARGET recvx_native APPEND PROPERTY LINK_DEPENDS ${recvx_font_files})

add_custom_command(TARGET recvx_native POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:recvx_native>/fonts"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    ${recvx_font_files} "$<TARGET_FILE_DIR:recvx_native>/fonts"
  VERBATIM)
add_custom_command(TARGET recvx_native POST_BUILD
  COMMAND "${CMAKE_COMMAND}"
  "-DEXECUTABLE=$<TARGET_FILE:recvx_native>"
  "-DTITLE_STATE=${RECVX_BUILD_TITLE_STATE}"
  "-DHAS_DXVK=$<BOOL:${RECVX_HAS_DXVK}>"
  "-DHAS_NGX=$<BOOL:${RECVX_HAS_NGX}>"
  "-DHAS_XESS=$<BOOL:${RECVX_HAS_XESS}>"
  "-DDC_PACK=63b377408f8324862b811e7a5a8b0d4f248d271b5a9391b5fc14418ae40775d3"
  -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/build/write_native_features.cmake"
  VERBATIM)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_triangle.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_triangle.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_triangle.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_triangle_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_triangle_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/hitchk.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_triangle.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_collision.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_triangle.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_hair_motion.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_motion.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_motion.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_chain.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_chain.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_chain.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_install.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_install.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_install.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_reset.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_reset.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_exp.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_exp.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_exp.patch"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_controller.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_controller.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_controller.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_hair_motion_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_hair_motion_source.py tools/generate/make_pad_source.py
    tools/generate/make_title_state.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/objitm.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_hair_motion.inc"
  "${RECVX_WORKSPACE}/source/build/generated/player_hair_chain.inc"
  "${RECVX_WORKSPACE}/source/build/generated/player_hair_install.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_exp.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_controller.inc")
set_property(SOURCE native/src/versions/ps2/runtime/player_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_hair_motion.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_chain.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_install.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_reset.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_exp.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_hair_controller.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_frame_remap.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_frame_remap.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_frame_remap.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_frame_remap_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_frame_remap_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pwksub.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_frame_remap.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_control.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_frame_remap.inc")

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/player_injury.inc"
    "${RECVX_WORKSPACE}/source/build/generated/player_injury.json"
    "${RECVX_WORKSPACE}/source/build/generated/player_injury.patch"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_player_injury_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_player_injury_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/player.c
    deps/sources/recvx-decomp/src/ps2/veronica/prog/pwksub.c deps/sources/recvx-decomp/LICENSE
  VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/player_injury.inc")

set_property(SOURCE native/src/versions/ps2/runtime/player_resource.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/player_injury.inc")

target_sources(recvx_room_resource PRIVATE native/src/versions/ps2/runtime/door_motion.c native/src/versions/ps2/runtime/door_resource.c native/src/versions/ps2/runtime/player_room_attach.c)

add_custom_command(OUTPUT "${RECVX_WORKSPACE}/source/build/generated/door_staircase_source.c"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/make_door_staircase_source.py"
  DEPENDS ${RECVX_SOURCE_INPUT_DEPENDENCIES}
    tools/generate/make_door_staircase_source.py tools/generate/make_pad_source.py
    deps/sources/recvx-decomp/src/ps2/veronica/prog/door.c
    deps/sources/recvx-decomp/include/ps2/veronica/prog/door.h
    deps/sources/recvx-decomp/include/ps2/veronica/prog/types.h VERBATIM)

target_sources(recvx_room_resource PRIVATE "${RECVX_WORKSPACE}/source/build/generated/door_staircase_source.c")

set_source_files_properties("${RECVX_WORKSPACE}/source/build/generated/door_staircase_source.c"
  PROPERTIES COMPILE_OPTIONS "/wd4133;/wd4244")

# This include is consumed by the production actor-morph owner, independently of probes.
target_sources(recvx_actor_graph_room PRIVATE "${RECVX_WORKSPACE}/source/build/generated/actor_morph_source.inc")
set_property(SOURCE native/src/versions/ps2/runtime/actor_morph.c APPEND PROPERTY
  OBJECT_DEPENDS "${RECVX_WORKSPACE}/source/build/generated/actor_morph_source.inc")

# Console teleport (goto): host_console.cpp resolves targets through the
# generated room directory and queues the jump on the monitor. Both targets are
# defined earlier in this file, so this link stays at the end.
target_link_libraries(recvx_input PRIVATE Xinput9_1_0 dinput8 dxguid runtimeobject recvx_host_disc
    PUBLIC recvx_ui_text recvx_room_directory recvx_title_state)
add_dependencies(recvx_input recvx_room_directory)
