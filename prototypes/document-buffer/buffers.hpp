#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <memory_resource>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace graphics_ui::study::document {

struct MemoryLedger {
    std::size_t live{}, peak{};
};

// Counts requested allocation bytes, including nodes, capacity and history.
// The reference document/trace and timing sample arrays use another allocator.
class Meter final : public std::pmr::memory_resource {
public:
    explicit Meter(MemoryLedger& ledger) : ledger_(ledger) {}
    std::size_t live{}, peak{}, allocations{};

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        auto* memory = std::pmr::new_delete_resource()->allocate(bytes, alignment);
        live += bytes;
        peak = std::max(peak, live);
        ++allocations;
        ledger_.live += bytes;
        ledger_.peak = std::max(ledger_.peak, ledger_.live);
        return memory;
    }
    void do_deallocate(void* memory, std::size_t bytes, std::size_t alignment) override {
        if (bytes > live || bytes > ledger_.live) std::terminate();
        live -= bytes;
        ledger_.live -= bytes;
        std::pmr::new_delete_resource()->deallocate(memory, bytes, alignment);
    }
    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override { return this == &other; }
    MemoryLedger& ledger_;
};

inline void checkRange(std::size_t size, std::size_t position, std::size_t length) {
    if (position > size || length > size - position) throw std::out_of_range("document byte range");
}
inline void copyBytes(char* destination, const char* source, std::size_t count) {
    if (count) std::memcpy(destination, source, count);
}

struct Structure {
    std::size_t elements{}, depth{};
    bool valid{};
};

class FlatBuffer {
public:
    FlatBuffer(std::string_view text, std::pmr::memory_resource* memory) : text_(text, memory) {}
    std::size_t size() const noexcept { return text_.size(); }
    void replace(std::size_t position, std::size_t removed, std::string_view inserted) {
        checkRange(size(), position, removed);
        text_.replace(position, removed, inserted);
    }
    void copyTo(std::size_t position, std::span<char> output) const {
        checkRange(size(), position, output.size());
        copyBytes(output.data(), text_.data() + position, output.size());
    }
    Structure structure() const noexcept { return {size() ? 1u : 0u, size() ? 1u : 0u, true}; }

private:
    std::pmr::string text_;
};

class GapBuffer {
public:
    GapBuffer(std::string_view text, std::pmr::memory_resource* memory) : bytes_(memory) {
        bytes_.resize(text.size() + minimum_gap);
        copyBytes(bytes_.data(), text.data(), text.size());
        first_ = text.size();
        past_ = bytes_.size();
    }
    std::size_t size() const noexcept { return bytes_.size() - (past_ - first_); }
    void replace(std::size_t position, std::size_t removed, std::string_view inserted) {
        checkRange(size(), position, removed);
        moveGap(position);
        past_ += removed;
        if (inserted.size() > past_ - first_) grow(inserted.size());
        copyBytes(bytes_.data() + first_, inserted.data(), inserted.size());
        first_ += inserted.size();
    }
    void copyTo(std::size_t position, std::span<char> output) const {
        checkRange(size(), position, output.size());
        const auto prefix = position < first_ ? std::min(output.size(), first_ - position) : 0;
        copyBytes(output.data(), bytes_.data() + position, prefix);
        if (prefix < output.size()) {
            const auto suffix = position + prefix + (past_ - first_);
            copyBytes(output.data() + prefix, bytes_.data() + suffix, output.size() - prefix);
        }
    }
    Structure structure() const noexcept {
        return {size() ? 1u : 0u, size() ? 1u : 0u, first_ <= past_ && past_ <= bytes_.size()};
    }

private:
    static constexpr std::size_t minimum_gap = 4096;
    void moveGap(std::size_t position) noexcept {
        if (position < first_) {
            const auto moved = first_ - position;
            std::memmove(bytes_.data() + past_ - moved, bytes_.data() + position, moved);
            first_ = position;
            past_ -= moved;
        } else if (position > first_) {
            const auto moved = position - first_;
            std::memmove(bytes_.data() + first_, bytes_.data() + past_, moved);
            first_ += moved;
            past_ += moved;
        }
    }
    void grow(std::size_t required_gap) {
        const auto gap = std::max({minimum_gap, required_gap, size() / 2});
        if (gap > bytes_.max_size() - size()) throw std::length_error("gap capacity");
        std::pmr::vector<char> replacement(bytes_.get_allocator().resource());
        replacement.resize(size() + gap);
        const auto new_past = first_ + gap;
        copyBytes(replacement.data(), bytes_.data(), first_);
        copyBytes(replacement.data() + new_past, bytes_.data() + past_, bytes_.size() - past_);
        bytes_.swap(replacement);
        past_ = new_past;
    }
    std::pmr::vector<char> bytes_;
    std::size_t first_{}, past_{};
};

