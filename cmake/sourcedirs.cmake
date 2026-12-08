# maestro's source folders (the user, 2026-12-06: "organiza o dir do maestro
# em arvore como owl"), as OwlView's cmake/sourcedirs.cmake: each file lives
# in the folder of its role, and every folder that holds sources is an
# include directory, by its whole path. The #include "x.h" lines stay flat,
# as they were; a flat include finds the first x.h along these folders, so
# no two headers may share a name: maestro_source_dirs() refuses the
# configure when two do, and when a folder under src/ holds headers without
# being listed here.
#
# maestro_source_dirs(<out var> <src dir>): the list, for maestro_core's
# include directories (CMakeLists.txt; PUBLIC, so every target and the tests
# get it).
function(maestro_source_dirs out src)
  cmake_path(ABSOLUTE_PATH src NORMALIZE OUTPUT_VARIABLE src)
  string(REGEX REPLACE "/$" "" src "${src}")
  set(dirs
      ${src}          # main.cpp, PCH.h (<PCH.h>), tls_align.cpp
      ${src}/core     # what everything uses: MaestroBase, the attributes,
                      # the Runner, the host, the settings, the jobs
      ${src}/stl      # ::stl, the OwlView's too: HDelegate (a call without
                      # the heap) and HTalk (signals and slots on it)
      ${src}/app      # the program: Maestro, the command line, the session,
                      # the queries, maestro test, self and mcp
      ${src}/run      # a build's run: the front, the worker, its log, tail
                      # and stop
      ${src}/project  # the project built: where it is, its presets, the
                      # targets, the packages, build/'s layout and cleanup
      ${src}/steps    # the build's steps (the *Step classes)
      ${src}/checks   # the lint step: the C++ checks and clang's AST dump
      ${src}/phone    # the phone: adb and rish, the boost, the device steps
      ${src}/ui       # the terminal: the menu, its model, the questions and
                      # the spinner, the run's view and colors
  )

  # Every folder with headers is listed (src/ts is its own: the TypeScript
  # that runs on Node).
  file(GLOB_RECURSE headers LIST_DIRECTORIES false "${src}/*.h")
  set(seen)
  set(duplicates)
  foreach(header IN LISTS headers)
    cmake_path(GET header PARENT_PATH folder)
    string(FIND "${folder}/" "${src}/ts/" in_ts)
    if(in_ts EQUAL 0)
      continue()
    endif()
    list(FIND dirs "${folder}" listed)
    if(listed EQUAL -1)
      message(FATAL_ERROR "${header}: its folder is not in "
              "cmake/sourcedirs.cmake (a new folder of src/ goes there)")
    endif()
    cmake_path(GET header FILENAME name)
    list(FIND seen "${name}" at)
    if(at GREATER -1)
      list(APPEND duplicates "${name}")
    endif()
    list(APPEND seen "${name}")
  endforeach()
  if(duplicates)
    list(REMOVE_DUPLICATES duplicates)
    set(where)
    foreach(name IN LISTS duplicates)
      foreach(header IN LISTS headers)
        cmake_path(GET header FILENAME other)
        if(other STREQUAL name)
          string(APPEND where "\n  ${header}")
        endif()
      endforeach()
    endforeach()
    message(FATAL_ERROR "Two headers of src/ share a name, which the flat "
            "#include can't tell apart:${where}")
  endif()

  set(${out} ${dirs} PARENT_SCOPE)
endfunction()
