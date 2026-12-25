#pragma once
// Variable-length bytes: text_heap.bin (message bodies, descriptions) and compressed_archive.bin. Records elsewhere
// hold a TextRef{offset,length}; the bytes live here, appended once and never moved.
#include "storage/FileUtil.h"

namespace sw {

struct TextRef {
    uint64_t offset = 0;
    uint32_t length = 0;
};

class TextHeap {
public:
    TextHeap(std::string file, std::string kind) : file_(std::move(file)), kind_(std::move(kind)) {}
    void open(const fs::path& dir) {
        path_ = dir / file_;
        if (!fs::exists(path_)) {
            FileHeader h;
            h.kind = kind_;
            h.createdMs = h.updatedMs = nowMs();
            atomicWrite(path_, h.encode());
        } else {
            std::ifstream in(path_, std::ios::binary);
            Blob h(FileHeader::SIZE, 0);
            in.read(reinterpret_cast<char*>(h.data()), FileHeader::SIZE);
            FileHeader::decode(h, kind_);
        }
        io_.open(path_, std::ios::binary | std::ios::in | std::ios::out);
        reload();
    }
    void reload() {
        Blob b = readAll(path_);
        data_.assign(b.begin() + FileHeader::SIZE, b.end());
    }
    TextRef reserve(const std::string& s) {  // RAM only; Txn writes the bytes
        TextRef r{data_.size(), static_cast<uint32_t>(s.size())};
        data_.append(s);
        return r;
    }
    void truncate(uint64_t n) { data_.resize(n); }
    std::string read(TextRef r) const {
        return r.offset + r.length <= data_.size() ? data_.substr(r.offset, r.length)
                                                   : std::string("[text unavailable]");
    }
    void writeAt(uint64_t offset, const Blob& b) {
        io_.clear();
        io_.seekp(static_cast<long>(FileHeader::SIZE + offset));
        io_.write(reinterpret_cast<const char*>(b.data()), static_cast<long>(b.size()));
        dirty_ = true;
    }
    void flush() {
        if (dirty_) {
            io_.flush();
            if (!io_) throw std::runtime_error("disk write failed: " + file_);
            dirty_ = false;
        }
    }
    void sync() {
        flush();
        syncFile(path_);
    }
    uint64_t size() const { return data_.size(); }

private:
    std::string file_, kind_;
    fs::path path_;
    std::fstream io_;
    std::string data_;
    bool dirty_ = false;
};

}  // namespace sw
