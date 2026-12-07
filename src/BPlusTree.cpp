#include "BPlusTree.h"

#include <algorithm>
#include <compare>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace pokedb {

struct BPlusTree::Key {
    std::uint64_t attribute;
    std::uint64_t object_id;

    auto operator<=>(const Key&) const = default;
};

struct BPlusTree::Node {
    explicit Node(bool is_leaf) : leaf(is_leaf) {}

    bool leaf;
    std::vector<Key> keys;
    std::vector<std::unique_ptr<Node>> children;
    Node* next = nullptr;
};

struct BPlusTree::Insertion {
    bool inserted;
    std::optional<Key> separator;
    std::unique_ptr<Node> right;
};

BPlusTree::BPlusTree(std::size_t order) : order_(order), root_(std::make_unique<Node>(true)) {
    if (order_ < 3) {
        throw std::invalid_argument("B+ tree order must be at least 3");
    }
}

BPlusTree::~BPlusTree() = default;

BPlusTree::Insertion BPlusTree::insert_into(Node& node, const Key& key) {
    if (node.leaf) {
        const auto position = std::ranges::lower_bound(node.keys, key);
        if (position != node.keys.end() && *position == key) {
            return {false, std::nullopt, nullptr};
        }
        node.keys.insert(position, key);
        if (node.keys.size() < order_) {
            return {true, std::nullopt, nullptr};
        }

        auto right = std::make_unique<Node>(true);
        const auto midpoint = node.keys.begin() + node.keys.size() / 2;
        right->keys.assign(midpoint, node.keys.end());
        node.keys.erase(midpoint, node.keys.end());
        right->next = node.next;
        node.next = right.get();
        return {true, right->keys.front(), std::move(right)};
    }

    const auto slot = std::ranges::upper_bound(node.keys, key) - node.keys.begin();
    auto result = insert_into(*node.children[slot], key);
    if (!result.separator) {
        return result;
    }
    node.keys.insert(node.keys.begin() + slot, *result.separator);
    node.children.insert(node.children.begin() + slot + 1, std::move(result.right));
    if (node.children.size() <= order_) {
        return {true, std::nullopt, nullptr};
    }

    auto right = std::make_unique<Node>(false);
    const auto middle = node.keys.size() / 2;
    const Key separator = node.keys[middle];
    right->keys.assign(node.keys.begin() + middle + 1, node.keys.end());
    right->children.assign(std::make_move_iterator(node.children.begin() + middle + 1),
                           std::make_move_iterator(node.children.end()));
    node.keys.erase(node.keys.begin() + middle, node.keys.end());
    node.children.erase(node.children.begin() + middle + 1, node.children.end());
    return {true, separator, std::move(right)};
}

bool BPlusTree::insert(std::uint64_t attribute, std::uint64_t object_id) {
    auto result = insert_into(*root_, Key{attribute, object_id});
    if (result.separator) {
        auto new_root = std::make_unique<Node>(false);
        new_root->keys.push_back(*result.separator);
        new_root->children.push_back(std::move(root_));
        new_root->children.push_back(std::move(result.right));
        root_ = std::move(new_root);
    }
    size_ += result.inserted;
    return result.inserted;
}

const BPlusTree::Node& BPlusTree::find_leaf(const Key& key) const {
    const Node* node = root_.get();
    while (!node->leaf) {
        const auto slot = std::ranges::upper_bound(node->keys, key) - node->keys.begin();
        node = node->children[slot].get();
    }
    return *node;
}

std::vector<std::uint64_t> BPlusTree::lookup(std::uint64_t attribute) const {
    return range(Bound{attribute}, Bound{attribute});
}

std::vector<std::uint64_t> BPlusTree::range(std::optional<Bound> lower, std::optional<Bound> upper) const {
    const bool skip_equal = lower && !lower->inclusive;
    const Key first{lower ? lower->value : 0, skip_equal ? std::numeric_limits<std::uint64_t>::max() : 0};
    const auto* node = &find_leaf(first);
    auto position = skip_equal ? std::ranges::upper_bound(node->keys, first)
                               : std::ranges::lower_bound(node->keys, first);
    std::vector<std::uint64_t> result;
    for (; node; node = node->next) {
        for (; position != node->keys.end(); ++position) {
            if (upper && (position->attribute > upper->value ||
                          (position->attribute == upper->value && !upper->inclusive))) {
                return result;
            }
            result.push_back(position->object_id);
        }
        if (node->next) {
            position = node->next->keys.begin();
        }
    }
    return result;
}

std::size_t BPlusTree::height() const noexcept {
    std::size_t levels = 1;
    for (const Node* node = root_.get(); !node->leaf; node = node->children.front().get()) {
        ++levels;
    }
    return levels;
}

bool BPlusTree::validate_invariants() const {
    if (size_ == 0) {
        return root_->leaf && root_->keys.empty() && root_->children.empty() && !root_->next;
    }

    struct Span { Key minimum; Key maximum; };
    std::size_t entries = 0;
    std::optional<std::size_t> leaf_depth;
    const Node* previous_leaf = nullptr;
    auto validate = [&](auto&& self, const Node& node, std::size_t depth) -> std::optional<Span> {
        if (node.keys.empty() || node.keys.size() >= order_ ||
            !std::ranges::is_sorted(node.keys) || std::ranges::adjacent_find(node.keys) != node.keys.end()) {
            return std::nullopt;
        }
        if (node.leaf) {
            if (!node.children.empty() || (depth && node.keys.size() < order_ / 2) ||
                (leaf_depth && depth != *leaf_depth) || (previous_leaf && previous_leaf->next != &node)) {
                return std::nullopt;
            }
            leaf_depth = depth;
            previous_leaf = &node;
            entries += node.keys.size();
            return Span{node.keys.front(), node.keys.back()};
        }

        if (node.next || node.children.size() != node.keys.size() + 1 ||
            (depth && node.children.size() < order_ / 2 + order_ % 2)) {
            return std::nullopt;
        }
        auto span = self(self, *node.children.front(), depth + 1);
        if (!span) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < node.keys.size(); ++i) {
            const auto next = self(self, *node.children[i + 1], depth + 1);
            if (!next || !(span->maximum < next->minimum) || node.keys[i] != next->minimum) {
                return std::nullopt;
            }
            span->maximum = next->maximum;
        }
        return span;
    };

    return validate(validate, *root_, 0).has_value() && entries == size_ && previous_leaf && !previous_leaf->next;
}

} // namespace pokedb
