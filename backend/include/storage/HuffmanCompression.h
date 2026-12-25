#pragma once
// The diagram's "Persistence Codec" box. The coding itself is the students' Huffman.h;
// this wrapper adds what a file needs around it: original size and damage detection.
#include "dsa/Contracts.h"
#include "storage/Bytes.h"
namespace sw {
struct Packed {
    Blob data;
    uint32_t originalSize = 0, originalCrc = 0;
};

inline Packed packBytes(const Blob& raw) {
#ifdef SW_HAS_HUFFMAN
    Packed p;
    p.data = huffmanEncode(raw);
    p.originalSize = static_cast<uint32_t>(raw.size());
    p.originalCrc = crc32(raw);
    return p;
#else
    (void)raw;
    throw NeedsStructure{"Huffman coding", "Huffman.h"};
#endif
}
inline Blob unpackBytes(const Blob& data, uint32_t originalSize, uint32_t originalCrc) {
#ifdef SW_HAS_HUFFMAN
    Blob raw = huffmanDecode(data, originalSize);
    if (raw.size() != originalSize || crc32(raw) != originalCrc)
        throw CorruptData("this snapshot is damaged and cannot be opened");
    return raw;
#else
    (void)data;
    (void)originalSize;
    (void)originalCrc;
    throw NeedsStructure{"Huffman coding", "Huffman.h"};
#endif
}
}  // namespace sw
