#pragma once
// 出典: https://github.com/marifura/AtCoder-AI-Generated-Codes/blob/main/exported/algorithm/dynamic_permutation.hpp

#include <cstddef>
#include <initializer_list>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "permutation.hpp"
#include "prime.hpp"

// 互換による更新と、現在の置換を k 回適用した行き先の照会を扱う。添字・値は 0 始まり。
// 構築は O(N) 時間・領域。jump・cycle_length は償却 O(log(N+1))、order は O(1)。
// order_mod は法の初回設定・変更に O(N)、同じ法なら O(1)。
// 交換は通常は償却 O(log(N+1))、法の設定後は償却 O(log²(N+1))。
class DynamicPermutation {
    static constexpr int none = -1;
    struct Node {
        int child[2] = {none, none};
        int parent = none;
        int size = 1;
    };
    class ModularOrder {
        prime::Sieve sieve_;
        // p^e で割り切れるサイクル長（異なる長さのみ）の個数を p^e-1 番に保持する。
        std::vector<int> power_counts_;
        // p^e がいずれかのサイクル長を割るときだけ、その葉に素数 p を掛ける。
        std::vector<long long> products_;
        long long mod_;

        template <class F>
        void for_each_prime_power(int length, F visit) const noexcept {
            while (length > 1) {
                const int p = sieve_.smallest_factor(length);
                int power = 1;
                do {
                    length /= p;
                    power *= p;
                    visit(power, p);
                } while (length % p == 0);
            }
        }
        long long children_product(std::size_t node) const noexcept {
            return static_cast<long long>(
                static_cast<__uint128_t>(products_[2 * node]) * products_[2 * node + 1] % mod_);
        }

    public:
        ModularOrder(const std::vector<int>& length_counts, long long mod)
            : sieve_(static_cast<int>(length_counts.size())),
              power_counts_(length_counts.size()), products_(2 * length_counts.size()), mod_(mod) {
            for (std::size_t i = 0; i < length_counts.size(); ++i) {
                if (length_counts[i] == 0) continue;
                for_each_prime_power(static_cast<int>(i + 1), [this](int power, int) {
                    ++power_counts_[power - 1];
                });
            }
            set_mod(mod);
        }
        void set_mod(long long mod) noexcept {
            mod_ = mod;
            const std::size_t n = power_counts_.size();
            for (std::size_t i = 0; i < n; ++i) {
                products_[n + i] = power_counts_[i] == 0
                    ? 1 : sieve_.smallest_factor(static_cast<int>(i + 1)) % mod_;
            }
            for (std::size_t end = n; end > 1; --end)
                products_[end - 1] = children_product(end - 1);
        }
        long long mod() const noexcept { return mod_; }
        long long value() const noexcept { return products_[1]; }

        void change_length(int length, int delta) noexcept {
            for_each_prime_power(length, [this, delta](int power, int p) {
                int& count = power_counts_[power - 1];
                const bool was_present = count != 0;
                count += delta;
                if (was_present == (count != 0)) return;

                std::size_t node = power_counts_.size() + (power - 1);
                long long value = count == 0 ? 1 : p % mod_;
                while (products_[node] != value) {
                    products_[node] = value;
                    node /= 2;
                    if (node == 0) break;
                    value = children_product(node);
                }
            });
        }
    };

    // 頂点の値をそのままノード番号とし、木の中間順をサイクルの巡回順にする。
    std::vector<Node> nodes_;
    // 長さ L のサイクルの個数を L-1 番に持つ。LCM 木の対応する葉は、存在すれば L、なければ 1。
    std::vector<int> length_counts_;
    std::vector<long long> lcm_tree_;
    std::optional<ModularOrder> modular_order_;

    explicit DynamicPermutation(std::size_t n) : nodes_(n), length_counts_(n), lcm_tree_(2 * n, 1) {}

