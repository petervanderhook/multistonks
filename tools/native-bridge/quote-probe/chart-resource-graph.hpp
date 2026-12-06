#pragma once
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

namespace stonks::quoteprobe::detail {
enum class ChartKind : unsigned char { Map = 1, List = 2 };
// Pinned runner contains labels "ds_map"/"ds_list" and format "ref %s %d".
// Caller uses the runner string builtin on a trusted VALUE_REF, never a packet.
// The string/ID is neither returned nor logged; only the semantic kind survives.
inline std::optional<ChartKind> ClassifyReferenceText(std::string_view text) {
    if (text.size() > 64) return {};
    std::optional<ChartKind> kind;
    if (text.starts_with("ref ds_map ")) { kind = ChartKind::Map; text.remove_prefix(11); }
    else if (text.starts_with("ref ds_list ")) { kind = ChartKind::List; text.remove_prefix(12); }
    else return {};
    if (text.empty() || text.size() > 10) return {};
    for (const auto c : text) if (c < '0' || c > '9') return {};
    unsigned id = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), id);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()
        || id > static_cast<unsigned>(std::numeric_limits<int>::max())) return {};
    return kind;
}
struct ResourceKey {
    ChartKind resourceKind;
    std::uint32_t valueKind;
    std::uint64_t opaqueIdentity;
    bool operator==(const ResourceKey&) const = default;
};
struct Visit { std::size_t id; bool fresh; };
class ResourceGraph {
public:
    explicit ResourceGraph(std::size_t maximum) : maximum_(maximum) {}
    std::optional<Visit> Observe(ResourceKey key) {
        for (std::size_t i = 0; i < nodes_.size(); ++i)
            if (nodes_[i] == key) return Visit{i, false};
        if (nodes_.size() == maximum_) return {};
        nodes_.push_back(key); return Visit{nodes_.size() - 1, true};
    }
private:
    std::size_t maximum_;
    std::vector<ResourceKey> nodes_;
};
}
