#pragma once
// 出典: https://github.com/marifura/AtCoder-AI-Generated-Codes/blob/main/exported/algorithm/dynamic_wavelet_matrix.hpp

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

// 挿入・削除・一点代入に対応する動的ウェーブレット行列。
// 添字と順位は 0 始まり、区間は [l, r)。要素数の上限は int の最大値。
// B を T のビット数として、構築は O(BN)、更新・照会は O(B log(N+2))。
// ノード配列の拡張を含む挿入・代入は償却計算量。削除したノードは再利用する。
// 最大要素数を M として、保存領域は O(B(1 + M/64)) ワード、構築時の作業領域は O(N)。
template <std::integral T>
    requires (!std::same_as<T, bool> && std::same_as<T, std::remove_cv_t<T>>)
class DynamicWaveletMatrix {
    using U = std::make_unsigned_t<T>;
    static constexpr int width = std::numeric_limits<U>::digits;
    // 符号ビットを反転し、符号なし整数としての大小関係を元の値の順に合わせる。
    static constexpr U sign_mask = std::is_signed_v<T> ? U{1} << (width - 1) : 0;
    static U encode(T value) noexcept { return static_cast<U>(value) ^ sign_mask; }
    static T decode(U key) noexcept { return static_cast<T>(key ^ sign_mask); }
    static U bit_mask(int h) noexcept { return static_cast<U>(U{1} << h); }

    struct Range {
        int l, r;
        int size() const noexcept { return r - l; }
    };

    // 各段のビット列を葉に詰めた AVL 木。根以外の葉には 32～64 ビットを持たせる。
    class BitVector {
        using Word = std::uint64_t;
        // 64 ビット目への挿入や、隣接する 2 葉の連結に使う。
        using Wide = __uint128_t;
        static constexpr int capacity = 64;
        static constexpr int minimum = capacity / 2;

        struct Node {
            Word bits = 0;
            int child[2] = {-1, -1};
            int length = 0;
            int ones = 0;
            int height = 0;

            Node() = default;
            Node(Word word, int size) : bits(word), length(size), ones(std::popcount(word)) {}
            bool is_leaf() const noexcept { return height == 0; }
        };

        std::vector<Node> nodes_;
        int root_ = 0;
        int free_head_ = -1;

        static Word mask(int length) noexcept {
            return static_cast<Word>((Wide{1} << length) - 1);
        }

        // 葉の分割と併合は常に 2 ノード単位。空きリストには child[0] を使う。
        int allocate() {
            if (free_head_ == -1) {
                nodes_.emplace_back();
                return static_cast<int>(nodes_.size() - 1);
            }
            const int id = free_head_;
            free_head_ = nodes_[id].child[0];
            return id;
        }

        void release(int id) noexcept {
            nodes_[id].child[0] = free_head_;
            free_head_ = id;
        }

        void pull(int id) noexcept {
            Node& node = nodes_[id];
            const Node& left = nodes_[node.child[0]];
            const Node& right = nodes_[node.child[1]];
            node.length = left.length + right.length;
            node.ones = left.ones + right.ones;
            node.height = 1 + std::max(left.height, right.height);
        }

        // 指定側の子を根にする。
        int rotate(int id, int side) noexcept {
            const int top = nodes_[id].child[side];
            nodes_[id].child[side] = nodes_[top].child[1 - side];
            nodes_[top].child[1 - side] = id;
            pull(id);
            pull(top);
            return top;
        }

        int balance(int id) noexcept {
            pull(id);
            Node& node = nodes_[id];
            const int diff = nodes_[node.child[0]].height - nodes_[node.child[1]].height;
            if (-1 <= diff && diff <= 1) return id;
            const int side = diff > 0 ? 0 : 1;
            const Node& child = nodes_[node.child[side]];
            if (nodes_[child.child[side]].height < nodes_[child.child[1 - side]].height) {
                node.child[side] = rotate(node.child[side], 1 - side);
            }
            return rotate(id, side);
        }

        // 下位ビットから順に並んだ列を左右の葉にほぼ等分する。
        void distribute(int id, Wide bits, int length) noexcept {
            const int mid = length / 2;
            const Node& node = nodes_[id];
            nodes_[node.child[0]] = Node(static_cast<Word>(bits) & mask(mid), mid);
            nodes_[node.child[1]] = Node(static_cast<Word>(bits >> mid), length - mid);
            pull(id);
        }

        int repair_leaf(int id, int side) noexcept {
            // 兄弟が内部ノードなら AVL 木の高さ制約によりその両方の子は葉。
            // 一度回転して、短くなった葉と隣の葉を同じ親の下に置く。
            int top = id;
            if (!nodes_[nodes_[id].child[1 - side]].is_leaf()) {
                top = rotate(id, 1 - side);
            }
            Node& node = nodes_[id];
            const Node& left = nodes_[node.child[0]];
            const Node& right = nodes_[node.child[1]];
            const Wide bits = left.bits | (Wide{right.bits} << left.length);
            const int length = left.length + right.length;
            if (length <= capacity) {
                release(node.child[0]);
                release(node.child[1]);
                node = Node(static_cast<Word>(bits), length);
            } else {
                distribute(id, bits, length);
            }
            if (top != id) pull(top);
            return top;
        }

