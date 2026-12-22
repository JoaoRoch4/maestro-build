# maestro's unity blocks (the user, 2026-12-06: "depois organiza um unity
# build"), as OwlView's cmake/unity.cmake, without its Python: maestro is all
# C++ since 2026-12-05, so the packing is CMake's own.
#
# A block compiles its sources as one file (CMake's UNITY_BUILD_MODE GROUP):
# the headers they share are parsed once, on top of the target's PCH, and the
# templates they instantiate alike (reflect-cpp, fmt, FTXUI) are compiled once.
# On the phone that beats compiling the files one by one, even when an edit
# recompiles its whole block.
#
# maestro_unity() packs each target's .cpp files at configure time, in path
# order, folder by folder (a block never mixes two folders of src/, so a block
# is a part of one role), into blocks of at most MAESTRO_UNITY_BYTES bytes and
# MAESTRO_UNITY_MEMBERS files, OwlView's budget. A file at or past the budget
# compiles alone, and so does one whose block would hold it only.
# <build>/unity-blocks.txt lists the blocks.
#
# The files of a block are one translation unit, so their file-local names
# (anonymous namespaces, statics, constexpr variables, using-aliases at
# namespace scope) must differ within a folder: two alike stop the build with
# a redefinition, or a call that turned ambiguous. Rename one (gradlestep.cpp's
# timed_step and buildview.cpp's text_maybe_colored were step and text_in,
# like cmakestep.cpp's and linecolor.cpp's). A #define or a using namespace in
# a .cpp would leak into the next files of its block: there are none.
#
# A member is not in CMake's compile_commands.json, which lists the block's
# unity_*.cxx instead; clangd infers a member's command from those (every file
# of a target has the same flags), with no database of its own.
#
# -DMAESTRO_UNITY=OFF compiles every source alone again. The tests are never
# in blocks: their helpers (Argv, FakeRunner, OnLine...) repeat from file to
# file.
option(MAESTRO_UNITY "Compile maestro's sources in unity blocks" ON)
set(MAESTRO_UNITY_BYTES 32768 CACHE STRING
    "Most bytes of C++ source in a unity block")
set(MAESTRO_UNITY_MEMBERS 8 CACHE STRING "Most C++ sources in a unity block")

# maestro_unity(<target>...): the targets' .cpp files in blocks. Call it in
# the directory that made the targets (a source's UNITY_GROUP is a property of
# that directory).
function(maestro_unity)
  set(report "")
  if(NOT MAESTRO_UNITY)
    file(WRITE ${CMAKE_BINARY_DIR}/unity-blocks.txt
         "MAESTRO_UNITY is OFF: every source compiles alone.\n")
    return()
  endif()
  foreach(target IN LISTS ARGN)
    # CMake leaves a source scanned for C++ modules out of its block, saying
    # nothing: the blocks were listed and never compiled until 2026-12-22.
    get_target_property(scanned ${target} CXX_SCAN_FOR_MODULES)
    if(scanned OR scanned STREQUAL "scanned-NOTFOUND")
      message(FATAL_ERROR "${target} is scanned for C++ modules, so CMake "
              "would compile none of its unity blocks: "
              "CMAKE_CXX_SCAN_FOR_MODULES must be OFF (CMakeLists.txt)")
    endif()
    get_target_property(sources ${target} SOURCES)
    set(files)
    foreach(source IN LISTS sources)
      if(source MATCHES "\\.cpp$")
        cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY
                   "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE file)
        list(APPEND files "${file}")
      endif()
    endforeach()
    list(SORT files)

    # Each file's block, in path order: a new block at a new folder, or when
    # the file would take the block past its budget. Numbered from 1 in each
    # folder, so a file added to one never renames, and recompiles, the
    # blocks of the next.
    set(groups)
    set(block 0)
    set(folder "")
    set(bytes 0)
    set(members 0)
    foreach(file IN LISTS files)
      file(SIZE "${file}" size)
      cmake_path(GET file PARENT_PATH dir)
      if(size GREATER_EQUAL MAESTRO_UNITY_BYTES)
        list(APPEND groups "-")
        continue()
      endif()
      math(EXPR total "${bytes} + ${size}")
      if(NOT dir STREQUAL folder)
        set(block 0)
      endif()
      if(NOT dir STREQUAL folder OR total GREATER MAESTRO_UNITY_BYTES
         OR members GREATER_EQUAL MAESTRO_UNITY_MEMBERS)
        math(EXPR block "${block} + 1")
        set(folder "${dir}")
        set(bytes ${size})
        set(members 1)
      else()
        set(bytes ${total})
        math(EXPR members "${members} + 1")
      endif()
      cmake_path(GET dir FILENAME name)
      list(APPEND groups "${name}_${block}")
    endforeach()

    # A block of one is no block: that file compiles alone (in GROUP mode, a
    # source without a UNITY_GROUP does).
    set(index 0)
    foreach(file IN LISTS files)
      list(GET groups ${index} group)
      math(EXPR index "${index} + 1")
      cmake_path(RELATIVE_PATH file BASE_DIRECTORY "${CMAKE_SOURCE_DIR}"
                 OUTPUT_VARIABLE shown)
      if(NOT group STREQUAL "-")
        set(same ${groups})
        list(FILTER same INCLUDE REGEX "^${group}$")
        list(LENGTH same count)
        if(count GREATER 1)
          set_source_files_properties("${file}" PROPERTIES UNITY_GROUP
                                                           "${group}")
          string(APPEND report "${target} ${group} ${shown}\n")
          continue()
        endif()
      endif()
      string(APPEND report "${target} alone ${shown}\n")
    endforeach()
    set_target_properties(${target} PROPERTIES UNITY_BUILD ON
                                               UNITY_BUILD_MODE GROUP)
  endforeach()
  file(WRITE ${CMAKE_BINARY_DIR}/unity-blocks.txt "${report}")
endfunction()
