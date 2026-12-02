#include "opensm/core/config.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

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

} // namespace
