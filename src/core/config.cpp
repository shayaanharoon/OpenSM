#include "opensm/core/config.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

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

Json parse_json(std::string_view source) {
    std::vector<std::set<std::string>> object_keys;
    const auto reject_duplicate = [&](int /*depth*/, Json::parse_event_t event, Json &value) {
        switch (event) {
        case Json::parse_event_t::object_start:
            object_keys.emplace_back();
            break;
        case Json::parse_event_t::object_end:
            object_keys.pop_back();
            break;
        case Json::parse_event_t::key: {
            const auto &key = value.get_ref<const std::string &>();
            if (!object_keys.back().insert(key).second) {
                throw std::runtime_error("duplicate configuration field '" + key + "'");
            }
            break;
        }
        default:
            break;
        }
        return true;
    };

    try {
        auto config = Json::parse(source.begin(), source.end(), reject_duplicate);
        if (!config.is_object()) {
            throw std::runtime_error("configuration must be a JSON object");
        }
        return config;
    } catch (const Json::exception &error) {
        throw std::runtime_error(std::string{"invalid configuration JSON: "} + error.what());
    }
}

CycleConfig parse_launch(const Json &config, bool timed) {
    for (auto field = config.begin(); field != config.end(); ++field) {
        const auto &key = field.key();
        if (key != "sm_count" && key != "warp_size" && key != "resident_warps_per_sm" &&
            !(timed && (key == "timing" || key == "memory" || key == "block_count" ||
                        key == "warps_per_block"))) {
            throw std::runtime_error("unknown configuration field '" + key + "'");
        }
    }

    const auto sm_count = positive_integer(config, "sm_count");
    const auto resident_warps = positive_integer(config, "resident_warps_per_sm");
    if (!timed && (sm_count != 1 || resident_warps != 1)) {
        throw std::runtime_error("M1 requires one SM and one resident warp per SM");
    }
    if (timed && (sm_count > max_sms || resident_warps > max_resident_warps)) {
        throw std::runtime_error("timed mode supports 1-32 SMs and 1-8 resident warps per SM");
    }
    const auto warp_size = positive_integer(config, "warp_size");
    if (warp_size > max_warp_lanes) {
        throw std::runtime_error("supported warp_size is 1 to 8");
    }
    const auto block_count =
        config.contains("block_count") ? positive_integer(config, "block_count") : 1;
    const auto warps_per_block = config.contains("warps_per_block")
                                     ? positive_integer(config, "warps_per_block")
                                     : resident_warps;
    if (block_count > max_grid_blocks || warps_per_block > resident_warps) {
        throw std::runtime_error("too many blocks or warps per block for the configured grid");
    }
    CycleConfig launch;
    launch.launch.warp_size = static_cast<std::size_t>(warp_size);
    launch.resident_warps = static_cast<std::size_t>(resident_warps);
    launch.sm_count = static_cast<std::size_t>(sm_count);
    launch.block_count = static_cast<std::size_t>(block_count);
    launch.warps_per_block = static_cast<std::size_t>(warps_per_block);
    return launch;
}

std::uint32_t latency_value(const Json &timing, const char *field) {
    const auto value = positive_integer(timing, field);
    if (value > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error(std::string{field} + " exceeds the 32-bit latency range");
    }
    return static_cast<std::uint32_t>(value);
}

SchedulerPolicy parse_scheduler(const Json &value) {
    if (value == "round_robin") {
        return SchedulerPolicy::round_robin;
    }
    if (value == "greedy_then_oldest") {
        return SchedulerPolicy::greedy_then_oldest;
    }
    if (value == "oldest_ready") {
        return SchedulerPolicy::oldest_ready;
    }
    if (value == "two_level") {
        return SchedulerPolicy::two_level;
    }
    if (value == "adaptive_memory_aware") {
        return SchedulerPolicy::adaptive_memory_aware;
    }
    throw std::runtime_error("scheduler must name an implemented scheduling policy");
}

MemoryConfig parse_memory(const Json &memory) {
    if (!memory.is_object()) {
        throw std::runtime_error("memory must be a JSON object");
    }
    struct Field {
        std::string_view name;
        std::uint32_t MemoryConfig::*member;
    };
    constexpr std::array fields{
        Field{"line_bytes", &MemoryConfig::line_bytes},
        Field{"l1_lines", &MemoryConfig::l1_lines},
        Field{"l2_lines", &MemoryConfig::l2_lines},
        Field{"l1_latency", &MemoryConfig::l1_latency},
        Field{"l2_latency", &MemoryConfig::l2_latency},
        Field{"dram_latency", &MemoryConfig::dram_latency},
        Field{"dram_bytes_per_cycle", &MemoryConfig::dram_bytes_per_cycle},
        Field{"shared_banks", &MemoryConfig::shared_banks},
        Field{"shared_latency", &MemoryConfig::shared_latency},
    };
    MemoryConfig config;
    for (auto field = memory.begin(); field != memory.end(); ++field) {
        const auto &key = field.key();
        const auto matched = std::ranges::find(fields, key, &Field::name);
        if (matched == fields.end()) {
            throw std::runtime_error("unknown memory field '" + key + "'");
        }
        const auto value = positive_integer(memory, key.c_str());
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            throw std::runtime_error("memory field '" + key + "' exceeds the 32-bit range");
        }
        config.*(matched->member) = static_cast<std::uint32_t>(value);
    }
    validate_memory_config(config);
    return config;
}

CycleOptions parse_timing(const Json &timing) {
    if (!timing.is_object()) {
        throw std::runtime_error("timing must be a JSON object");
    }

    CycleOptions options;
    for (auto field = timing.begin(); field != timing.end(); ++field) {
        const auto &key = field.key();
        if (key == "alu_latency") {
            options.latency.alu = latency_value(timing, "alu_latency");
        } else if (key == "multiply_latency") {
            options.latency.multiply = latency_value(timing, "multiply_latency");
        } else if (key == "control_latency") {
            options.latency.control = latency_value(timing, "control_latency");
        } else if (key == "cycle_limit") {
            options.cycle_limit = positive_integer(timing, "cycle_limit");
        } else if (key == "scheduler") {
            options.scheduler = parse_scheduler(*field);
        } else {
            throw std::runtime_error("unknown timing field '" + key + "'");
        }
    }
    return options;
}

} // namespace

FunctionalConfig parse_functional_config(std::string_view source) {
    return parse_launch(parse_json(source), false).launch;
}

CycleConfig parse_cycle_config(std::string_view source) {
    const auto config = parse_json(source);
    auto result = parse_launch(config, true);
    if (const auto timing = config.find("timing"); timing != config.end()) {
        result.timing = parse_timing(*timing);
    }
    if (const auto memory = config.find("memory"); memory != config.end()) {
        result.memory = parse_memory(*memory);
    }
    return result;
}

} // namespace opensm