// Contiguous original and append-only add storage, with a coalescing vector
// of piece descriptors. This deliberately tests a simple piece table, not a
// balanced piece tree; descriptor lookup is linear in the number of pieces.
class PieceTable {
public:
    PieceTable(std::string_view text, std::pmr::memory_resource* memory)
        : original_(text, memory), added_(memory), pieces_(memory), bytes_(text.size()) {
        if (!text.empty()) pieces_.push_back({false, 0, text.size()});
    }
    std::size_t size() const noexcept { return bytes_; }
    void replace(std::size_t position, std::size_t removed, std::string_view inserted) {
        checkRange(size(), position, removed);
        const auto first = splitAt(position);
        const auto past = splitAt(position + removed);
        pieces_.erase(pieces_.begin() + first, pieces_.begin() + past);
        if (!inserted.empty()) {
            const auto start = added_.size();
            added_.append(inserted);
            pieces_.insert(pieces_.begin() + first, Piece{true, start, inserted.size()});
        }
        // Only boundaries adjacent to the changed interval can coalesce.
        auto join = first;
        if (join && join < pieces_.size() && mergeAt(join - 1)) --join;
        if (join < pieces_.size() && join + 1 < pieces_.size()) (void)mergeAt(join);
        bytes_ = bytes_ - removed + inserted.size();
    }
    void copyTo(std::size_t position, std::span<char> output) const {
        checkRange(size(), position, output.size());
        for (const auto& piece : pieces_) {
            if (output.empty()) break;
            if (position >= piece.length) { position -= piece.length; continue; }
            const auto length = std::min(output.size(), piece.length - position);
            const auto& storage = piece.added ? added_ : original_;
            copyBytes(output.data(), storage.data() + piece.offset + position, length);
            output = output.subspan(length);
            position = 0;
        }
    }
    Structure structure() const noexcept {
        std::size_t total{};
        bool valid = true;
        for (std::size_t i = 0; i < pieces_.size(); ++i) {
            const auto& p = pieces_[i];
            const auto length = p.added ? added_.size() : original_.size();
            valid &= p.length > 0 && p.offset <= length && p.length <= length - p.offset;
            if (i) valid &= !adjacent(pieces_[i - 1], p);
            total += p.length;
        }
        return {pieces_.size(), pieces_.empty() ? 0u : 1u, valid && total == bytes_};
    }

private:
    struct Piece { bool added; std::size_t offset, length; };
    static bool adjacent(const Piece& left, const Piece& right) noexcept {
        return left.added == right.added && left.offset + left.length == right.offset;
    }
    bool mergeAt(std::size_t index) {
        if (!adjacent(pieces_[index], pieces_[index + 1])) return false;
        pieces_[index].length += pieces_[index + 1].length;
        pieces_.erase(pieces_.begin() + index + 1);
        return true;
    }
    std::size_t splitAt(std::size_t position) {
        for (std::size_t i = 0; i < pieces_.size(); ++i) {
            const auto piece = pieces_[i];
            if (!position) return i;
            if (position < piece.length) {
                pieces_[i].length = position;
                pieces_.insert(pieces_.begin() + i + 1, Piece{piece.added, piece.offset + position, piece.length - position});
                return i + 1;
            }
            position -= piece.length;
        }
        if (position) throw std::logic_error("piece lookup");
        return pieces_.size();
    }
    std::pmr::string original_, added_;
    std::pmr::vector<Piece> pieces_;
    std::size_t bytes_{};
};

