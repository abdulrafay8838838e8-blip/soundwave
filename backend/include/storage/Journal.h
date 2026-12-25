#pragma once
// activity_log.bin: the append-only event log. It is also the write-ahead log.
//
// Entry: "EVNT" | bodyLen u32 | body | crc32(body) u32
// Body:  seq u64 | timeMs u64 | type u16 | actor u32 | subject u32 | other u32 | note str
//        | opCount u32 | { fileId u16 | index u64 | len u32 | bytes }*
//
// An entry holds the complete new image of every record the event changed. It is
// synced BEFORE the tables are touched, so an interrupted write can always be redone.
// Entries are never modified. The only bytes ever removed are an unfinished entry at the
// very end (a write that was never acknowledged), and those are copied to a quarantine file.
#include <functional>
#include "storage/FileUtil.h"

namespace sw {

enum class Event : uint16_t {
    None = 0,
    Register,
    Login,
    Logout,
    ProfileEdit,
    AccountDelete,
    PasswordChange,
    SongAdd,
    Play,
    Like,
    Unlike,
    AlbumSave,
    Follow,
    Unfollow,
    ArtistFollow,
    Block,
    Unblock,
    Report,
    PlaylistCreate,
    PlaylistEdit,
    PlaylistDelete,
    PlaylistAdd,
    PlaylistRemove,
    PlaylistReorder,
    PlaylistInvite,
    PlaylistUndo,
    ConversationCreate,
    Message,
    MessageRequest,
    Reaction,
    ConversationLeave,
    Read,
    ConfigChange,
    Plan,
    Feedback,
    Usage,
    Import,
    Archive,
    SearchLog
};

struct JournalOp {
    uint16_t file;
    uint64_t index;
    Blob bytes;
};
struct JournalEntry {
    uint64_t seq = 0, timeMs = 0;
    Event type = Event::None;
    uint32_t actor = 0, subject = 0, other = 0;
    std::string note;
    std::vector<JournalOp> ops;
    uint64_t offset = 0, endOffset = 0;  // not stored: where this entry sits in the file

    Blob body() const {
        ByteWriter w;
        w.u64(seq);
        w.u64(timeMs);
        w.u16(static_cast<uint16_t>(type));
        w.u32(actor);
        w.u32(subject);
        w.u32(other);
        w.str(note);
        w.u32(static_cast<uint32_t>(ops.size()));
        for (auto& o : ops) {
            w.u16(o.file);
            w.u64(o.index);
            w.u32(static_cast<uint32_t>(o.bytes.size()));
            w.raw(o.bytes.data(), o.bytes.size());
        }
        return w.out;
    }
    static JournalEntry parse(const Blob& b) {
        ByteReader r(b);
        JournalEntry e;
        e.seq = r.u64();
        e.timeMs = r.u64();
        e.type = static_cast<Event>(r.u16());
        e.actor = r.u32();
        e.subject = r.u32();
        e.other = r.u32();
        e.note = r.str();
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n; ++i) {
            JournalOp o;
            o.file = r.u16();
            o.index = r.u64();
            uint32_t len = r.u32();
            o.bytes = r.raw(len);
            e.ops.push_back(std::move(o));
        }
        return e;
    }
};

class Journal {
public:
    static constexpr const char* FILE = "activity_log.bin";

