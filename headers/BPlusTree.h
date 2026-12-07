#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace pokedb {

// In-memory index for an unsigned metadata attribute. Entries are ordered by
// (attribute, object_id), so equal attribute values can refer to many objects.
class BPlusTree {
public:
    struct Bound {
        std::uint64_t value;
        bool inclusive = true;
    };

    // Order is the maximum number of children per internal node (at least 3).
    explicit BPlusTree(std::size_t order = 32);
    ~BPlusTree();

    // Returns false when this exact attribute/object-ID pair already exists.
    bool insert(std::uint64_t attribute, std::uint64_t object_id);
    [[nodiscard]] std::vector<std::uint64_t> lookup(std::uint64_t attribute) const;
    [[nodiscard]] std::vector<std::uint64_t> range(
        std::optional<Bound> lower = std::nullopt, std::optional<Bound> upper = std::nullopt) const;

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] std::size_t height() const noexcept;
    [[nodiscard]] bool validate_invariants() const;

private:
    struct Key;
    struct Node;
    struct Insertion;

    Insertion insert_into(Node& node, const Key& key);
    [[nodiscard]] const Node& find_leaf(const Key& key) const;

    std::size_t order_;
    std::size_t size_ = 0;
    std::unique_ptr<Node> root_;
};

} // namespace pokedb
