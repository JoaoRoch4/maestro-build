// SPDX-License-Identifier: BSD-3-Clause

// Bionic on ARM64 refuses to start an executable whose TLS segment is aligned
// to less than 64 bytes ("executable's TLS segment is underaligned"), and
// Termux's crtbegin doesn't pad it. The vcpkg libraries are built for
// android36 (the arm64-termux triplet), where thread_local is real ELF TLS:
// ftxui's task runner brings an 8-byte one. This variable, linked into every
// executable (an OBJECT library, so nothing drops it), raises the segment's
// alignment to 64. It's compiled with -fno-emulated-tls, since the default
// target, android24, would emulate it and make no TLS segment at all.
#if defined(__ANDROID__) && defined(__aarch64__)
[[gnu::used, gnu::retain]] alignas(64) thread_local char maestro_tls_align = 0;
#endif
