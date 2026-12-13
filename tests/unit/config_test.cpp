#include "opensm/core/config.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

namespace {

using opensm::parse_functional_config;

TEST(Config, AcceptsMinimalConfigurationAndLaneCountBounds) {
    EXPECT_EQ(parse_functional_config(R"({"sm_count":1,"warp_size":1,"resident_warps_per_sm":1})")
                  .warp_size,
              1u);
    EXPECT_EQ(parse_functional_config(R"({"resident_warps_per_sm":1,"warp_size":8,"sm_count":1})")
                  .warp_size,
              8u);
}

TEST(Config, RejectsMalformedMissingUnknownAndDuplicateFields) {
    for (const auto source :
         {R"({"sm_count":1,})", "[]", "null", "{}", R"({"sm_count":1,"warp_size":1})",
          R"({"sm_count":1,"warp_size":1,"resident_warps_per_sm":1,"extra":1})",
          R"({"sm_count":1,"warp_size":1,"warp_size":1,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":1,"resident_warps_per_sm":1} {})"}) {
        SCOPED_TRACE(source);
        EXPECT_THROW(static_cast<void>(parse_functional_config(source)), std::runtime_error);
    }
}

TEST(Config, RejectsUnsupportedCountsAndNonPositiveOrNonIntegerValues) {
    for (const auto source :
         {R"({"sm_count":2,"warp_size":8,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":8,"resident_warps_per_sm":2})",
          R"({"sm_count":1,"warp_size":9,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":-1,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":0,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":1.0,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":"1","resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":true,"resident_warps_per_sm":1})",
          R"({"sm_count":1,"warp_size":18446744073709551616,"resident_warps_per_sm":1})"}) {
        SCOPED_TRACE(source);
        EXPECT_THROW(static_cast<void>(parse_functional_config(source)), std::runtime_error);
    }
}

TEST(Config, TimedLaunchUsesDefaultsForOmittedOptions) {
    const auto config = opensm::parse_cycle_config(
        R"({"sm_count":1,"warp_size":3,"resident_warps_per_sm":1,"timing":{"multiply_latency":7}})");
    EXPECT_EQ(config.launch.warp_size, 3u);
    EXPECT_EQ(config.timing.latency.alu, 1u);
    EXPECT_EQ(config.timing.latency.multiply, 7u);
    EXPECT_EQ(config.timing.latency.control, 1u);
    EXPECT_EQ(config.timing.cycle_limit, 1'000'000u);
    EXPECT_FALSE(config.timing.trace);
}

TEST(Config, TimedLaunchAcceptsExplicitTimingAndRejectsInvalidTimingFields) {
    const auto config = opensm::parse_cycle_config(
        R"({"sm_count":1,"warp_size":2,"resident_warps_per_sm":1,)"
        R"("timing":{"alu_latency":2,"multiply_latency":6,"control_latency":3,"cycle_limit":17}})");
    EXPECT_EQ(config.timing.latency.alu, 2u);
    EXPECT_EQ(config.timing.latency.multiply, 6u);
    EXPECT_EQ(config.timing.latency.control, 3u);
    EXPECT_EQ(config.timing.cycle_limit, 17u);

    const std::string prefix = R"({"sm_count":1,"warp_size":2,"resident_warps_per_sm":1,"timing":)";
    for (const auto timing :
         {"null", "[]", R"({"extra":1})", R"({"cycle_limit":0})", R"({"alu_latency":1.5})",
          R"({"control_latency":4294967296})", R"({"alu_latency":1,"alu_latency":2})",
          R"({"multiply_latency":-4})", R"({"cycle_limit":"15"})"}) {
        SCOPED_TRACE(timing);
        EXPECT_THROW(static_cast<void>(opensm::parse_cycle_config(prefix + timing + "}")),
                     std::runtime_error);
    }
}

TEST(Config, TimedLaunchSelectsMultipleWarpsAndAValidatedScheduler) {
    const auto config = opensm::parse_cycle_config(
        R"({"sm_count":1,"warp_size":8,"resident_warps_per_sm":8,"timing":{"scheduler":"two_level"}})");
    EXPECT_EQ(config.resident_warps, 8u);
    EXPECT_EQ(config.timing.scheduler, opensm::SchedulerPolicy::two_level);
    for (
        const auto source :
        {R"({"sm_count":1,"warp_size":8,"resident_warps_per_sm":9})",
         R"({"sm_count":33,"warp_size":8,"resident_warps_per_sm":2})",
         R"({"sm_count":1,"warp_size":8,"resident_warps_per_sm":2,"timing":{"scheduler":1}})",
         R"({"sm_count":1,"warp_size":8,"resident_warps_per_sm":2,"timing":{"scheduler":"unknown"}})"}) {
        SCOPED_TRACE(source);
        EXPECT_THROW(static_cast<void>(opensm::parse_cycle_config(source)), std::runtime_error);
    }
}

} // namespace
