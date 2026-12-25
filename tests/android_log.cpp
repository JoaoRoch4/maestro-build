// SPDX-License-Identifier: BSD-3-Clause

// Catch2 built for Android writes what a debugger would show to logcat. The
// tests that run away from a phone (the preset termux-ndk-tests) have none:
// to stderr instead.
#include <PCH.h>

extern "C" int __android_log_write(int /*priority*/, const char* /*tag*/,
                                   const char* text) {
  return std::fputs(text, stderr);
}