    // 正の周期を表現できない部分木だけを 0 とする。後の交換で再び表現可能になることがある。
    static long long bounded_lcm(long long a, long long b) noexcept {
        if (a == 1) return b;
        if (b == 1) return a;
        if (a == 0 || b == 0) return 0;
        const long long reduced = a / std::gcd(a, b);
        return reduced > std::numeric_limits<long long>::max() / b ? 0 : reduced * b;
    }
    long long children_lcm(std::size_t node) const noexcept {
        return bounded_lcm(lcm_tree_[2 * node], lcm_tree_[2 * node + 1]);
    }
    void change_length_count(int length, int delta) noexcept {
        int& count = length_counts_[length - 1];
        const bool was_present = count != 0;
        count += delta;
        if (was_present == (count != 0)) return;
        if (modular_order_) modular_order_->change_length(length, delta);

        std::size_t node = nodes_.size() + (length - 1);
        long long value = count == 0 ? 1 : length;
        while (lcm_tree_[node] != value) {
            lcm_tree_[node] = value;
            node /= 2;
            if (node == 0) break;
            value = children_lcm(node);
        }
    }

    void check_index(int i) const {
        if (i < 0 || i >= size()) throw std::out_of_range("置換の添字が範囲外です");
    }
    int subtree_size(int x) const noexcept { return x == none ? 0 : nodes_[x].size; }
    void pull(int x) noexcept {
        nodes_[x].size = 1 + subtree_size(nodes_[x].child[0]) + subtree_size(nodes_[x].child[1]);
    }
    void set_child(int x, int side, int child) noexcept {
        nodes_[x].child[side] = child;
        if (child != none) nodes_[child].parent = x;
    }

    // 中央値を根にして初期の木を構築する。この再帰の深さは O(log(N+1))。
    int build(const std::vector<int>& cycle, int first, int last, int parent) noexcept {
        if (first == last) return none;
        const int mid = first + (last - first) / 2;
        const int x = cycle[mid];
        nodes_[x].parent = parent;
        nodes_[x].size = last - first;
        nodes_[x].child[0] = build(cycle, first, mid, x);
        nodes_[x].child[1] = build(cycle, mid + 1, last, x);
        return x;
    }

    void rotate(int x) noexcept {
        const int parent = nodes_[x].parent;
        const int grand = nodes_[parent].parent;
        const int side = nodes_[parent].child[1] == x;
        if (grand == none) nodes_[x].parent = none;
        else set_child(grand, nodes_[grand].child[1] == parent, x);
        set_child(parent, side, nodes_[x].child[1 - side]);
        set_child(x, 1 - side, parent);
        pull(parent);
        pull(x);
    }
    void splay(int x) noexcept {
        while (nodes_[x].parent != none) {
            const int parent = nodes_[x].parent;
            const int grand = nodes_[parent].parent;
            if (grand != none) {
                const bool same_side = (nodes_[grand].child[1] == parent) == (nodes_[parent].child[1] == x);
                rotate(same_side ? parent : x);
            }
            rotate(x);
        }
    }

    // 根 x の直後で切り、後半の根を返す。前半は x が根のまま。
    int cut_after_root(int x) noexcept {
        const int suffix = nodes_[x].child[1];
        if (suffix != none) {
            nodes_[suffix].parent = none;
            nodes_[x].child[1] = none;
            pull(x);
        }
        return suffix;
    }

    // 根 x を含む列 [前半, x, 後半] を [後半, 前半, x] に巡回させ、x を根に保つ。
    void make_last(int x) noexcept {
        int tail = cut_after_root(x);
        if (tail == none) return;
        while (nodes_[tail].child[1] != none) tail = nodes_[tail].child[1];
        splay(tail);
        set_child(tail, 1, nodes_[x].child[0]);
        pull(tail);
        set_child(x, 0, tail);
        pull(x);
    }

public:
    DynamicPermutation() = default;
    explicit DynamicPermutation(const Permutation& p) : DynamicPermutation(static_cast<std::size_t>(p.size())) {
        const auto decomposition = p.decompose();
        for (const auto& cycle : decomposition.cycles()) {
            const int length = static_cast<int>(cycle.size());
            build(cycle, 0, length, none);
            ++length_counts_[length - 1];
            lcm_tree_[nodes_.size() + (length - 1)] = length;
        }
        for (std::size_t end = nodes_.size(); end > 1; --end)
            lcm_tree_[end - 1] = children_lcm(end - 1);
    }
    explicit DynamicPermutation(std::vector<int> values)
        : DynamicPermutation(Permutation(std::move(values))) {}
    DynamicPermutation(std::initializer_list<int> values)
        : DynamicPermutation(std::vector<int>(values)) {}

