# Release hardening shared by every plugin target (see shared/rba/README.md, "Protection").
#
#   include(<repo>/shared/rba/Hardening.cmake)
#   rba_harden(MyPlugin)
#
# Release builds for the website must be configured with -DRBA_RELEASE_BUILD=ON. That turns on the
# macOS code-signature self-check in rba::Guard (so only build bundles that will be signed with the
# Developer ID) and strips local symbol names, which makes the binary harder to read.
option(RBA_RELEASE_BUILD "Website release build: signature self-check + stripped symbols" OFF)

function(rba_harden target)
    target_compile_definitions(${target} PUBLIC RBA_RELEASE_BUILD=$<BOOL:${RBA_RELEASE_BUILD}>)
    if(RBA_RELEASE_BUILD AND APPLE)
        target_link_options(${target} PUBLIC -Wl,-x -Wl,-dead_strip)
    elseif(RBA_RELEASE_BUILD AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
        target_link_options(${target} PUBLIC -s)
    endif()
endfunction()
