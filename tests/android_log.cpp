// SPDX-License-Identifier: BSD-3-Clause

// Catch2 built for Android writes what a debugger would show to logcat. The
// tests that run away from a phone (the preset termux-ndk-tests) have none:
// to stderr instead. A library by itself, without the tests' flags, so
// without their PCH.h.
#include <cstdio>

extern "C" int __android_log_write(int /*priority*/, const char* /*tag*/,
                                   const char* text) {
  return std::fputs(text, stderr);
}
