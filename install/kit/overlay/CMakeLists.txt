cmake_minimum_required(VERSION 3.20)
project(driver_recomp LANGUAGES C CXX)

set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH
    "Path to psxrecomp")

# --- Opt-in product surfaces (OFF by default in the framework) -------------
# Scaffold prompts / flags fill these. Without recomp-ui, PSX_RECOMP_UI is OFF.
# Setup-host CI requires WIZARD_CMAKE_BLOCK / ENABLE_SETUP_WIZARD (FORCE_SETUP_HOST
# alone does not open first-run / Generate & rebuild).
# recomp-ui submodule present (PSX_RECOMP_UI defaults ON).
# Full netplay UI — enable after adding recomp-ui + testing:
# if(EXISTS "${PSXRECOMP_ROOT}/lib/recomp-net/CMakeLists.txt")
#     set(PSX_NETPLAY ON CACHE BOOL "…" FORCE)
# endif()
set(PSX_SETUP_WIZARD ON CACHE BOOL
    "Advertise first-run setup wizard + Generate & rebuild in recomp-ui" FORCE)
# Local (driver.personal): keep the TCP debug server + heartbeat in Release.
set(PSX_DEBUG_TOOLS ON CACHE BOOL "TCP debug server + heartbeat" FORCE)
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

# driver_personal C781 (#298): generated PGXP_* hooks behind one runtime word (pgxp_hooks.h)
add_compile_definitions(PSX_C781_HOOKS=1)

psxrecomp_add_game_runtime(psx-runtime
    # ENABLE_NETPLAY_IF_PRESENT
    # NETPLAY_LOBBY_URL "ws://netplay.retcomm.net:8765"
    ENABLE_SETUP_WIZARD
    WINDOW_TITLE "Driver Recompiled"
    EXE_NAME "Driver_Recompiled"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 1
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    GEN_MARKER "generated/SLUS_008.42_dispatch.c"
    GEN_FULL_GLOB "generated/SLUS_008.42_full_*.c"
    CODEGEN_SETUP_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/codegen_setup.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/driver_personal.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/driver_gameplay.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/driver_chicago.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/chicago/c129/c129_plugin.cpp"   # C129: D2 civ-AI core (host-side)
        "${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/chicago/c204/c204_plugin.c"     # C204: on foot (Driver 2 Tanner rules core + Driver 1 binding)
)

# Stage runtime configs next to the exe for direct build/ launches. Only copy
# files that exist — never fail POST_BUILD when game_options.toml is absent.
foreach(_PSX_RUNTIME_CONFIG game.toml game_options.toml)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}")
        add_custom_command(TARGET psx-runtime POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}"
                "$<TARGET_FILE_DIR:psx-runtime>/${_PSX_RUNTIME_CONFIG}"
            COMMENT "Staging ${_PSX_RUNTIME_CONFIG}"
            VERBATIM)
    endif()
endforeach()

# Local (driver.personal): stage game-owned mod packages after the framework's
# catalog (which clears mods/packages first).
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded/packages"
        "$<TARGET_FILE_DIR:psx-runtime>/mods/packages"
    COMMENT "Staging game-owned mod packages"
    VERBATIM)
# C204 (Infrastructure #28): build-only manifest features (driver_personal/manifest_overlay/<package>/<version>/*.toml,
# e.g. the 'on-foot' Mods option) appended to the staged manifests; mods/preloaded stays untouched.
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DOVERLAY_DIR=${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/manifest_overlay
        -DPACKAGES_DIR=$<TARGET_FILE_DIR:psx-runtime>/mods/packages
        -P ${CMAKE_CURRENT_SOURCE_DIR}/driver_personal/manifest_overlay.cmake
    COMMENT "Applying driver_personal manifest overlays"
    VERBATIM)
