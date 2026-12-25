#pragma once
// The whole database: every table, the event log, and the in-memory indexes that are
// rebuilt from the files at start-up. Readers take `mutex` shared; only the queue's
// single worker takes it exclusively.
#include <functional>
#include <mutex>
#include <shared_mutex>
#include "core/Config.h"
#include "core/Records.h"
#include "dsa/Contracts.h"
#include "storage/IndexFile.h"
#include "storage/Journal.h"
#include "storage/Table.h"
#include "storage/VectorDB.h"

namespace sw {

// key -> list of record ids, e.g. playlist -> its items. One hash lookup, then a short walk.
class Postings {
public:
    void add(uint64_t key, uint32_t id) {
        if (auto* v = map_.find(key))
            v->push_back(id);
        else
            map_.insert(key, std::vector<uint32_t>{id});
    }
    const std::vector<uint32_t>& of(uint64_t key) const {
        static const std::vector<uint32_t> none;
        auto* v = map_.find(key);
        return v ? *v : none;
    }
    void clear() { map_ = HashTable<uint64_t, std::vector<uint32_t>>(); }

private:
    HashTable<uint64_t, std::vector<uint32_t>> map_;
};

struct PlaylistChange {
    std::string what;
    std::vector<std::pair<uint32_t, PlaylistItem>> before;
};  // enough to undo one edit

class Txn;

class Store {
public:
    Store();
    void open(const fs::path& dir);  // recovery + load + rebuild indexes
    void sync();                     // event log first, then tables
    void checkpoint();               // sync tables, write indexes and metadata
    void requireHealthy() const {
        if (failed_)
            throw ApiError(503, "storage_error",
                           "Changes are switched off because the disk could not be written. Listening still works; an "
                           "admin needs to check the server.");
    }
    bool healthy() const { return !failed_; }
    void log(const std::string& line);
    std::vector<std::string> recentLog() const;

    mutable std::shared_mutex mutex;
    Config config;
    Journal journal;
    fs::path dir;

    Table<User> users{"users.bin", "USER"};
    Table<Session> sessions{"sessions.bin", "SESS"};
    Table<Genre> genres{"genres.bin", "GENR"};
    Table<Artist> artists{"artists.bin", "ARTS"};
    Table<Album> albums{"albums.bin", "ALBM"};
    Table<Song> songs{"songs.bin", "SONG"};
    Table<Playlist> playlists{"playlists.bin", "PLST"};
    Table<PlaylistItem> items{"playlist_items.bin", "PLIT"};
    Table<Link> likes{"likes.bin", "LIKE"};      // likes, saved albums, feedback
    Table<Link> follows{"follows.bin", "FLLW"};  // follows, blocks, playlist editors
    Table<Play> plays{"listening_history.bin", "PLAY"};
    Table<Conversation> conversations{"conversations.bin", "CONV"};
    Table<Member> members{"conversation_members.bin", "MEMB"};
    Table<Message> messages{"messages.bin", "MSGS"};
    Table<Request> requests{"message_requests.bin", "MREQ"};
    Table<Reaction> reactions{"reactions.bin", "REAC"};
    Table<Report> reports{"reports.bin", "REPT"};
    Table<Usage> usage{"usage.bin", "USGE"};
    Table<Bill> bills{"billing.bin", "BILL"};
    Table<SearchEntry> searches{"search_history.bin", "SRCH"};
    Table<ArchiveEntry> archives{"archive_index.bin", "ARIX"};
    TextHeap text{"text_heap.bin", "TEXT"};
    TextHeap archiveData{"compressed_archive.bin", "HUFF"};
    VectorDB vectors;  // embeddings.bin + vector_index.bin

    std::vector<ITable*> tables();  // position in this list = file id in the event log
    static constexpr uint16_t TEXT_FILE = 100, ARCHIVE_FILE = 101;

    // --- in-memory indexes, rebuilt at start-up ---
    HashTable<std::string, uint32_t> userByName;
    HashTable<std::string, uint32_t> sessionByToken;
    HashTable<uint64_t, uint32_t> linkRow;  // (kind, from, to) -> row, in likes or follows
    HashTable<uint64_t, uint32_t> usageRow;
    HashTable<std::string, uint32_t> songByAudio;  // SHA-256 of the audio -> song
    Postings linksFrom, linksTo, playsByUser, itemsByPlaylist, membersByUser, membersByConv, messagesByConv, requestsTo,
        reactionsByMsg, songsByArtist, songsByAlbum, songsByGenre, albumsByArtist, billsByUser, archivesByUser,
        searchesByUser, playlistsByOwner;
    std::vector<uint64_t> eventAt;       // offset table into activity_log.bin for playlist events
    Postings eventsByPlaylist;           // playlist -> positions in eventAt
    std::vector<uint32_t> playCount;     // by song id
    std::vector<uint32_t> vectorOfSong;  // by song id -> vector id
    std::unique_ptr<BloomFilter> nameFilter;
#ifdef SW_HAS_STACK
    HashTable<uint32_t, std::shared_ptr<Stack<PlaylistChange>>> undo;
#endif
#ifdef SW_HAS_GENRETREE
    std::unique_ptr<GenreTree> genreTree;
#endif
#ifdef SW_HAS_BST
    std::unique_ptr<BST<std::string, uint32_t>> songNames, artistNames;
#endif
#ifdef SW_HAS_SKIPLIST
    HashTable<uint32_t, std::shared_ptr<SkipList<uint64_t, uint32_t>>> timeline;  // user -> (time, play)
#endif
#ifdef SW_HAS_LINKEDLIST
    struct Recents {
        LinkedList<uint32_t> list;
        HashTable<uint32_t, typename LinkedList<uint32_t>::Node*> at;
    };
    HashTable<uint32_t, std::shared_ptr<Recents>> recents;
#endif

