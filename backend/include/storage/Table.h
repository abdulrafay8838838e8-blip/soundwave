#pragma once
// A fixed-size-record file plus its in-memory rows.
//
//   byte offset of record n = 64 + n * SLOT      (SLOT = T::SIZE + 4 bytes of CRC-32)
//
// Record ids are 1-based, so record id -> file offset is a single multiplication.
// Rows are never moved; deletion is a flag inside the record.
#include <memory>
#include "structures/Structures.h"
#include "storage/FileUtil.h"

namespace sw {

class ITable {
public:
    virtual ~ITable() = default;
    virtual const std::string& name() const = 0;
    virtual void open(const fs::path& dir) = 0;
    virtual void writeImage(uint64_t index, const Blob& image) = 0;    // disk only
    virtual void restoreImage(uint64_t index, const Blob& image) = 0;  // disk + RAM (recovery)
    virtual void flush() = 0;
    virtual void sync() = 0;
    virtual void loadRows(std::vector<uint64_t>& corrupt) = 0;
    virtual uint64_t count() const = 0;
    virtual uint32_t recordSize() const = 0;
    virtual fs::path path() const = 0;
};

template <class T>
class Table : public ITable {
public:
    static constexpr size_t SLOT = T::SIZE + 4;

    Table(std::string file, std::string kind) : file_(std::move(file)), kind_(std::move(kind)) {}

    const std::string& name() const override { return file_; }
    fs::path path() const override { return path_; }
    uint64_t count() const override { return rows_.size(); }
    uint32_t recordSize() const override { return SLOT; }

    void open(const fs::path& dir) override {
        path_ = dir / file_;
        header_.kind = kind_;
        header_.recordSize = SLOT;
        if (!fs::exists(path_)) {
            header_.createdMs = header_.updatedMs = nowMs();
            atomicWrite(path_, header_.encode());
        } else {
            std::ifstream in(path_, std::ios::binary);
            Blob h(FileHeader::SIZE, 0);
            in.read(reinterpret_cast<char*>(h.data()), FileHeader::SIZE);
            try {
                header_ = FileHeader::decode(h, kind_);
            } catch (const CorruptData& e) {
                throw CorruptData(file_ + ": " + e.what());
            }
            if (header_.recordSize != SLOT) throw CorruptData(file_ + ": record size changed; a migration is needed");
        }
        io_.open(path_, std::ios::binary | std::ios::in | std::ios::out);
        if (!io_) throw std::runtime_error("cannot open " + file_);
    }

    // Reads every slot. Bad slots are reported, kept as inactive placeholders in RAM and
    // left untouched on disk so the caller can repair them from the journal.
    void loadRows(std::vector<uint64_t>& corrupt) override {
        Blob all = readAll(path_);
        uint64_t n = (all.size() - FileHeader::SIZE) / SLOT;
        rows_.clear();
        rows_.reserve(n);
        for (uint64_t i = 0; i < n; ++i) {
            const uint8_t* p = all.data() + FileHeader::SIZE + i * SLOT;
            if (crc32(p, T::SIZE) == ByteReader(p + T::SIZE, 4).u32()) {
                ByteReader r(p, T::SIZE);
                rows_.push_back(T::decode(r));
            } else {
                corrupt.push_back(i);
                rows_.push_back(T{});
            }
        }
        header_.count = n;
    }

    // --- reads (shared lock) ---
    const T* get(uint32_t id) const { return id >= 1 && id <= rows_.size() ? &rows_[id - 1] : nullptr; }
    const DynArray<T>& rows() const { return rows_; }
    uint32_t nextId() const { return static_cast<uint32_t>(rows_.size()) + 1; }

    // --- RAM changes, driven only by Txn under the exclusive lock ---
    void setRow(uint32_t id, const T& row) {
        if (id == rows_.size() + 1)
            rows_.push_back(row);
        else
            rows_[id - 1] = row;
    }
    void truncateRows(size_t n) {
        while (rows_.size() > n)
            rows_.pop_back();
    }

    static Blob image(const T& row) {
        ByteWriter w;
        row.encode(w);
        if (w.out.size() != T::SIZE) throw std::logic_error("record encoder size mismatch");
        w.u32(crc32(w.out));
        return w.out;
    }

    void writeImage(uint64_t index, const Blob& img) override {
        io_.clear();
        io_.seekp(static_cast<long>(FileHeader::SIZE + index * SLOT));
        io_.write(reinterpret_cast<const char*>(img.data()), static_cast<long>(img.size()));
        if (index + 1 > header_.count) header_.count = index + 1;
        dirty_ = true;
    }
    void restoreImage(uint64_t index, const Blob& img) override {
        if (img.size() != SLOT) throw CorruptData(file_ + ": journal image has the wrong size");
        writeImage(index, img);
        if (index < rows_.size()) {
            ByteReader r(img.data(), T::SIZE);
            rows_[index] = T::decode(r);
        }
    }
    void flush() override {
        if (!dirty_) return;
        header_.updatedMs = nowMs();
        Blob h = header_.encode();
        io_.seekp(0);
        io_.write(reinterpret_cast<const char*>(h.data()), FileHeader::SIZE);
        io_.flush();
        if (!io_) throw std::runtime_error("disk write failed: " + file_);
        dirty_ = false;
    }
    void sync() override {
        flush();
        syncFile(path_);
    }

private:
    std::string file_, kind_;
    fs::path path_;
    FileHeader header_;
    std::fstream io_;
    DynArray<T> rows_;
    bool dirty_ = false;
};

}  // namespace sw
