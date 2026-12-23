# GitTag stays the upstream release: the update check and the online server compare it
set(GENERALS_GIT_OVERRIDE_TAG "1.5.1")
# Release name for the menus: the newest fork release tag on this commit
set(_fork_git "${GIT_EXECUTABLE}")
if(NOT _fork_git)
    set(_fork_git git)
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/.git-release-tags")
    # Written by build-linux-flatpak.sh, because the Flatpak build runs in a sandbox
    file(READ "${CMAKE_CURRENT_LIST_DIR}/.git-release-tags" GENERALS_GIT_OVERRIDE_RELEASE_NAME)
else()
    execute_process(COMMAND "${_fork_git}" tag --points-at HEAD --list "*-bluejanis-*" "*-crossplay-*" --sort=-v:refname
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
        OUTPUT_VARIABLE GENERALS_GIT_OVERRIDE_RELEASE_NAME OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    # GeneralsX @bugfix ClaudeCode 21/12/2026 A local build with uncommitted changes, or of a commit
    # after the last release, is a preview of the next release: "<next>-preview" carries no date, so it
    # never updates itself to the official release, and it no longer shows the previous release's number.
    execute_process(COMMAND "${_fork_git}" status --porcelain --untracked-files=no
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
        OUTPUT_VARIABLE _fork_changes RESULT_VARIABLE _fork_status OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_fork_status EQUAL 0)
        if(_fork_changes STREQUAL "")
            set(GENERALS_GIT_OVERRIDE_IS_DIRTY "false")
        else()
            set(GENERALS_GIT_OVERRIDE_IS_DIRTY "true")
        endif()
    endif()
    if(GENERALS_GIT_OVERRIDE_RELEASE_NAME STREQUAL "" OR GENERALS_GIT_OVERRIDE_IS_DIRTY STREQUAL "true")
        execute_process(COMMAND "${_fork_git}" describe --tags --abbrev=0 --match "*-bluejanis-*" --match "*-crossplay-*" HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
            OUTPUT_VARIABLE _fork_last OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        set(GENERALS_GIT_OVERRIDE_RELEASE_NAME "")
        if(_fork_last MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)-")
            math(EXPR _fork_next_patch "${CMAKE_MATCH_3} + 1")
            set(GENERALS_GIT_OVERRIDE_RELEASE_NAME "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${_fork_next_patch}-preview")
        endif()
    endif()
endif()
string(REGEX REPLACE "\n.*" "" GENERALS_GIT_OVERRIDE_RELEASE_NAME "${GENERALS_GIT_OVERRIDE_RELEASE_NAME}")
if(GENERALS_GIT_OVERRIDE_RELEASE_NAME STREQUAL "")
    set(GENERALS_GIT_OVERRIDE_RELEASE_NAME "0.0.0-dev")
endif()
string(REGEX MATCH "^[0-9.]+" GENERALS_GIT_OVERRIDE_RELEASE_VERSION "${GENERALS_GIT_OVERRIDE_RELEASE_NAME}")
# Empty for builds that are not a release
string(REGEX MATCH "[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]" GENERALS_GIT_OVERRIDE_RELEASE_DATE "${GENERALS_GIT_OVERRIDE_RELEASE_NAME}")
set(GENERALS_GIT_OVERRIDE_AUTHOR "Bluejanis")