    DynamicPermutation(const DynamicPermutation&) = default;
    DynamicPermutation(DynamicPermutation&&) noexcept = default;
    DynamicPermutation& operator=(DynamicPermutation other) noexcept {
        nodes_.swap(other.nodes_);
        length_counts_.swap(other.length_counts_);
        lcm_tree_.swap(other.lcm_tree_);
        modular_order_.swap(other.modular_order_);
        return *this;
    }

    static DynamicPermutation identity(int n) {
        if (n < 0) throw std::invalid_argument("置換の長さが負です");
        DynamicPermutation result(static_cast<std::size_t>(n));
        if (n > 0) result.length_counts_[0] = n;
        return result;
    }
    int size() const noexcept { return static_cast<int>(nodes_.size()); }

    // i が属するサイクルの長さ。i を根にしたときの部分木がサイクル全体になる。
    int cycle_length(int i) {
        check_index(i);
        splay(i);
        return nodes_[i].size;
    }
    // 全要素が元の位置に戻る最小の正の回数。空置換の周期は 1。
    long long order() const {
        if (nodes_.empty()) return 1;
        if (lcm_tree_[1] == 0) throw std::overflow_error("置換の位数が long long の上限を超えています");
        return lcm_tree_[1];
    }
    // 正の法で周期の余りを返す。交換に備えて、直近の法（1 を除く）での積を保持する。
    long long order_mod(long long mod) {
        if (mod <= 0) throw std::invalid_argument("法は正の整数である必要があります");
        if (mod == 1) return 0;
        if (nodes_.empty()) return 1;
        if (!modular_order_) modular_order_.emplace(length_counts_, mod);
        else if (modular_order_->mod() != mod) modular_order_->set_mod(mod);
        return modular_order_->value();
    }

    // p[a] と p[b] を交換する。互換を右から合成する操作。
    void swap_positions(int a, int b) {
        check_index(a);
        check_index(b);
        if (a == b) return;
        splay(a);
        make_last(a);
        splay(b);
        // a は元の木の根だったので、b を根にして a に親ができれば同じサイクル。
        if (nodes_[a].parent != none) {
            change_length_count(nodes_[b].size, -1);
            const int suffix = cut_after_root(b);
            change_length_count(nodes_[b].size, 1);
            change_length_count(nodes_[suffix].size, 1);
        } else {
            change_length_count(nodes_[a].size, -1);
            change_length_count(nodes_[b].size, -1);
            make_last(b);
            set_child(a, 1, b);
            pull(a);
            change_length_count(nodes_[a].size, 1);
        }
    }

    // 現在の置換で i から k 回進む。負の指数は逆向き。照会でも木を回転する。
    int jump(int i, long long k) {
        if (k == 0) {
            check_index(i);
            return i;
        }
        const int length = cycle_length(i);
        const long long shift = k % length;
        if (shift == 0) return i;
        // 先に剰余を取り、最小の負数にも符号反転を使わず対応する。
        int rank = static_cast<int>((subtree_size(nodes_[i].child[0]) + shift + length) % length);
        int x = i;
        for (;;) {
            const int left_size = subtree_size(nodes_[x].child[0]);
            if (rank == left_size) {
                splay(x);
                return x;
            }
            if (rank < left_size) {
                x = nodes_[x].child[0];
            } else {
                rank -= left_size + 1;
                x = nodes_[x].child[1];
            }
        }
    }

    // 値 a と b が現れる位置を逆引きして交換する。互換を左から合成する操作。
    void swap_values(int a, int b) {
        const int i = jump(a, -1);
        const int j = jump(b, -1);
        swap_positions(i, j);
    }
};
