// SPDX-License-Identifier: BSD-3-Clause

// Why a build compiles what it does: ninja's explanations and ccache's
// counters, read and worded, against a fake Runner (gmock).

#include <PCH.h>

#include "buildreasons.h"
#include "process.h"

using maestro::build_reasons;
using maestro::BuildReasons;
using maestro::Captured;
using maestro::ccache_line;
using maestro::ccache_stats;
using maestro::CcacheStats;
using maestro::Reason;
using maestro::Runner;
using testing::Return;
using testing::StrictMock;

namespace {

using Argv = std::vector<std::string>;

class FakeRunner : public Runner {
 public:
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

// As ninja 1.11 to 1.13 word them (`-n -d explain`).
constexpr std::string_view kExplained =
    "ninja: Entering directory `build/x'\n"
    "ninja explain: output a.o older than most recent input "
    "../../src/core/addresses.h (17980 vs 17990)\n"
    "ninja explain: a.o is dirty\n"
    "ninja explain: recorded mtime of b.o older than most recent input "
    "../../src/core/addresses.h (17980 vs 17990)\n"
    "ninja explain: command line changed for c.o\n"
    "ninja explain: output format doesn't exist\n"
    "ninja explain: libapp.so is dirty\n"
    "[1/4] Building CXX object a.o\n";

TEST(BuildReasonsTest, TheFileBehindMostStepsComesFirst) {
  const std::vector<Reason> reasons = build_reasons(kExplained);
  ASSERT_EQ(reasons.size(), 3U);
  EXPECT_EQ(reasons.front(),
            (Reason{.what = "../../src/core/addresses.h changed", .steps = 2}));
  EXPECT_TRUE(build_reasons("ninja: no work to do.\n").empty());
}

TEST(BuildReasonsTest, CcachesCountersAreABuilds) {
  EXPECT_EQ(ccache_stats("no such option"), std::nullopt);
  const auto before = ccache_stats(
      "cache_miss\t10\ndirect_cache_hit\t5\npreprocessed_cache_hit\t1\n"
      "cache_size_kibibyte\t1000000\nmax_cache_size_kibibyte\t5000000\n");
  ASSERT_TRUE(before);
  EXPECT_EQ(before->hits, 6);
  CcacheStats after = *before;
  EXPECT_TRUE(ccache_line(*before, after).contains("nothing compiled"));
  after.hits += 84;
  after.misses += 52;
  const std::string line = ccache_line(*before, after);
  EXPECT_TRUE(line.contains("84 of 136 compiles")) << line;
  EXPECT_TRUE(line.contains("1.0 of 5.1 GB")) << line;
  EXPECT_FALSE(line.contains("full")) << line;
  after.cleanups += 1;
  after.uncacheable += 3;
  const std::string full = ccache_line(*before, after);
  EXPECT_TRUE(full.contains("full")) << full;
  EXPECT_TRUE(full.contains("84 of 139 compiles")) << full;
  EXPECT_TRUE(full.contains("3 of them past ccache")) << full;
}

TEST(BuildReasonsTest, NothingIsSaidWithoutAnswers) {
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, capture(testing::_))
      .WillRepeatedly(Return(std::unexpected(std::string("no such program"))));
  BuildReasons reasons(runner, "build/x", /*through_native=*/false);
  std::ostringstream out;
  reasons.before(out);
  reasons.after(out);
  EXPECT_TRUE(out.str().empty());
}

}  // namespace
