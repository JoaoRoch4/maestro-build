# owl (JoaoRoch4/owl-stl), the owl package: here for owl::term-print, the
# terminal colors and lines that were maestro's own (the user, 2026-12-12:
# "coloca em owl::term::ui e term::print", "e ::print::color"; "os outros só
# vão usar os templates"). A new commit there reaches maestro only through a
# new REF and SHA512 here, and the same version in vcpkg.json: owl-stl's
# CLAUDE.md says how. The OwlView has the same port (its ports/).
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO JoaoRoch4/owl-stl
    REF 0c3b40cc53e691d581299e3c30982c84debb2063
    SHA512 b8d8bff58029550980bf6ca486e3aa7642ee23fdbdf0e3c273fe421cabeef148c2ecabbd7756f52fb347921c17f0daccb9d2c641140a285a46ca765288243001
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
