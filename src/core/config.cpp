#include "opensm/core/config.hpp"

#include "opensm/core/functional.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>

namespace opensm {
namespace {

using Json = nlohmann::json;

std::uint64_t positive_integer(const Json &object, const char *field) {
    const auto value = object.find(field);
    if (value == object.end() || !value->is_number_unsigned() || value->get<std::uint64_t>() == 0) {
        throw std::runtime_error(std::string{field} + " must be a positive integer");
    }
    return value->get<std::uint64_t>();
}

} // namespace

FunctionalConfig parse_functional_config(std::string_view source) {
    std::set<std::string> seen_keys;
    const auto reject_duplicate = [&](int depth, Json::parse_event_t event, Json &value) {
        if (depth == 1 && event == Json::parse_event_t::key) {
            const auto &key = value.get_ref<const std::string &>();
            if (!seen_keys.insert(key).second) {
                throw std::runtime_error("duplicate configuration field '" + key + "'");
            }
        }
        return true;
    };

    Json config;
    try {
        config = Json::parse(source.begin(), source.end(), reject_duplicate);
    } catch (const Json::exception &error) {
        throw std::runtime_error(std::string{"invalid configuration JSON: "} + error.what());
    }

    if (!config.is_object()) {
        throw std::runtime_error("configuration must be a JSON object");
    }
    for (const auto &field : seen_keys) {
        if (field != "sm_count" && field != "warp_size" && field != "resident_warps_per_sm") {
            throw std::runtime_error("unknown configuration field '" + field + "'");
        }
    }
    if (positive_integer(config, "sm_count") != 1 ||
        positive_integer(config, "resident_warps_per_sm") != 1) {
        throw std::runtime_error("M1 requires one SM and one resident warp per SM");
    }
    const auto warp_size = positive_integer(config, "warp_size");
    if (warp_size > max_functional_lanes) {
        throw std::runtime_error("M1 supports warp_size from 1 to 8");
    }
    return {static_cast<std::size_t>(warp_size)};
}

} // namespace opensm
