#pragma once
// 13. Huffman coding. Own code.
//
// Common bytes get short codes and rare bytes long ones. The two rarest nodes are joined again
// and again (a min-heap finds them) until one tree is left; a byte's depth is its code length.
// Codes are then handed out in "canonical" order: only the lengths need storing, and the decoder
// can rebuild the same codes from them.
//
// Output: symbol count u16 | (byte, code length) per symbol | the coded bits, high bit first
#include <array>
#include <cstdint>
#include <vector>
#include "structures/Heap.h"
#include "structures/Sort.h"
namespace sw {
using HuffmanCode = std::pair<uint8_t, uint8_t>;  // byte, code length

inline std::vector<HuffmanCode> huffmanLengths(const std::vector<uint8_t>& raw) {
    struct Node {
        uint64_t count;
        int id, left, right;
    };
    std::array<uint64_t, 256> count{};
    for (uint8_t b : raw)
        ++count[b];
    auto rarer = [](const Node& a, const Node& b) {
        return a.count < b.count || (a.count == b.count && a.id < b.id);
    };
    Heap<Node, decltype(rarer)> heap(rarer);
    std::vector<Node> all;
    std::vector<uint8_t> symbol;
    for (int b = 0; b < 256; ++b)
        if (count[static_cast<size_t>(b)]) {
            Node n{count[static_cast<size_t>(b)], static_cast<int>(all.size()), -1, -1};
            all.push_back(n);
            symbol.push_back(static_cast<uint8_t>(b));
            heap.push(n);
        }
    std::vector<HuffmanCode> out;
    if (all.size() == 1) return {{symbol[0], 1}};  // a lone byte still needs one bit
    while (heap.size() > 1) {
        Node a = heap.pop(), b = heap.pop();
        Node joined{a.count + b.count, static_cast<int>(all.size()), a.id, b.id};
        all.push_back(joined);
        heap.push(joined);
    }
    std::vector<uint8_t> depth(all.size(), 0);
    for (size_t i = all.size(); i-- > 0;)  // parents were created after their children
        if (all[i].left >= 0) {
            depth[static_cast<size_t>(all[i].left)] = static_cast<uint8_t>(depth[i] + 1);
            depth[static_cast<size_t>(all[i].right)] = static_cast<uint8_t>(depth[i] + 1);
        } else {
            out.push_back({symbol[i], depth[i]});
        }
    sortArray(out, [](const HuffmanCode& a, const HuffmanCode& b) {
        return a.second < b.second || (a.second == b.second && a.first < b.first);
    });
    return out;
}

inline std::vector<uint8_t> huffmanEncode(const std::vector<uint8_t>& raw) {
    auto lengths = huffmanLengths(raw);
    std::array<uint64_t, 256> code{};
    std::array<uint8_t, 256> bits{};
    std::vector<uint8_t> out{static_cast<uint8_t>(lengths.size()), static_cast<uint8_t>(lengths.size() >> 8)};
    uint64_t next = 0;
    uint8_t previous = 0;
    for (auto& [byte, len] : lengths) {
        next <<= len - previous;
        previous = len;
        code[byte] = next++;
        bits[byte] = len;
        out.push_back(byte);
        out.push_back(len);
    }
    uint8_t current = 0;
    int filled = 0;
    for (uint8_t b : raw)
        for (int i = bits[b] - 1; i >= 0; --i) {
            current = static_cast<uint8_t>(current << 1 | ((code[b] >> i) & 1));
            if (++filled == 8) {
                out.push_back(current);
                current = 0;
                filled = 0;
            }
        }
    if (filled) out.push_back(static_cast<uint8_t>(current << (8 - filled)));
    return out;
}

// Returns fewer than originalSize bytes if the data is damaged; it never reads past the end.
inline std::vector<uint8_t> huffmanDecode(const std::vector<uint8_t>& in, size_t originalSize) {
    std::vector<uint8_t> out;
    if (in.size() < 2) return out;
    size_t symbols = static_cast<size_t>(in[0] | in[1] << 8), at = 2;
    if (symbols > 256 || in.size() < 2 + symbols * 2) return out;
    // For each length: the first code of that length and where its symbols start.
    std::array<uint64_t, 65> first{}, amount{};
    std::array<size_t, 65> start{};
    std::vector<uint8_t> order;
    uint8_t last = 0;
    for (size_t i = 0; i < symbols; ++i, at += 2) {
        uint8_t len = in[at + 1];
        if (len == 0 || len > 64 || len < last) return out;
        last = len;
        if (!amount[len]++) start[len] = i;
        order.push_back(in[at]);
    }
    uint64_t next = 0;
    for (size_t len = 1; len <= 64; ++len) {
        next = (next + amount[len - 1]) << 1;
        first[len] = next;
    }
    uint64_t code = 0;
    size_t len = 0;
    for (; at < in.size() && out.size() < originalSize; ++at)
        for (int bit = 7; bit >= 0 && out.size() < originalSize; --bit) {
            code = code << 1 | ((in[at] >> bit) & 1);
            if (++len > last) return out;
            if (amount[len] && code >= first[len] && code - first[len] < amount[len]) {
                out.push_back(order[start[len] + static_cast<size_t>(code - first[len])]);
                code = 0;
                len = 0;
            }
        }
    return out;
}
}  // namespace sw
