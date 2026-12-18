set(_afo_port_args
  TITLE "Alien Front Online"
  OUTPUT_NAME alien-front-recomp
  SOURCES
    ${PROJECT_SOURCE_DIR}/src/alienfront.cpp
    ${PROJECT_SOURCE_DIR}/src/net_hooks.cpp
)

# Optional branding and frontend assets owned by launcher-ui; guarded so configure remains valid
# even if generated concurrently before assets land.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
  list(APPEND _afo_port_args ICON "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.ico")
  list(APPEND _afo_port_args ICON_ICO "${CMAKE_CURRENT_SOURCE_DIR}/icon.ico")
endif()
if(IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/launcher")
  list(APPEND _afo_port_args LAUNCHER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/launcher")
endif()

dreamcomp_add_port(alienfront ${_afo_port_args})

if(TARGET alienfront_boot AND WIN32)
  target_link_libraries(alienfront_boot PRIVATE ws2_32)
endif()
