if(NOT DEFINED EXECUTABLE OR NOT DEFINED TITLE_STATE)
  message(FATAL_ERROR "EXECUTABLE and TITLE_STATE are required")
endif()

# Mark Title-enabled builds beside the executable in its staging directory.
if(TITLE_STATE)
  foreach(backend IN ITEMS DXVK NGX XESS)
    if(NOT "${HAS_${backend}}" MATCHES "^[01]$")
      message(FATAL_ERROR "Expected 0 or 1 for HAS_${backend}")
    endif()
  endforeach()
  get_filename_component(BIN_DIR "${EXECUTABLE}" DIRECTORY)
  get_filename_component(BIN_NAME "${EXECUTABLE}" NAME_WE)
  file(SHA256 "${EXECUTABLE}" EXECUTABLE_SHA256)
  file(WRITE "${BIN_DIR}/${BIN_NAME}.features"
    "executable=${BIN_NAME}\ntitle_state=ON\nformat=1\nhd_textures=HDTXUS01\ndxvk=${HAS_DXVK}\nngx=${HAS_NGX}\nxess=${HAS_XESS}\ndc_pack=${DC_PACK}\nsha256=${EXECUTABLE_SHA256}\n")
endif()
