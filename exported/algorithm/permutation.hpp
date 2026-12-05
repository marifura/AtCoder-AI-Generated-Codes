#pragma once
// 出典: https://github.com/marifura/AtCoder-AI-Generated-Codes/blob/main/exported/algorithm/permutation.hpp

#include <cstddef>
#include <initializer_list>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

class PermutationCycles;

// 0 以上 N 未満の整数の全単射。p[i] は位置 i の値、p.position(x) は値 x の位置。
// 構築と結果を新しく作る演算は O(N)、順引き・逆引き・交換は O(1)。
// 空置換を許す。不正な置換・長さの不一致は invalid_argument、
// 範囲外の位置・値へのアクセスは out_of_range。
class Permutation {
    std::vector<int> values_;
    std::vector<int> positions_;

    template <class T>
    static std::vector<T> reorder(const std::vector<T>& a, const std::vector<int>& sources) {
        if (a.size() != sources.size()) throw std::invalid_argument("配列と置換の長さが異なります");
        std::vector<T> result;
        result.reserve(a.size());
        for (int from : sources) result.push_back(a[from]);
        return result;
    }

public:
    Permutation() = default;
    explicit Permutation(std::vector<int> values) : values_(std::move(values)) {
        if (values_.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw std::length_error("置換の長さが int の上限を超えています");
        positions_.assign(size(), -1);
        for (int i = 0; i < size(); ++i) {
            const int x = values_[i];
            if (x < 0 || x >= size()) throw std::invalid_argument("置換の値が範囲外です");
            if (positions_[x] != -1) throw std::invalid_argument("置換の値が重複しています");
            positions_[x] = i;
        }
    }
    Permutation(std::initializer_list<int> values) : Permutation(std::vector<int>(values)) {}

    Permutation(const Permutation&) = default;
    Permutation(Permutation&&) noexcept = default;
    Permutation& operator=(Permutation other) noexcept {
        values_.swap(other.values_);
        positions_.swap(other.positions_);
        return *this;
    }
    bool operator==(const Permutation& other) const { return values_ == other.values_; }

    static Permutation identity(int n) {
        if (n < 0) throw std::invalid_argument("置換の長さが負です");
        std::vector<int> values(n);
        std::iota(values.begin(), values.end(), 0);
        return Permutation(std::move(values));
    }

    int size() const noexcept { return static_cast<int>(values_.size()); }
    int operator[](int i) const { return values_.at(i); }
    int position(int x) const { return positions_.at(x); }
    std::vector<int> to_vector() const { return values_; }
    Permutation inverse() const {
        Permutation result(*this);
        result.values_.swap(result.positions_);
        return result;
    }

    void swap_positions(int i, int j) {
        const int x = (*this)[i], y = (*this)[j];
        std::swap(values_[i], values_[j]);
        std::swap(positions_[x], positions_[y]);
    }
    void swap_values(int x, int y) { swap_positions(position(x), position(y)); }

    // p.gather(a) は b[i] = a[p[i]]、p.scatter(a) は b[p[i]] = a[i]。
    // 要素型はコピー構築可能であること。
    template <class T>
    std::vector<T> gather(const std::vector<T>& a) const { return reorder(a, values_); }
    template <class T>
    std::vector<T> scatter(const std::vector<T>& a) const { return reorder(a, positions_); }

    // p.compose(q)[i] = p[q[i]]。右の置換 q を先に適用する。
    Permutation compose(const Permutation& q) const { return Permutation(q.gather(values_)); }
    // p.relative(q)[i] は q[i] が p に現れる位置。p.compose(p.relative(q)) == q。
    Permutation relative(const Permutation& q) const { return Permutation(q.gather(positions_)); }

    PermutationCycles decompose() const;
    Permutation power(long long k) const;

    // 昇順に並べる最小隣接交換回数。フェニック木で O(N log N)、領域 O(N)。
    long long inversion_count() const {
        std::vector<int> counts(values_.size() + 1);
        long long result = 0;
        for (auto it = values_.rbegin(); it != values_.rend(); ++it) {
            // 右側にある、自分より小さい値の個数を加える。
            for (std::size_t j = *it; j > 0; j -= j & -j) result += counts[j];
            for (std::size_t j = static_cast<std::size_t>(*it) + 1; j < counts.size(); j += j & -j)
                ++counts[j];
        }
        return result;
    }
};

// 構築時点の置換を O(N) 時間・領域でサイクル分解する。元の置換を交換しても独立。
// 例: Permutation p{2, 0, 1, 4, 3}; auto d = p.decompose();
//     d.jump(2, -1) は 0。p.swap_positions(0, 1) 後の照会には改めて p.decompose() を使う。
class PermutationCycles {
    struct Location { int cycle_id, offset; };
    std::vector<std::vector<int>> cycles_;
    std::vector<Location> locations_;

public:
    explicit PermutationCycles(const Permutation& p) : locations_(p.size(), Location{-1, 0}) {
        for (int start = 0; start < p.size(); ++start) {
            if (locations_[start].cycle_id != -1) continue;
            const int id = static_cast<int>(cycles_.size());
            auto& cycle = cycles_.emplace_back();
            int v = start;
            do {
                locations_[v] = {id, static_cast<int>(cycle.size())};
                cycle.push_back(v);
                v = p[v];
            } while (v != start);
        }
    }

    PermutationCycles(const PermutationCycles&) = default;
    PermutationCycles(PermutationCycles&&) noexcept = default;
    PermutationCycles& operator=(PermutationCycles other) noexcept {
        cycles_.swap(other.cycles_);
        locations_.swap(other.locations_);
        return *this;
    }

    // 固定点も含む。各列は最小要素から置換をたどる順で、列同士も先頭要素の昇順。
    const std::vector<std::vector<int>>& cycles() const & noexcept { return cycles_; }
    std::vector<std::vector<int>> cycles() && {
        locations_.clear();
        return std::move(cycles_);
    }
    std::vector<std::vector<int>> cycles() const && { return cycles_; }

    // k 回進んだ先を O(1) で返す。負なら逆向き。剰余を先に取り、符号反転を避ける。
    int jump(int i, long long k) const {
        const auto [id, offset] = locations_.at(i);
        const auto& cycle = cycles_[id];
        const auto length = static_cast<long long>(cycle.size());
        long long index = (offset + k % length) % length;
        if (index < 0) index += length;
        return cycle[index];
    }

    // 置換全体の k 乗を O(N) で返す。0 乗は恒等置換。
    Permutation power(long long k) const {
        std::vector<int> result(locations_.size());
        for (int i = 0; i < static_cast<int>(result.size()); ++i) result[i] = jump(i, k);
        return Permutation(std::move(result));
    }

    // 昇順に並べる最小の任意交換回数と、偶置換なら +1、奇置換なら -1 の符号。
    int min_swaps() const noexcept { return static_cast<int>(locations_.size() - cycles_.size()); }
    int sign() const noexcept { return min_swaps() % 2 == 0 ? 1 : -1; }

    // 位数はサイクル長の最小公倍数。空置換は 1。表現できないときは overflow_error。
    long long order() const {
        long long result = 1;
        for (const auto& cycle : cycles_) {
            const auto length = static_cast<long long>(cycle.size());
            const long long factor = length / std::gcd(result, length);
            if (result > std::numeric_limits<long long>::max() / factor)
                throw std::overflow_error("置換の位数が long long の上限を超えています");
            result *= factor;
        }
        return result;
    }
};

inline PermutationCycles Permutation::decompose() const { return PermutationCycles(*this); }
inline Permutation Permutation::power(long long k) const { return decompose().power(k); }
