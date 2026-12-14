# XEXRecomp guest modules only. Requires the user's private generated sources.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "Linux x86-64 and Clang are required for the Crackdown guest modules")
endif()
get_filename_component(crackdown_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CRACKDOWN_DISC_SOURCE "${crackdown_root}/generated/game" CACHE PATH "Disc guest source")
set(CRACKDOWN_TU6_SOURCE "${crackdown_root}/out/tests/tu6-map/guest" CACHE PATH "TU6 guest source")
set(CRACKDOWN_GUEST_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}" CACHE PATH "ELF guest output directory")

function(crackdown_guest target name source entry update)
    set(mapping "${source}/ppc_func_mapping.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mapping}")
    file(STRINGS "${mapping}" identity REGEX "^const (uint32_t PPCEntryPoint|char PPCUpdate)")
    if(NOT "const uint32_t PPCEntryPoint = ${entry}u;" IN_LIST identity OR
       NOT "const char PPCUpdate[] = \"${update}\";" IN_LIST identity)
        message(FATAL_ERROR "Unexpected XEXRecomp entry point or update in ${mapping}: ${identity}")
    endif()
    set(parts "${mapping}")
    foreach(part RANGE 0 127)
        list(APPEND parts "${source}/ppc_recomp.${part}.cpp")
    endforeach()
    add_library(${target} SHARED ${parts})
    set_target_properties(${target} PROPERTIES PREFIX "" OUTPUT_NAME "${name}" DISABLE_PRECOMPILE_HEADERS OFF
        LIBRARY_OUTPUT_DIRECTORY "${CRACKDOWN_GUEST_OUTPUT}" CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    target_include_directories(${target} PRIVATE "${crackdown_root}/sdk/runtime" "${source}")
    target_precompile_headers(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest/exports.h"
        "${source}/ppc_recomp_shared.h")
    target_compile_options(${target} PRIVATE -O2 -march=x86-64-v2 -ffp-contract=off
        -fno-math-errno -fno-strict-aliasing -fno-exceptions -fno-rtti -Wno-unused-value)
    target_link_options(${target} PRIVATE -fuse-ld=lld-22)
endfunction()
crackdown_guest(crackdown_disc Crackdown "${CRACKDOWN_DISC_SOURCE}" 0x82745DA8 "")
crackdown_guest(crackdown_tu6 Crackdown.update "${CRACKDOWN_TU6_SOURCE}" 0x827CF278 e50e6ae5019b7b5bbf9a17837d3c814f8defae22)