    void rebuildIndexes();
    static uint64_t linkKey(uint8_t kind, uint32_t from, uint32_t to) {
        return (uint64_t(kind) << 56) | (uint64_t(from) << 28) | to;
    }
    static uint64_t sideKey(uint8_t kind, uint32_t id) { return (uint64_t(kind) << 32) | id; }
    Table<Link>& linkTable(uint8_t kind) {
        return kind == LikeSong || kind == SaveAlbum || kind == MoreLike || kind == LessLike ? likes : follows;
    }
    const Table<Link>& linkTable(uint8_t kind) const { return const_cast<Store*>(this)->linkTable(kind); }
    bool linked(uint8_t kind, uint32_t from, uint32_t to) const;
    std::vector<uint32_t> linkedFrom(uint8_t kind, uint32_t from) const;  // active targets, oldest first
    std::vector<uint32_t> linkedTo(uint8_t kind, uint32_t to) const;

    // Index maintenance for one new row (used by handlers after commit and by rebuildIndexes).
    void indexUser(uint32_t id);
    void indexSession(uint32_t id);
    void indexSong(uint32_t id);
    void indexPlay(uint32_t id);
    void indexLink(uint8_t kind, uint32_t id);
    void indexArtist(uint32_t id);

    struct Report_ {
        uint64_t replayed = 0, repaired = 0, unrepairable = 0, quarantined = 0;
        bool metadataMissing = false;
        double ms = 0;
    } recovery;
    uint64_t startedMs = nowMs();

private:
    friend class Txn;
    struct Pending {
        uint16_t file;
        uint64_t index;
        Blob bytes;
    };
    void applyOp(const JournalOp& op, bool ram);
    void rebuildFromLog();
    static bool isPlaylistEvent(Event t) { return t >= Event::PlaylistCreate && t <= Event::PlaylistUndo; }
    std::vector<Pending> pending_;
    bool dirty_ = false;
    std::atomic<bool> failed_{false};
    mutable std::mutex logMutex_;
    std::vector<std::string> log_;
};

// One atomic change. put()/add() alter RAM and remember how to undo it; commit() queues a
// single event-log entry. Leaving scope without commit() rolls everything back.
class Txn {
public:
    Txn(Store& s, Event type, uint32_t actor, uint32_t subject = 0, uint32_t other = 0, std::string note = "") : s_(s) {
        e_.timeMs = nowMs();
        e_.type = type;
        e_.actor = actor;
        e_.subject = subject;
        e_.other = other;
        e_.note = std::move(note);
    }
    ~Txn() {
        if (!done_)
            for (size_t i = undo_.size(); i-- > 0;)
                undo_[i]();
    }
    Txn(const Txn&) = delete;

    template <class T>
    void put(Table<T>& t, uint32_t id, const T& row) {
        if (id == t.nextId()) {
            size_t n = id - 1;
            undo_.push_back([&t, n] { t.truncateRows(n); });
        } else {
            T old = *t.get(id);
            undo_.push_back([&t, id, old] { t.setRow(id, old); });
        }
        t.setRow(id, row);
        e_.ops.push_back({fileId(t), id - 1, Table<T>::image(row)});
    }
    template <class T>
    uint32_t add(Table<T>& t, const T& row) {
        uint32_t id = t.nextId();
        put(t, id, row);
        return id;
    }
    TextRef text(const std::string& body) { return heap(s_.text, Store::TEXT_FILE, body); }
    TextRef archive(const Blob& b) {
        return heap(s_.archiveData, Store::ARCHIVE_FILE, std::string(b.begin(), b.end()));
    }
    void setLink(uint8_t kind, uint32_t from, uint32_t to, bool active);
    uint32_t addVector(uint32_t song, const Vec& v, uint32_t modelId);
    void removeVector(uint32_t vectorId);
    void subject(uint32_t id) { e_.subject = id; }
    void onCommit(std::function<void()> f) { after_.push_back(std::move(f)); }
    void commit();

private:
    uint16_t fileId(ITable& t);
    TextRef heap(TextHeap& h, uint16_t file, const std::string& body) {
        uint64_t before = h.size();
        TextRef r = h.reserve(body);
        undo_.push_back([&h, before] { h.truncate(before); });
        e_.ops.push_back({file, r.offset, Blob(body.begin(), body.end())});
        return r;
    }
    Store& s_;
    JournalEntry e_;
    std::vector<std::function<void()>> undo_, after_;
    bool done_ = false;
};

}  // namespace sw
