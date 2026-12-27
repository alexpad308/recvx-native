# Native audio production libraries only.

add_library(recvx_ps2_sound_cpu STATIC
  native/src/versions/ps2/content/sound_sequence.c
  native/src/versions/ps2/content/sound_clock.c
  native/src/versions/ps2/content/sound_midi_clock.c
  native/src/versions/ps2/content/sound_midi_scheduler.c
  native/src/versions/ps2/content/sound_midi_source_scheduler.c
  native/src/versions/ps2/content/sound_program.c
  native/src/versions/ps2/content/sound_voice_pool.c
  native/src/versions/ps2/content/sound_lfo.c
  native/src/versions/ps2/content/sound_voice_tick.c
  native/src/versions/ps2/content/sound_voice_init.c
  native/src/versions/ps2/content/sound_voice_owner.c
  native/src/versions/ps2/content/sound_adpcm.c
  native/src/versions/ps2/content/sound_midi_volume.c
  native/src/versions/ps2/content/sound_driver_groups.c
  native/src/versions/ps2/content/sound_reverb.c
)

target_compile_options(recvx_ps2_sound_cpu PRIVATE /W4 /WX /std:c11)

add_library(recvx_host_disc STATIC
  native/src/host/disc/disc.c
  native/src/host/disc/directory.c
  native/src/host/disc/hash.c)

target_link_libraries(recvx_host_disc PUBLIC recvx_host_archive PRIVATE bcrypt)

target_include_directories(recvx_host_disc PUBLIC native/include)

target_compile_options(recvx_host_disc PRIVATE /W4 /WX /std:c11)

target_compile_definitions(recvx_host_disc PRIVATE _CRT_SECURE_NO_WARNINGS)

add_library(recvx_content STATIC native/src/versions/ps2/content/texture.c native/src/versions/ps2/content/baseline.c native/src/versions/ps2/content/sound_timer.c)

target_link_libraries(recvx_content PUBLIC recvx_ps2_sound_cpu recvx_host_disc)

target_include_directories(recvx_content PUBLIC native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content)

target_compile_options(recvx_content PRIVATE /W4 /WX /std:c11)

target_compile_definitions(recvx_content PRIVATE _CRT_SECURE_NO_WARNINGS)

add_library(recvx_ps2_midi_cpu STATIC
  native/src/versions/ps2/audio/sound_envelope.cpp
  native/src/versions/ps2/audio/sound_interpolation.cpp
  native/src/versions/ps2/audio/sampled_voice.cpp
  native/src/versions/ps2/audio/sampled_output.cpp
  native/src/versions/ps2/audio/sampled_owner.cpp
  native/src/versions/ps2/audio/midi_host_session.cpp
  native/src/versions/ps2/audio/midi_host_driver.cpp
  native/src/versions/ps2/audio/midi_host_driver_c.cpp
  native/src/versions/ps2/audio/midi_port.c
  native/src/versions/ps2/audio/midi_effect_bus.cpp
  native/src/versions/ps2/audio/spu2_reverb.cpp
)

target_link_libraries(recvx_ps2_midi_cpu PUBLIC recvx_ps2_sound_cpu)

target_compile_features(recvx_ps2_midi_cpu PUBLIC cxx_std_17)

target_compile_options(recvx_ps2_midi_cpu PRIVATE /W4 /WX /EHsc)

set_source_files_properties(native/src/versions/ps2/audio/midi_port.c PROPERTIES COMPILE_OPTIONS /std:c11)

add_library(recvx_sound_bank STATIC native/src/versions/ps2/content/sound_bank.cpp native/src/versions/ps2/audio/system_voice.cpp native/src/versions/ps2/audio/shot_bank.cpp)

target_link_libraries(recvx_sound_bank PUBLIC recvx_ps2_midi_cpu)

target_link_libraries(recvx_sound_bank PUBLIC recvx_content)

target_compile_features(recvx_sound_bank PUBLIC cxx_std_17)

target_compile_options(recvx_sound_bank PRIVATE /W4 /WX /EHsc)

add_library(recvx_audio_output STATIC native/src/platform/pc/modern/audio/xaudio_voice.cpp)

add_library(recvx_audio_period_service STATIC native/src/platform/pc/common/audio/period_service.cpp)

target_compile_features(recvx_audio_period_service PUBLIC cxx_std_17)

target_compile_options(recvx_audio_period_service PRIVATE /W4 /WX /EHsc)

target_include_directories(recvx_audio_output PUBLIC native/include/platform/pc/modern/audio)

target_compile_features(recvx_audio_output PUBLIC cxx_std_17)

target_compile_options(recvx_audio_output PRIVATE /W4 /WX /EHsc)

target_compile_definitions(recvx_audio_output PRIVATE NOMINMAX)

target_link_libraries(recvx_audio_output PRIVATE xaudio2 ole32)

add_library(recvx_stereo_pcm_output STATIC native/src/platform/pc/modern/audio/stereo_pcm_output.cpp)

target_link_libraries(recvx_stereo_pcm_output PUBLIC recvx_audio_output)

target_compile_features(recvx_stereo_pcm_output PUBLIC cxx_std_17)

target_compile_options(recvx_stereo_pcm_output PRIVATE /W4 /WX /EHsc)

add_library(recvx_midi_pcm_adapter STATIC native/src/versions/ps2/audio/midi_pcm_adapter.cpp)

target_compile_features(recvx_midi_pcm_adapter PUBLIC cxx_std_17)

target_compile_options(recvx_midi_pcm_adapter PRIVATE /W4 /WX /EHsc)
