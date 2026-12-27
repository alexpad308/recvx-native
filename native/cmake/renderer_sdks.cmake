# Optional renderer SDK acquisition stays explicit; configure only consumes local files.
# Runtime-only DXVK is kept away from system DLL names and loader search paths.
set(RECVX_DXVK_ROOT "${RECVX_WORKSPACE}/source/sdk/dxvk" CACHE PATH "Optional isolated x64 DXVK runtime")
set(RECVX_HAS_DXVK FALSE)
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${RECVX_DXVK_ROOT}/rv11.dll")
  foreach(RECVX_DXVK_FILE IN ITEMS rv11.dll rvgi.dll LICENSE recvx-dxvk-receipt.json)
    if(NOT EXISTS "${RECVX_DXVK_ROOT}/${RECVX_DXVK_FILE}")
      message(FATAL_ERROR "Incomplete isolated DXVK: ${RECVX_DXVK_FILE}; see deps/manifests/runtime-packages.json")
    endif()
  endforeach()
  file(SHA256 "${RECVX_DXVK_ROOT}/rv11.dll" RECVX_DXVK_D3D11_HASH)
  file(SHA256 "${RECVX_DXVK_ROOT}/rvgi.dll" RECVX_DXVK_DXGI_HASH)
  if(NOT RECVX_DXVK_D3D11_HASH STREQUAL "c9b2136c759d50899252b8313b107e0483f09587219284301be6d328f6d79729" OR
     NOT RECVX_DXVK_DXGI_HASH STREQUAL "eeada6e931a810333c8888dc7eea7195c7ed735ec8f7cebbbbb9ff6eac26e401")
    message(FATAL_ERROR "Isolated DXVK runtime hash mismatch; see deps/manifests/runtime-packages.json")
  endif()
  set(RECVX_HAS_DXVK TRUE)
endif()
set(RECVX_VULKAN_HEADERS_ROOT "${RECVX_WORKSPACE}/source/sdk/vulkan-headers" CACHE PATH "Optional Vulkan headers for native vendor bridge")

# No network access during configure/build. SDK downloads are explicit tools.
set(RECVX_AA_GENERATED "${RECVX_WORKSPACE}/source/build/generated/aa")
file(MAKE_DIRECTORY "${RECVX_AA_GENERATED}")
add_custom_command(OUTPUT "${RECVX_AA_GENERATED}/recvx_fsr_shader.h"
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DOUTPUT=${RECVX_AA_GENERATED}/recvx_fsr_shader.h"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate/embed_fsr1.cmake"
  DEPENDS tools/generate/embed_fsr1.cmake
    native/shaders/fsr1.hlsl
    deps/sources/fidelityfx-fsr1/ffx_a.h deps/sources/fidelityfx-fsr1/ffx_fsr1.h)
target_sources(recvx_quad PRIVATE "${RECVX_AA_GENERATED}/recvx_fsr_shader.h")
target_include_directories(recvx_quad PRIVATE "${RECVX_AA_GENERATED}")
set(RECVX_NGX_SDK_ROOT "${RECVX_WORKSPACE}/source/sdk/nvidia-dlss" CACHE PATH "Optional NVIDIA DLSS SDK (x64)")
set(RECVX_XESS_SDK_ROOT "${RECVX_WORKSPACE}/source/sdk/intel-xess" CACHE PATH "Optional Intel XeSS SDK (x64)")
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${RECVX_NGX_SDK_ROOT}/include/nvsdk_ngx.h")
  foreach(FILE IN ITEMS lib/Windows_x86_64/x64/nvsdk_ngx_d.lib
      lib/Windows_x86_64/x64/nvsdk_ngx_d_dbg.lib lib/Windows_x86_64/rel/nvngx_dlss.dll LICENSE.txt)
    if(NOT EXISTS "${RECVX_NGX_SDK_ROOT}/${FILE}")
      message(FATAL_ERROR "Incomplete NGX SDK: ${FILE}")
    endif()
  endforeach()
  target_compile_definitions(recvx_quad PRIVATE RECVX_NGX)
  target_include_directories(recvx_quad SYSTEM PRIVATE "${RECVX_NGX_SDK_ROOT}/include")
  target_link_libraries(recvx_quad PRIVATE
    debug "${RECVX_NGX_SDK_ROOT}/lib/Windows_x86_64/x64/nvsdk_ngx_d_dbg.lib"
    optimized "${RECVX_NGX_SDK_ROOT}/lib/Windows_x86_64/x64/nvsdk_ngx_d.lib")
  set(RECVX_HAS_NGX TRUE)
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${RECVX_XESS_SDK_ROOT}/inc/xess/xess_d3d11.h")
  foreach(FILE IN ITEMS lib/libxess_dx11.lib lib/libxess.lib bin/libxess.dll bin/libxess_dx11.dll LICENSE.txt third-party-programs.txt)
    if(NOT EXISTS "${RECVX_XESS_SDK_ROOT}/${FILE}")
      message(FATAL_ERROR "Incomplete XeSS SDK: ${FILE}")
    endif()
  endforeach()
  target_compile_definitions(recvx_quad PRIVATE RECVX_XESS)
  target_include_directories(recvx_quad SYSTEM PRIVATE "${RECVX_XESS_SDK_ROOT}/inc")
  target_link_libraries(recvx_quad PRIVATE "${RECVX_XESS_SDK_ROOT}/lib/libxess_dx11.lib" "${RECVX_XESS_SDK_ROOT}/lib/libxess.lib" delayimp)
  # Other AA modes remain launchable when an optional XeSS DLL is absent.
  target_link_options(recvx_quad INTERFACE /DELAYLOAD:libxess.dll /DELAYLOAD:libxess_dx11.dll)
  set(RECVX_HAS_XESS TRUE)
endif()

if((RECVX_HAS_NGX OR RECVX_HAS_XESS) AND EXISTS "${RECVX_VULKAN_HEADERS_ROOT}/include/vulkan/vulkan.h")
  target_compile_definitions(recvx_quad PRIVATE RECVX_VULKAN_TEMPORAL)
  target_include_directories(recvx_quad SYSTEM PRIVATE "${RECVX_VULKAN_HEADERS_ROOT}/include")
endif()