        int build_tree(const std::vector<U>& keys, int h, int l, int r) {
            const int id = allocate();
            if (r - l <= capacity) {
                Word bits = 0;
                for (int i = l; i < r; ++i) {
                    bits |= static_cast<Word>((keys[i] >> h) & 1) << (i - l);
                }
                nodes_[id] = Node(bits, r - l);
            } else {
                const int mid = l + (r - l) / 2;
                nodes_[id].child[0] = build_tree(keys, h, l, mid);
                nodes_[id].child[1] = build_tree(keys, h, mid, r);
                pull(id);
            }
            return id;
        }

        struct Position {
            int ones_before = 0;
            bool bit = false;
        };

        // 編集前の位置 i より前にある 1 の個数も、同じ走査で求める。
        // 挿入時は pos.bit が入力、削除時は取り出したビットが出力。
        int edit(int id, int i, bool inserting, Position& pos) {
            Node& node = nodes_[id];
            if (node.is_leaf()) {
                const Word low = node.bits & mask(i);
                pos.ones_before += std::popcount(low);
                const Wide bits = node.bits;
                if (inserting) {
                    const Wide updated = low | (Wide{pos.bit} << i) | ((bits >> i) << (i + 1));
                    if (node.length == capacity) {
                        node.child[0] = allocate();
                        node.child[1] = allocate();
                        distribute(id, updated, capacity + 1);
                    } else {
                        node = Node(static_cast<Word>(updated), node.length + 1);
                    }
                } else {
                    pos.bit = (bits >> i) & 1;
                    const Wide updated = low | ((bits >> (i + 1)) << i);
                    node = Node(static_cast<Word>(updated), node.length - 1);
                }
                return id;
            }

            const Node& left = nodes_[node.child[0]];
            const int side = i < left.length ? 0 : 1;
            if (side == 1) {
                i -= left.length;
                pos.ones_before += left.ones;
            }
            node.child[side] = edit(node.child[side], i, inserting, pos);
            if (nodes_[node.child[side]].length < minimum) return repair_leaf(id, side);
            return balance(id);
        }

        Position lookup(int i) const noexcept {
            if (i == size()) return {nodes_[root_].ones, false};
            int id = root_;
            Position pos;
            while (!nodes_[id].is_leaf()) {
                const Node& node = nodes_[id];
                const Node& left = nodes_[node.child[0]];
                if (i < left.length) {
                    id = node.child[0];
                } else {
                    i -= left.length;
                    pos.ones_before += left.ones;
                    id = node.child[1];
                }
            }
            const Word bits = nodes_[id].bits;
            pos.ones_before += std::popcount(bits & mask(i));
            pos.bit = (bits >> i) & 1;
            return pos;
        }

        int zeros() const noexcept { return size() - nodes_[root_].ones; }

        // 1 を編集したとき、段全体の 0 の個数は編集前後で等しい。
        int next_index(int i, Position pos) const noexcept {
            return pos.bit ? zeros() + pos.ones_before : i - pos.ones_before;
        }

    public:
        int size() const noexcept { return nodes_.empty() ? 0 : nodes_[root_].length; }

        // h ビット目の列を構築し、次の段で 1 の列が始まる位置を返す。
        int build(const std::vector<U>& keys, int h) {
            nodes_.reserve(2 * (keys.size() / minimum) + 1);
            root_ = build_tree(keys, h, 0, static_cast<int>(keys.size()));
            return zeros();
        }

        // 1 回の挿入で分割される葉は高々 1 枚。編集の途中で再確保しないようにする。
        void prepare_insert() {
            const auto required = std::max<std::size_t>(1, nodes_.size()) + 2;
            if (free_head_ == -1 && nodes_.capacity() < required) {
                nodes_.reserve(std::max(required, nodes_.size() * 2));
            }
            if (nodes_.empty()) nodes_.emplace_back();
        }

        int insert(int i, bool bit) {
            Position pos{0, bit};
            root_ = edit(root_, i, true, pos);
            return next_index(i, pos);
        }

        bool erase(int& i) {
            Position pos;
            root_ = edit(root_, i, false, pos);
            i = next_index(i, pos);
            return pos.bit;
        }

        bool access(int& i) const noexcept {
            const Position pos = lookup(i);
            i = next_index(i, pos);
            return pos.bit;
        }

        // 次の段で 0 側、1 側に対応する半開区間を返す。
        std::pair<Range, Range> partition(Range range) const noexcept {
            const int l1 = lookup(range.l).ones_before;
            const int r1 = lookup(range.r).ones_before;
            const int offset = zeros();
            return {{range.l - l1, range.r - r1}, {offset + l1, offset + r1}};
        }
    };

    std::array<BitVector, width> levels_;

    void check_index(int i) const {
        if (i < 0 || i >= size()) throw std::out_of_range("要素の添字が範囲外です");
    }

