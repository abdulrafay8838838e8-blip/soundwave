#pragma once
// Room 5's manager: song vectors in a contiguous dynamic array, an id index over them,
// and embeddings.bin underneath. Changes are made through Txn so they are atomic with
// the song record they belong to.
#include "search/Similarity.h"
#include "storage/IndexFile.h"
#include "storage/Table.h"
#include "storage/TreeIndex.h"
#include "storage/Vector.h"

namespace sw {

class VectorDB {
public:
    Table<VectorItem> table{"embeddings.bin", "EMBD"};

    const VectorArray& items() const { return table.rows(); }
    const VectorItem* find(uint32_t id) const {
        uint32_t s;
        return index_.find(id, s) ? table.get(s) : nullptr;
    }
    bool slotOf(uint32_t id, uint32_t& slot) const { return index_.find(id, slot); }
    size_t size() const { return index_.size(); }
    int indexHeight() const { return index_.height(); }
    uint64_t revision() const { return revision_; }

    uint32_t freshId() const { return maxId_ + 1; }
    uint32_t freeSlot() const { return free_.empty() ? table.nextId() : free_.back(); }
    void noteInsert(uint32_t id, uint32_t slot) {
        if (!free_.empty() && free_.back() == slot) free_.pop_back();
        index_.put(id, slot);
        if (id > maxId_) maxId_ = id;
        ++revision_;
    }
    void noteRemove(uint32_t id, uint32_t slot) {
        index_.remove(id);
        free_.push_back(slot);
        ++revision_;
    }

    void rebuild() {  // from embeddings.bin rows already in RAM
        index_.clear();
        free_.clear();
        maxId_ = 0;
        for (uint32_t s = 1; s <= table.rows().size(); ++s) {
            const VectorItem& it = *table.get(s);
            if (it.id > maxId_) maxId_ = it.id;
            if (it.status)
                index_.put(it.id, s);
            else
                free_.push_back(s);
        }
        ++revision_;
    }
    void saveIndex(const fs::path& dir) const {
        std::vector<IndexEntry> e;
        index_.inorder([&](uint32_t id, uint32_t slot) { e.push_back({id, slot}); });
        writeIndex(dir / "vector_index.bin", "VIDX", e);
    }
    // Problems found, empty when healthy.
    std::vector<std::string> validate() const {
        std::vector<std::string> bad;
        for (uint32_t s = 1; s <= table.rows().size(); ++s) {
            const VectorItem& it = *table.get(s);
            uint32_t at = 0;
            if (it.status && (!index_.find(it.id, at) || at != s))
                bad.push_back("vector " + std::to_string(it.id) + " is missing from the index");
            if (it.status)
                for (float f : it.v)
                    if (!(f >= 0 && f <= 1)) {
                        bad.push_back("vector " + std::to_string(it.id) + " has a value outside 0..1");
                        break;
                    }
        }
        return bad;
    }

private:
    TreeIndex index_;
    std::vector<uint32_t> free_;
    uint32_t maxId_ = 0;
    uint64_t revision_ = 0;
};

}  // namespace sw
