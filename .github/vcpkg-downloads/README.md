# vcpkg's downloads, here

Files a vcpkg port downloads that GitHub kept refusing to the runners. The
workflows copy them into vcpkg's `downloads/` before configuring, and vcpkg
takes a file there once its SHA-512 matches the port's, without the network.

- `fmt-backport-4813.patch`: the `fmt` port's backport of fmt's commit
  `588b3a0` (MIT), from
  `https://github.com/fmtlib/fmt/commit/588b3a0f8f6a8bcf2a959cae882d5b2703e86737.patch?full_index=1`,
  which answered 503 to every X11 run on 2026-11-20 (the switch to clang 21
  changed fmt's ABI hash, so the cache missed and fmt was built again).
  Copied from Termux's `~/vcpkg/downloads`, SHA-512 checked against the port.