    void check_range(int l, int r) const {
        if (l < 0 || l > r || r > size()) throw std::out_of_range("区間が範囲外です");
    }

    void check_rank(int l, int r, int k) const {
        check_range(l, r);
        if (k < 0 || k >= r - l) throw std::out_of_range("区間内の順位が範囲外です");
    }

    // 途中でメモリ確保に失敗して段ごとの長さがずれないよう、先に全段を準備する。
    void prepare_insert() {
        for (auto& level : levels_) level.prepare_insert();
    }

    void insert_prepared(int i, T value) {
        const U key = encode(value);
        for (int h = width - 1; h >= 0; --h) {
            i = levels_[h].insert(i, (key >> h) & 1);
        }
    }

    T select(Range range, int k) const noexcept {
        U key = 0;
        for (int h = width - 1; h >= 0; --h) {
            const auto [zero, one] = levels_[h].partition(range);
            if (k < zero.size()) {
                range = zero;
            } else {
                k -= zero.size();
                key |= bit_mask(h);
                range = one;
            }
        }
        return decode(key);
    }

    int count_less(Range range, T upper) const noexcept {
        const U key = encode(upper);
        int count = 0;
        for (int h = width - 1; h >= 0 && range.l < range.r; --h) {
            const auto [zero, one] = levels_[h].partition(range);
            if ((key >> h) & 1) {
                count += zero.size();
                range = one;
            } else {
                range = zero;
            }
        }
        return count;
    }

public:
    DynamicWaveletMatrix() = default;

    explicit DynamicWaveletMatrix(const std::vector<T>& values) {
        if (values.empty()) return;
        if (values.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("要素数が int の上限を超えています");
        }
        std::vector<U> keys(values.size()), next(values.size());
        std::transform(values.begin(), values.end(), keys.begin(), encode);
        for (int h = width - 1; h >= 0; --h) {
            int one = levels_[h].build(keys, h);
            if (h == 0) break;
            // 各段で 0 の列と 1 の列に安定分割する。
            int zero = 0;
            for (U key : keys) {
                if ((key >> h) & 1) next[one++] = key;
                else next[zero++] = key;
            }
            keys.swap(next);
        }
    }

    DynamicWaveletMatrix(const DynamicWaveletMatrix&) = default;
    DynamicWaveletMatrix(DynamicWaveletMatrix&& other) noexcept {
        levels_.swap(other.levels_);
    }
    DynamicWaveletMatrix& operator=(DynamicWaveletMatrix other) noexcept {
        levels_.swap(other.levels_);
        return *this;
    }

    int size() const noexcept { return levels_.back().size(); }
    bool empty() const noexcept { return size() == 0; }

    // i 番目の直前に挿入する。i == size() なら末尾に追加する。
    void insert(int i, T value) {
        if (i < 0 || i > size()) throw std::out_of_range("挿入位置が範囲外です");
        if (size() == std::numeric_limits<int>::max()) {
            throw std::length_error("要素数が int の上限を超えます");
        }
        prepare_insert();
        insert_prepared(i, value);
    }

    // i 番目の要素を削除し、その値を返す。
    T erase(int i) {
        check_index(i);
        U key = 0;
        for (int h = width - 1; h >= 0; --h) {
            if (levels_[h].erase(i)) key |= bit_mask(h);
        }
        return decode(key);
    }

    void set(int i, T value) {
        check_index(i);
        prepare_insert();
        erase(i);
        insert_prepared(i, value);
    }

    T access(int i) const {
        check_index(i);
        U key = 0;
        for (int h = width - 1; h >= 0; --h) {
            if (levels_[h].access(i)) key |= bit_mask(h);
        }
        return decode(key);
    }

    T kth_smallest(int l, int r, int k) const {
        check_rank(l, r, k);
        return select({l, r}, k);
    }

    T kth_largest(int l, int r, int k) const {
        check_rank(l, r, k);
        return select({l, r}, r - l - 1 - k);
    }

    // [l, r) で upper 未満の要素数を返す。
    int range_freq(int l, int r, T upper) const {
        check_range(l, r);
        return count_less({l, r}, upper);
    }

    // [l, r) で値が [lower, upper) に入る要素数を返す。
    int range_freq(int l, int r, T lower, T upper) const {
        check_range(l, r);
        if (upper < lower) throw std::invalid_argument("値の下限が上限を超えています");
        return count_less({l, r}, upper) - count_less({l, r}, lower);
    }

    // upper 未満の最大値。該当する値がなければ空を返す。
    std::optional<T> prev_value(int l, int r, T upper) const {
        const int count = range_freq(l, r, upper);
        if (count == 0) return std::nullopt;
        return select({l, r}, count - 1);
    }

    // lower 以上の最小値。該当する値がなければ空を返す。
    std::optional<T> next_value(int l, int r, T lower) const {
        const int count = range_freq(l, r, lower);
        if (count == r - l) return std::nullopt;
        return select({l, r}, count);
    }
};
