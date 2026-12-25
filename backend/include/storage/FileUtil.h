#pragma once
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include "storage/Bytes.h"

namespace sw {
namespace fs = std::filesystem;

inline uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

// std::fstream can flush to the OS but cannot force the OS to flush to the disk,
// so durability needs this one POSIX call.
inline void syncFile(const fs::path& p) {
    int fd = ::open(p.c_str(), O_RDONLY);
    if (fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
}

inline Blob readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw CorruptData("cannot open " + p.filename().string());
    f.seekg(0, std::ios::end);
    Blob b(static_cast<size_t>(f.tellg()));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(b.data()), static_cast<long>(b.size()));
    return b;
}

// Write to a temporary file, sync it, then rename over the old one. rename() is
// atomic, so a crash leaves either the whole old file or the whole new file.
inline void atomicWrite(const fs::path& p, const Blob& b) {
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(b.data()), static_cast<long>(b.size()));
        f.flush();
        if (!f) throw std::runtime_error("disk write failed: " + p.filename().string());
    }
    syncFile(tmp);
    fs::rename(tmp, p);
    syncFile(p.parent_path());
}

// The 64-byte header at the start of every SOUNDWAVE file.
//   0 magic "SNDW" | 4 version u16 | 6 headerSize u16 | 8 fileKind char[4]
//  12 recordSize u32 | 16 count u64 | 24 createdMs u64 | 32 updatedMs u64
//  40 payloadCrc u32 (whole-file formats; 0 for record files) | 44 reserved[16] | 60 headerCrc u32
struct FileHeader {
    static constexpr size_t SIZE = 64;
    static constexpr uint16_t VERSION = 1;
    std::string kind;
    uint16_t version = VERSION;
    uint32_t recordSize = 0;
    uint64_t count = 0, createdMs = 0, updatedMs = 0;
    uint32_t payloadCrc = 0;

    Blob encode() const {
        ByteWriter w;
        w.text("SNDW", 4);
        w.u16(version);
        w.u16(SIZE);
        w.text(kind, 4);
        w.u32(recordSize);
        w.u64(count);
        w.u64(createdMs);
        w.u64(updatedMs);
        w.u32(payloadCrc);
        w.out.resize(60, 0);
        w.u32(crc32(w.out));
        return w.out;
    }
    static FileHeader decode(const Blob& b, const std::string& kind) {
        if (b.size() < SIZE) throw CorruptData("file is shorter than its header");
        ByteReader r(b.data(), SIZE);
        if (r.text(4) != "SNDW") throw CorruptData("bad magic: not a SOUNDWAVE file");
        FileHeader h;
        h.version = r.u16();
        if (r.u16() != SIZE) throw CorruptData("unexpected header size");
        h.kind = r.text(4);
        h.recordSize = r.u32();
        h.count = r.u64();
        h.createdMs = r.u64();
        h.updatedMs = r.u64();
        h.payloadCrc = r.u32();
        if (crc32(b.data(), 60) != ByteReader(b.data() + 60, 4).u32()) throw CorruptData("header checksum mismatch");
        if (h.version != VERSION) throw CorruptData("unsupported file version " + std::to_string(h.version));
        if (h.kind != kind) throw CorruptData("wrong file kind: expected " + kind + ", found " + h.kind);
        return h;
    }
};

// Whole-file format: header + payload, replaced atomically, one checksum over the payload.
// Used for config, model weights, caches and indexes, which are always rewritten as a unit.
inline void writeWhole(const fs::path& p, const std::string& kind, uint64_t count, const Blob& payload) {
    FileHeader h;
    h.kind = kind;
    h.count = count;
    h.createdMs = h.updatedMs = nowMs();
    h.payloadCrc = crc32(payload);
    Blob b = h.encode();
    b.insert(b.end(), payload.begin(), payload.end());
    atomicWrite(p, b);
}
inline Blob readWhole(const fs::path& p, const std::string& kind, FileHeader* out = nullptr) {
    Blob b = readAll(p);
    FileHeader h = FileHeader::decode(b, kind);
    Blob payload(b.begin() + FileHeader::SIZE, b.end());
    if (crc32(payload) != h.payloadCrc) throw CorruptData(p.filename().string() + ": payload checksum mismatch");
    if (out) *out = h;
    return payload;
}

}  // namespace sw
