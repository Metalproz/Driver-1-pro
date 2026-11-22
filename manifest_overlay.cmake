# C204 (Infrastructure #28, 06.11.): build-side manifest overlay. Every build copies mods/preloaded/packages over the build's
# mods/packages (CMakeLists POST_BUILD), which dropped features that live only in a build's manifest (the 'on-foot' option).
# Agents must not write mods/preloaded, so the build itself appends each overlay block to the built manifest:
#   cmake -DOVERLAY_DIR=<driver_personal/manifest_overlay> -DPACKAGES_DIR=<build>/mods/packages -P manifest_overlay.cmake
# Overlay files: <package>/<version>/<name>.toml, first line '# overlay-absent: <text>': the block is appended only when the
# built manifest does not contain <text> yet (idempotent; a manifest that already has the feature is left alone).
if(NOT OVERLAY_DIR OR NOT PACKAGES_DIR)
    message(FATAL_ERROR "manifest_overlay: OVERLAY_DIR and PACKAGES_DIR are required")
endif()
# C224 (Infrastructure #55, 07.11.): <package>/<version>/manifest.replace.toml = the WHOLE manifest of that package for this
# build (the Mods cleanup rewrote driver.personal: groups, plain texts, Skip Intro, no 'Start at City Select', on foot moved
# into Driver 1 Pro). It replaces the staged copy of mods/preloaded's manifest first; the appends below then see it.
file(GLOB_RECURSE _replacements RELATIVE "${OVERLAY_DIR}" "${OVERLAY_DIR}/*.replace.toml")
foreach(_rel IN LISTS _replacements)
    get_filename_component(_ver_dir "${_rel}" DIRECTORY)
    if(NOT IS_DIRECTORY "${PACKAGES_DIR}/${_ver_dir}")
        message(STATUS "manifest_overlay: ${_rel}: no ${PACKAGES_DIR}/${_ver_dir}, skipped")
        continue()
    endif()
    configure_file("${OVERLAY_DIR}/${_rel}" "${PACKAGES_DIR}/${_ver_dir}/manifest.toml" COPYONLY)
    message(STATUS "manifest_overlay: ${_ver_dir} = ${_rel}")
endforeach()
# C224 r2 (Infrastructure #55, user 07.11. Q95 / Q96): <package-id>.remove = that staged package is taken out of this
# build's Mods page (CD Speed hidden, Bezel Artwork removed). A state that still names it is harmless: the resolver only
# walks installed packages, so the feature is simply off (CD Speed = normal drive speed). Build-time switch: CHI_C224=0 in
# the build's environment keeps them.
file(GLOB _removals RELATIVE "${OVERLAY_DIR}" "${OVERLAY_DIR}/*.remove")
foreach(_rel IN LISTS _removals)
    string(REGEX REPLACE "[.]remove$" "" _pkg "${_rel}")
    if("$ENV{CHI_C224}" STREQUAL "0")
        message(STATUS "manifest_overlay: CHI_C224=0, ${_pkg} kept")
    elseif(IS_DIRECTORY "${PACKAGES_DIR}/${_pkg}")
        file(REMOVE_RECURSE "${PACKAGES_DIR}/${_pkg}")
        message(STATUS "manifest_overlay: ${_pkg} removed")
    endif()
endforeach()
file(GLOB_RECURSE _overlays RELATIVE "${OVERLAY_DIR}" "${OVERLAY_DIR}/*.toml")
list(FILTER _overlays EXCLUDE REGEX "[.]replace[.]toml$")
foreach(_rel IN LISTS _overlays)
    get_filename_component(_ver_dir "${_rel}" DIRECTORY)            # <package>/<version>
    set(_manifest "${PACKAGES_DIR}/${_ver_dir}/manifest.toml")
    if(NOT EXISTS "${_manifest}")
        message(STATUS "manifest_overlay: ${_rel}: no ${_manifest}, skipped")
        continue()
    endif()
    file(STRINGS "${OVERLAY_DIR}/${_rel}" _first LIMIT_COUNT 1)
    string(REGEX REPLACE "^# overlay-absent: " "" _key "${_first}")
    if(_key STREQUAL _first OR _key STREQUAL "")
        message(WARNING "manifest_overlay: ${_rel} lacks its '# overlay-absent: ' first line, skipped")
        continue()
    endif()
    file(READ "${_manifest}" _text)
    string(FIND "${_text}" "${_key}" _at)
    if(_at GREATER -1)
        message(STATUS "manifest_overlay: ${_ver_dir} already has ${_key}")
        continue()
    endif()
    file(READ "${OVERLAY_DIR}/${_rel}" _block)
    file(APPEND "${_manifest}" "\n${_block}")
    message(STATUS "manifest_overlay: ${_ver_dir} += ${_rel}")
endforeach()
