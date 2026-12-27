# Matching local decoder SDK; configuration never downloads packages.
set(RECVX_MOVIE_FFMPEG_ROOT "${RECVX_WORKSPACE}/source/sdk/ffmpeg" CACHE PATH "Matching LGPL shared FFmpeg SDK")
foreach(component avcodec avformat avutil swscale)
  if(NOT EXISTS "${RECVX_MOVIE_FFMPEG_ROOT}/include/lib${component}/${component}.h" OR
     NOT EXISTS "${RECVX_MOVIE_FFMPEG_ROOT}/lib/${component}.lib")
    message(FATAL_ERROR "Missing matching decoder SDK component: ${component}; see deps/manifests/runtime-packages.json")
  endif()
endforeach()
add_library(recvx_movie_video STATIC native/src/platform/pc/modern/video/movie_video.cpp native/src/versions/ps2/content/movie_prepare.cpp native/src/platform/pc/modern/video/movie_color.cpp)

target_include_directories(recvx_movie_video PUBLIC native/include/host/disc native/include/platform/pc/modern/video native/include/versions/ps2/content)

target_include_directories(recvx_movie_video SYSTEM PRIVATE "${RECVX_MOVIE_FFMPEG_ROOT}/include")

target_compile_features(recvx_movie_video PUBLIC cxx_std_17)

target_compile_options(recvx_movie_video PRIVATE /W4 /WX /EHsc)

target_link_libraries(recvx_movie_video PUBLIC recvx_movie_pss recvx_audio_output recvx_content)

foreach(component avcodec avformat avutil swscale)
  target_link_libraries(recvx_movie_video PRIVATE "${RECVX_MOVIE_FFMPEG_ROOT}/lib/${component}.lib")
endforeach()
function(recvx_deploy_movie_ffmpeg target)
  set(receipt "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../deps/manifests/movie_ffmpeg_recovery.json")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${receipt}")
  file(READ "${receipt}" sdk)
  foreach(component avcodec avformat avutil swresample swscale)
    string(JSON version GET "${sdk}" libraries "${component}")
    string(REGEX MATCH "^[0-9]+" major "${version}")
    set(dll "${component}-${major}")
    if(NOT EXISTS "${RECVX_MOVIE_FFMPEG_ROOT}/bin/${dll}.dll")
      message(FATAL_ERROR "Missing matching decoder runtime: ${dll}")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD COMMAND "${CMAKE_COMMAND}" -E
      copy_if_different "${RECVX_MOVIE_FFMPEG_ROOT}/bin/${dll}.dll" "$<TARGET_FILE_DIR:${target}>" VERBATIM)
  endforeach()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${RECVX_MOVIE_FFMPEG_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:${target}>/FFmpeg-LGPL-3.0.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${RECVX_MOVIE_FFMPEG_ROOT}/recvx-sdk-receipt.json" "$<TARGET_FILE_DIR:${target}>/FFmpeg-SDK-RECEIPT.json"
    VERBATIM)
endfunction()