    // Returns the number of bytes quarantined from an unfinished tail (normally 0).
    uint64_t open(const fs::path& dir) {
        path_ = dir / FILE;
        if (!fs::exists(path_)) {
            FileHeader h;
            h.kind = "JRNL";
            h.createdMs = h.updatedMs = nowMs();
            atomicWrite(path_, h.encode());
        }
        uint64_t good = scan(FileHeader::SIZE, [&](const JournalEntry& e) {
            seq_ = e.seq;
            ++count_;
        });
        uint64_t size = fs::file_size(path_), cut = 0;
        if (good < size) {
            Blob all = readAll(path_);
            // A valid entry after the damage means bit rot in the middle, not a torn tail. Refuse to guess.
            for (uint64_t i = good + 1; i + 12 < size; ++i)
                if (all[i] == 'E' && all[i + 1] == 'V' && all[i + 2] == 'N' && all[i + 3] == 'T' && entryOk(all, i))
                    throw CorruptData(
                        "activity_log.bin is damaged at byte " + std::to_string(good) +
                        " but valid events follow it. Restore the file from a backup; nothing was changed.");
            cut = size - good;
            fs::path q = path_;
            q += ".quarantine." + std::to_string(nowMs());
            atomicWrite(q, Blob(all.begin() + static_cast<long>(good), all.end()));
            fs::resize_file(path_, good);
        }
        end_ = good;
        out_.open(path_, std::ios::binary | std::ios::app);
        if (!out_) throw std::runtime_error("cannot open activity_log.bin");
        return cut;
    }

    void append(JournalEntry& e) {
        e.seq = ++seq_;
        ++count_;
        Blob body = e.body();
        ByteWriter w;
        w.text("EVNT", 4);
        w.u32(static_cast<uint32_t>(body.size()));
        w.raw(body.data(), body.size());
        w.u32(crc32(body));
        out_.write(reinterpret_cast<const char*>(w.out.data()), static_cast<long>(w.out.size()));
        e.offset = end_;
        end_ += w.out.size();
        e.endOffset = end_;
    }
    void commit() {
        out_.flush();
        if (!out_) throw std::runtime_error("the event log could not be written (is the disk full?)");
        syncFile(path_);
    }

    // Reads one entry by position (the store keeps an offset table). False if not on disk yet.
    bool readAt(uint64_t offset, JournalEntry& out) const {
        std::ifstream in(path_, std::ios::binary);
        in.seekg(static_cast<long>(offset));
        uint8_t h[8];
        if (!in.read(reinterpret_cast<char*>(h), 8) || std::memcmp(h, "EVNT", 4) != 0) return false;
        uint32_t len = ByteReader(h + 4, 4).u32();
        if (offset + 12 + len > fs::file_size(path_)) return false;
        Blob body(len);
        uint8_t c[4];
        in.read(reinterpret_cast<char*>(body.data()), len);
        in.read(reinterpret_cast<char*>(c), 4);
        if (!in || crc32(body) != ByteReader(c, 4).u32()) return false;
        out = JournalEntry::parse(body);
        return true;
    }

    // Visits valid entries from `from`; returns the offset just past the last valid one.
    uint64_t scan(uint64_t from, const std::function<void(const JournalEntry&)>& fn) const {
        std::ifstream in(path_, std::ios::binary);
        uint64_t size = fs::file_size(path_), at = from;
        in.seekg(static_cast<long>(from));
        while (at + 12 <= size) {
            uint8_t h[8];
            in.read(reinterpret_cast<char*>(h), 8);
            uint32_t len = ByteReader(h + 4, 4).u32();
            if (std::memcmp(h, "EVNT", 4) != 0 || at + 12 + len > size) break;
            Blob body(len);
            uint8_t c[4];
            in.read(reinterpret_cast<char*>(body.data()), len);
            in.read(reinterpret_cast<char*>(c), 4);
            if (!in || crc32(body) != ByteReader(c, 4).u32()) break;
            JournalEntry e = JournalEntry::parse(body);
            e.offset = at;
            at += 12 + len;
            e.endOffset = at;
            fn(e);
        }
        return at;
    }
    uint64_t end() const { return end_; }
    uint64_t events() const { return count_; }
    uint64_t lastSeq() const { return seq_; }

private:
    static bool entryOk(const Blob& b, uint64_t i) {
        uint32_t len = ByteReader(b.data() + i + 4, 4).u32();
        return i + 12 + len <= b.size() && crc32(b.data() + i + 8, len) == ByteReader(b.data() + i + 8 + len, 4).u32();
    }
    fs::path path_;
    std::ofstream out_;
    uint64_t seq_ = 0, count_ = 0, end_ = 0;
};

}  // namespace sw
