# owl (JoaoRoch4/owl-stl), the owl package: here for owl::term-print, the
# terminal colors and lines that were maestro's own (the user, 2026-12-12:
# "coloca em owl::term::ui e term::print", "e ::print::color"; "os outros só
# vão usar os templates"). A new commit there reaches maestro only through a
# new REF and SHA512 here, and the same version in vcpkg.json: owl-stl's
# CLAUDE.md says how. The OwlView has the same port (its ports/).
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO JoaoRoch4/owl-stl
    REF 2e2290d03ea0f284015f0f1ec1e94c19ad63766c
    SHA512 3e5ccac78eae7f1ab906a66013eff52654b9b3a6f0da02b1f4c5ab3df5392f9a70ffb012cb906abf4daed3ae2d6ea4f925f6a58f6fae079f723cbcb1f105fc1f
    HEAD_REF main
)

vcpkg_check_features(OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    FEATURES
        fileinfo OWL_FILEINFO
        term OWL_TERM
)

# owl::fileinfo finds FFmpeg through pkg-config, with all three readers on.
set(options "")
if("fileinfo" IN_LIST FEATURES)
    vcpkg_find_acquire_program(PKGCONFIG)
    list(APPEND options
        "-DPKG_CONFIG_EXECUTABLE=${PKGCONFIG}"
        -DOWL_FFMPEG=ON
        -DOWL_TAGLIB=ON
        -DOWL_EXIV2=ON)
endif()

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        ${FEATURE_OPTIONS}
        ${options}
        -DOWL_FILEINFO_TOOLS=OFF
    MAYBE_UNUSED_VARIABLES
        OWL_FILEINFO_TOOLS
        OWL_FFMPEG
        OWL_TAGLIB
        OWL_EXIV2
        OWL_TERM
        PKG_CONFIG_EXECUTABLE
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME owl CONFIG_PATH share/owl)

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share")
if(NOT "fileinfo" IN_LIST FEATURES)
    # Headers only: nothing for a debug build.
    file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug")
endif()

# The license, and NOTICE's credits to termcolor and FTXUI (the user,
# 2026-12-12: "deixa os créditos").
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE" "${SOURCE_PATH}/NOTICE")
