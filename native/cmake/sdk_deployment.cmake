# SDK runtimes follow the actual executable output directories, including title variants.
foreach(RECVX_AA_EXECUTABLE IN ITEMS recvx_native)
  if(TARGET ${RECVX_AA_EXECUTABLE})
    if(RECVX_HAS_DXVK)
      add_custom_command(TARGET ${RECVX_AA_EXECUTABLE} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/render-backends/dxvk"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_DXVK_ROOT}/rv11.dll" "${RECVX_DXVK_ROOT}/rvgi.dll"
          "${RECVX_DXVK_ROOT}/LICENSE" "${RECVX_DXVK_ROOT}/recvx-dxvk-receipt.json"
          "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/render-backends/dxvk" VERBATIM)
    endif()
    if(RECVX_HAS_NGX)
      add_custom_command(TARGET ${RECVX_AA_EXECUTABLE} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_NGX_SDK_ROOT}/lib/Windows_x86_64/rel/nvngx_dlss.dll" "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_NGX_SDK_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/NVIDIA-DLSS-LICENSE.txt" VERBATIM)
    endif()
    if(RECVX_HAS_XESS)
      add_custom_command(TARGET ${RECVX_AA_EXECUTABLE} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_XESS_SDK_ROOT}/bin/libxess.dll" "${RECVX_XESS_SDK_ROOT}/bin/libxess_dx11.dll" "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_XESS_SDK_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/Intel-XeSS-LICENSE.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${RECVX_XESS_SDK_ROOT}/third-party-programs.txt" "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/Intel-XeSS-THIRD-PARTY.txt" VERBATIM)
    endif()
    add_custom_command(TARGET ${RECVX_AA_EXECUTABLE} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/deps/sources/fidelityfx-fsr1/LICENSE.txt"
        "$<TARGET_FILE_DIR:${RECVX_AA_EXECUTABLE}>/AMD-FSR1-LICENSE.txt" VERBATIM)
  endif()
endforeach()

recvx_deploy_movie_ffmpeg(recvx_native)