inline std::uint64_t random64(std::uint64_t& state) noexcept {
    auto value = (state += 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

// Chunked implicit treap rope with subtree byte weights. Initial/inserted
// chunks are at most 4 KiB; splitting a chunk copies at most that chunk.
class Rope {
    struct Node;
    struct DeleteNode { void operator()(Node* node) const noexcept; };
    using Link = std::unique_ptr<Node, DeleteNode>;
    struct Node {
        Node(std::string_view bytes, std::uint64_t rank, std::pmr::memory_resource* memory)
            : resource(memory), text(bytes, memory), priority(rank), weight(bytes.size()) {}
        std::pmr::memory_resource* resource;
        std::pmr::string text;
        std::uint64_t priority;
        std::size_t weight;
        Link left, right;
    };

public:
    Rope(std::string_view text, std::pmr::memory_resource* memory) : memory_(memory), root_(chunks(text)) {}
    std::size_t size() const noexcept { return weight(root_); }
    void replace(std::size_t position, std::size_t removed, std::string_view inserted) {
        checkRange(size(), position, removed);
        if (!removed && inserted.empty()) return;
        auto [left, tail] = split(std::move(root_), position);
        auto [retired, right] = split(std::move(tail), removed);
        retired.reset();
        root_ = merge(merge(std::move(left), chunks(inserted)), std::move(right));
    }
    void copyTo(std::size_t position, std::span<char> output) const {
        checkRange(size(), position, output.size());
        if (!output.empty()) copy(root_.get(), position, output);
    }
    Structure structure() const noexcept {
        const auto checked = audit(root_.get());
        return {checked.nodes, checked.depth, checked.valid && checked.bytes == size()};
    }

private:
    static constexpr std::size_t chunk_bytes = 4096;
    static std::size_t weight(const Link& node) noexcept { return node ? node->weight : 0; }
    static void refresh(Node& node) noexcept {
        node.weight = weight(node.left) + node.text.size() + weight(node.right);
    }
    Link make(std::string_view text, std::uint64_t priority) {
        auto* memory = static_cast<Node*>(memory_->allocate(sizeof(Node), alignof(Node)));
        try { return Link(std::construct_at(memory, text, priority, memory_)); }
        catch (...) { memory_->deallocate(memory, sizeof(Node), alignof(Node)); throw; }
    }
    Link chunks(std::string_view text) {
        Link result;
        while (!text.empty()) {
            const auto count = std::min(text.size(), chunk_bytes);
            result = merge(std::move(result), make(text.substr(0, count), random64(random_)));
            text.remove_prefix(count);
        }
        return result;
    }
    static Link merge(Link left, Link right) {
        if (!left) return right;
        if (!right) return left;
        if (left->priority >= right->priority) {
            left->right = merge(std::move(left->right), std::move(right));
            refresh(*left);
            return left;
        }
        right->left = merge(std::move(left), std::move(right->left));
        refresh(*right);
        return right;
    }
    std::pair<Link, Link> split(Link node, std::size_t position) {
        if (!node) return {};
        const auto left_bytes = weight(node->left);
        const auto chunk_end = left_bytes + node->text.size();
        if (position < left_bytes) {
            auto [left, rest] = split(std::move(node->left), position);
            node->left = std::move(rest);
            refresh(*node);
            return {std::move(left), std::move(node)};
        }
        if (position > chunk_end) {
            auto [rest, right] = split(std::move(node->right), position - chunk_end);
            node->right = std::move(rest);
            refresh(*node);
            return {std::move(node), std::move(right)};
        }
        if (position == left_bytes) {
            auto left = std::move(node->left);
            refresh(*node);
            return {std::move(left), std::move(node)};
        }
        if (position == chunk_end) {
            auto right = std::move(node->right);
            refresh(*node);
            return {std::move(node), std::move(right)};
        }
        const auto offset = position - left_bytes;
        const std::string_view text(node->text);
        // Inherit priority so split descendants remain below original ancestors.
        auto prefix = make(text.substr(0, offset), node->priority);
        auto suffix = make(text.substr(offset), node->priority);
        auto left = merge(std::move(node->left), std::move(prefix));
        auto right = merge(std::move(suffix), std::move(node->right));
        return {std::move(left), std::move(right)};
    }
    static void copy(const Node* node, std::size_t position, std::span<char> output) {
        if (output.empty()) return;
        if (!node) throw std::logic_error("rope read");
        const auto left_bytes = weight(node->left);
        if (position < left_bytes) {
            const auto count = std::min(output.size(), left_bytes - position);
            copy(node->left.get(), position, output.first(count));
            output = output.subspan(count);
            position = 0;
        } else position -= left_bytes;
        if (output.empty()) return;
        if (position < node->text.size()) {
            const auto count = std::min(output.size(), node->text.size() - position);
            copyBytes(output.data(), node->text.data() + position, count);
            output = output.subspan(count);
            position = 0;
        } else position -= node->text.size();
        if (!output.empty()) copy(node->right.get(), position, output);
    }
    struct Audit { std::size_t bytes{}, nodes{}, depth{}; bool valid = true; };
    static Audit audit(const Node* node) noexcept {
        if (!node) return {};
        const auto left = audit(node->left.get()), right = audit(node->right.get());
        const auto bytes = left.bytes + right.bytes + node->text.size();
        return {bytes, left.nodes + right.nodes + 1, std::max(left.depth, right.depth) + 1,
            left.valid && right.valid && !node->text.empty() && node->text.size() <= chunk_bytes &&
            bytes == node->weight && (!node->left || node->left->priority <= node->priority) &&
            (!node->right || node->right->priority <= node->priority)};
    }

    std::pmr::memory_resource* memory_;
    std::uint64_t random_ = 0x726f7065ull;
    Link root_;
};

inline void Rope::DeleteNode::operator()(Node* node) const noexcept {
    if (!node) return;
    auto* resource = node->resource;
    std::destroy_at(node);
    resource->deallocate(node, sizeof(Node), alignof(Node));
}

} // namespace graphics_ui::study::document
