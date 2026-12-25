#include "core/Store.h"
#include <iostream>

namespace sw {

Store::Store() = default;

std::vector<ITable*> Store::tables() {  // append only: positions are written into the event log
    return {&users,   &sessions, &genres, &artists,       &albums,   &songs,        &playlists, &items,
            &likes,   &follows,  &plays,  &conversations, &members,  &messages,     &requests,  &reactions,
            &reports, &usage,    &bills,  &searches,      &archives, &vectors.table};
}

void Store::log(const std::string& line) {
    std::lock_guard<std::mutex> l(logMutex_);
    std::cerr << "[soundwave] " << line << std::endl;
    log_.push_back(line);
    if (log_.size() > 200) log_.erase(log_.begin());
}
std::vector<std::string> Store::recentLog() const {
    std::lock_guard<std::mutex> l(logMutex_);
    return log_;
}

void Store::applyOp(const JournalOp& op, bool ram) {
    if (op.file == TEXT_FILE) {
        text.writeAt(op.index, op.bytes);
        return;
    }
    if (op.file == ARCHIVE_FILE) {
        archiveData.writeAt(op.index, op.bytes);
        return;
    }
    auto t = tables();
    if (op.file >= t.size()) throw CorruptData("the event log names an unknown file");
    if (ram)
        t[op.file]->restoreImage(op.index, op.bytes);
    else
        t[op.file]->writeImage(op.index, op.bytes);
}

void Store::open(const fs::path& d) {
    auto t0 = std::chrono::steady_clock::now();
    dir = d;
    fs::create_directories(dir / "assets");
    config.open(dir);
    for (ITable* t : tables())
        t->open(dir);
    text.open(dir);
    archiveData.open(dir);
    recovery.quarantined = journal.open(dir);
    if (recovery.quarantined)
        log("recovered from an interrupted write: " + std::to_string(recovery.quarantined) +
            " unfinished bytes moved to quarantine");

    // 1. Redo every event after the last checkpoint. Images are complete, so redoing is harmless.
    uint64_t from = FileHeader::SIZE;
    try {
        Blob m = readWhole(dir / "database_metadata.bin", "META");
        from = ByteReader(m).u64();
        if (from > journal.end())
            throw CorruptData(
                "activity_log.bin is shorter than the last checkpoint; it has been replaced or truncated");
    } catch (const CorruptData& e) {
        if (fs::exists(dir / "database_metadata.bin")) {
            log(std::string("metadata unusable, replaying the full event log: ") + e.what());
            from = FileHeader::SIZE;
        }
        recovery.metadataMissing = true;
    }
    journal.scan(from, [&](const JournalEntry& e) {
        for (auto& op : e.ops)
            applyOp(op, false);
        ++recovery.replayed;
    });
    for (ITable* t : tables())
        t->flush();
    text.flush();
    archiveData.flush();

    // 2. Load. Any record whose checksum fails is repaired from its latest image in the log.
    auto t = tables();
    for (size_t f = 0; f < t.size(); ++f) {
        std::vector<uint64_t> bad;
        t[f]->loadRows(bad);
        for (uint64_t idx : bad) {
            Blob latest;
            journal.scan(FileHeader::SIZE, [&](const JournalEntry& e) {
                for (auto& op : e.ops)
                    if (op.file == f && op.index == idx) latest = op.bytes;
            });
            if (!latest.empty()) {
                t[f]->restoreImage(idx, latest);
                ++recovery.repaired;
                log("repaired damaged record " + std::to_string(idx + 1) + " of " + t[f]->name() +
                    " from the event log");
            } else {
                ++recovery.unrepairable;
                log("record " + std::to_string(idx + 1) + " of " + t[f]->name() +
                    " is damaged and has no copy in the event log; it is hidden, and left on disk for inspection");
            }
        }
        t[f]->flush();
    }
    text.reload();
    archiveData.reload();

    rebuildIndexes();
    dirty_ = true;
    recovery.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Store::sync() {
    std::vector<Pending> work;
    {
        std::unique_lock<std::shared_mutex> l(mutex);
        work.swap(pending_);
    }
    if (work.empty()) return;
    try {
        journal.commit();  // durable first...
        for (auto& p : work)
            applyOp({p.file, p.index, std::move(p.bytes)}, false);  // ...then the tables
        for (ITable* t : tables())
            t->flush();
        text.flush();
        archiveData.flush();
        dirty_ = true;
    } catch (const std::exception& e) {
        failed_ = true;
        log(std::string("STORAGE FAILURE, changes are now refused: ") + e.what());
        throw ApiError(503, "storage_error",
                       "This change could not be saved. An admin needs to check the server's disk.");
    }
}

void Store::checkpoint() {  // worker thread only
    if (!dirty_ || failed_) return;
    sync();
    for (ITable* t : tables())
        t->sync();
    text.sync();
    archiveData.sync();

    std::vector<IndexEntry> u, s;
    {
        std::shared_lock<std::shared_mutex> l(mutex);
        for (uint32_t i = 1; i <= users.count(); ++i)
            if (users.get(i)->active) u.push_back({fnv64(users.get(i)->username), i});
        for (uint32_t i = 1; i <= songs.count(); ++i)
            if (songs.get(i)->active) s.push_back({fnv64(songs.get(i)->title), i});
        vectors.saveIndex(dir);
    }
    auto byKey = [](const IndexEntry& a, const IndexEntry& b) {
        return a.key < b.key || (a.key == b.key && a.value < b.value);
    };
    sortArray(u, byKey);
    sortArray(s, byKey);
    writeIndex(dir / "user_index.bin", "UIDX", u);
    writeIndex(dir / "song_index.bin", "SIDX", s);

    ByteWriter w;
    w.u64(journal.end());
    w.u64(journal.lastSeq());
    w.u64(nowMs());
    auto t = tables();
    w.u32(static_cast<uint32_t>(t.size()));
    for (ITable* x : t) {
        w.text(x->name(), 32);
        w.u32(x->recordSize());
        w.u64(x->count());
    }
    writeWhole(dir / "database_metadata.bin", "META", t.size(), w.out);
    dirty_ = false;
}

bool Store::linked(uint8_t kind, uint32_t from, uint32_t to) const {
    const uint32_t* r = linkRow.find(linkKey(kind, from, to));
    return r && linkTable(kind).get(*r)->active;
}
std::vector<uint32_t> Store::linkedFrom(uint8_t kind, uint32_t from) const {
    std::vector<uint32_t> out;
    for (uint32_t id : linksFrom.of(sideKey(kind, from))) {
        auto* l = linkTable(kind).get(id);
        if (l->active) out.push_back(l->to);
    }
    return out;
}
std::vector<uint32_t> Store::linkedTo(uint8_t kind, uint32_t to) const {
    std::vector<uint32_t> out;
    for (uint32_t id : linksTo.of(sideKey(kind, to))) {
        auto* l = linkTable(kind).get(id);
        if (l->active) out.push_back(l->from);
    }
    return out;
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

void Store::indexUser(uint32_t id) {
    const User& u = *users.get(id);
    if (!u.active) return;
    userByName.insert(u.username, id);
    nameFilter->add(u.username);
}
void Store::indexSession(uint32_t id) {
    const Session& s = *sessions.get(id);
    if (s.active) sessionByToken.insert(std::string(s.tokenHash.begin(), s.tokenHash.end()), id);
}
void Store::indexArtist(uint32_t id) {
    const Artist& a = *artists.get(id);
    if (!a.active) return;
#ifdef SW_HAS_BST
    artistNames->insert(lower(a.name) + '\x01' + std::to_string(id), id);
#endif
}
void Store::indexSong(uint32_t id) {
    const Song& s = *songs.get(id);
    if (playCount.size() <= id) playCount.resize(id + 1, 0);
    if (vectorOfSong.size() <= id) vectorOfSong.resize(id + 1, 0);
    if (!s.active) return;
    songsByArtist.add(s.artist, id);
    songsByAlbum.add(s.album, id);
    songsByGenre.add(s.genre, id);
    songByAudio.insert(std::string(s.audioHash.begin(), s.audioHash.end()), id);
#ifdef SW_HAS_BST
    songNames->insert(lower(s.title) + '\x01' + std::to_string(id), id);
#endif
}
void Store::indexPlay(uint32_t id) {
    const Play& p = *plays.get(id);
    playsByUser.add(p.user, id);
    if (p.song < playCount.size()) ++playCount[p.song];
#ifdef SW_HAS_SKIPLIST
    auto* line = timeline.find(p.user);
    if (!line) {
        timeline.insert(p.user, std::make_shared<SkipList<uint64_t, uint32_t>>());
        line = timeline.find(p.user);
    }
    (*line)->insert((p.atMs << 20) | (id & 0xFFFFF), id);
#endif
#ifdef SW_HAS_LINKEDLIST
    auto* rp = recents.find(p.user);
    if (!rp) {
        recents.insert(p.user, std::make_shared<Recents>());
        rp = recents.find(p.user);
    }
    Recents& r = **rp;
    if (auto* node = r.at.find(p.song))
        r.list.moveToFront(*node);
    else {
        r.at.insert(p.song, r.list.pushFront(p.song));
        if (r.list.size() > 40) r.at.erase(r.list.popBack());
    }
#endif
}
void Store::indexLink(uint8_t kind, uint32_t id) {
    const Link& l = *linkTable(kind).get(id);
    if (!linkRow.insert(linkKey(l.kind, l.from, l.to), id)) return;
    linksFrom.add(sideKey(l.kind, l.from), id);
    linksTo.add(sideKey(l.kind, l.to), id);
}

void Store::rebuildIndexes() {
    nameFilter = std::make_unique<BloomFilter>(std::max<size_t>(1000, users.count() * 4), 0.01);
#ifdef SW_HAS_BST
    songNames = std::make_unique<BST<std::string, uint32_t>>();
    artistNames = std::make_unique<BST<std::string, uint32_t>>();
#endif
    for (uint32_t i = 1; i <= users.count(); ++i)
        indexUser(i);
    for (uint32_t i = 1; i <= sessions.count(); ++i)
        if (sessions.get(i)->expiresMs > nowMs()) indexSession(i);
    for (uint32_t i = 1; i <= artists.count(); ++i)
        indexArtist(i);
    for (uint32_t i = 1; i <= albums.count(); ++i)
        if (albums.get(i)->active) albumsByArtist.add(albums.get(i)->artist, i);
    for (uint32_t i = 1; i <= songs.count(); ++i)
        indexSong(i);
    for (uint32_t i = 1; i <= playlists.count(); ++i)
        playlistsByOwner.add(playlists.get(i)->owner, i);
    for (uint32_t i = 1; i <= items.count(); ++i)
        itemsByPlaylist.add(items.get(i)->playlist, i);
    for (uint32_t i = 1; i <= likes.count(); ++i)
        indexLink(likes.get(i)->kind, i);
    for (uint32_t i = 1; i <= follows.count(); ++i)
        indexLink(follows.get(i)->kind, i);
    for (uint32_t i = 1; i <= plays.count(); ++i)
        indexPlay(i);
    for (uint32_t i = 1; i <= members.count(); ++i) {
        membersByUser.add(members.get(i)->user, i);
        membersByConv.add(members.get(i)->conversation, i);
    }
    for (uint32_t i = 1; i <= messages.count(); ++i)
        messagesByConv.add(messages.get(i)->conversation, i);
    for (uint32_t i = 1; i <= requests.count(); ++i)
        requestsTo.add(requests.get(i)->to, i);
    for (uint32_t i = 1; i <= reactions.count(); ++i)
        reactionsByMsg.add(reactions.get(i)->message, i);
    for (uint32_t i = 1; i <= usage.count(); ++i)
        usageRow.insert((uint64_t(usage.get(i)->user) << 8) | usage.get(i)->action, i);
    for (uint32_t i = 1; i <= bills.count(); ++i)
        billsByUser.add(bills.get(i)->user, i);
    for (uint32_t i = 1; i <= searches.count(); ++i)
        searchesByUser.add(searches.get(i)->user, i);
    for (uint32_t i = 1; i <= archives.count(); ++i)
        archivesByUser.add(archives.get(i)->user, i);
    vectors.rebuild();
    for (auto& v : vectors.items())
        if (v.status && v.song < vectorOfSong.size()) vectorOfSong[v.song] = v.id;
#ifdef SW_HAS_GENRETREE
    genreTree = std::make_unique<GenreTree>();
    for (uint32_t i = 1; i <= genres.count(); ++i)
        if (genres.get(i)->active) genreTree->add(genres.get(i)->parent, i, genres.get(i)->name);
#endif
    rebuildFromLog();
}

// One pass over the event log: the offset table behind playlist history, and undo.
// The log stores the image AFTER each change; walking in order gives the image before.
void Store::rebuildFromLog() {
    eventAt.clear();
    eventsByPlaylist.clear();
#ifdef SW_HAS_STACK
    HashTable<uint32_t, PlaylistItem> last;
#endif
    journal.scan(FileHeader::SIZE, [&](const JournalEntry& e) {
        if (!isPlaylistEvent(e.type)) return;
        eventsByPlaylist.add(e.subject, static_cast<uint32_t>(eventAt.size()));
        eventAt.push_back(e.offset);
#ifdef SW_HAS_STACK
        PlaylistChange c;
        c.what = e.note;
        for (auto& op : e.ops)
            if (op.file == 7) {
                uint32_t id = static_cast<uint32_t>(op.index) + 1;
                ByteReader r(op.bytes);
                PlaylistItem now = PlaylistItem::decode(r), was = now;
                was.active = 0;
                if (auto* p = last.find(id)) was = *p;
                c.before.push_back({id, was});
                last.insert(id, now);
            }
        bool edit = e.type == Event::PlaylistAdd || e.type == Event::PlaylistRemove || e.type == Event::PlaylistReorder;
        if (c.before.empty() || (!edit && e.type != Event::PlaylistUndo)) return;
        auto* st = undo.find(e.subject);
        if (!st) {
            undo.insert(e.subject, std::make_shared<Stack<PlaylistChange>>());
            st = undo.find(e.subject);
        }
        if (e.type == Event::PlaylistUndo) {
            if (!(*st)->empty()) (*st)->pop();
        } else
            (*st)->push(c);
#endif
    });
}

uint16_t Txn::fileId(ITable& t) {
    auto all = s_.tables();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i] == &t) return static_cast<uint16_t>(i);
    throw std::logic_error("table is not registered");
}
void Txn::setLink(uint8_t kind, uint32_t from, uint32_t to, bool active) {
    auto& t = s_.linkTable(kind);
    Link l;
    l.kind = kind;
    l.from = from;
    l.to = to;
    l.atMs = e_.timeMs;
    l.active = active;
    if (const uint32_t* row = s_.linkRow.find(Store::linkKey(kind, from, to)))
        put(t, *row, l);
    else if (active) {
        uint32_t id = add(t, l);
        onCommit([this, kind, id] { s_.indexLink(kind, id); });
    }
}
uint32_t Txn::addVector(uint32_t song, const Vec& v, uint32_t modelId) {
    VectorItem it;
    it.id = s_.vectors.freshId();
    it.song = song;
    it.modelId = modelId;
    it.status = 1;
    it.v = v;
    undo_.push_back([this] { s_.vectors.rebuild(); });  // undo runs in reverse, so this sees the restored rows
    uint32_t slot = s_.vectors.freeSlot();
    put(s_.vectors.table, slot, it);
    s_.vectors.noteInsert(it.id, slot);
    onCommit([this, song, id = it.id] {
        if (s_.vectorOfSong.size() <= song) s_.vectorOfSong.resize(song + 1, 0);
        s_.vectorOfSong[song] = id;
    });
    return it.id;
}
void Txn::removeVector(uint32_t vectorId) {
    uint32_t slot;
    if (!s_.vectors.slotOf(vectorId, slot)) return;
    VectorItem it = *s_.vectors.table.get(slot);
    it.status = 0;
    put(s_.vectors.table, slot, it);
    onCommit([this, vectorId, slot, song = it.song] {
        s_.vectors.noteRemove(vectorId, slot);
        s_.vectorOfSong[song] = 0;
    });
}
void Txn::commit() {
    s_.journal.append(e_);
    if (Store::isPlaylistEvent(e_.type)) {
        s_.eventsByPlaylist.add(e_.subject, static_cast<uint32_t>(s_.eventAt.size()));
        s_.eventAt.push_back(e_.offset);
    }
    for (auto& op : e_.ops)
        s_.pending_.push_back({op.file, op.index, std::move(op.bytes)});
    done_ = true;
    for (auto& f : after_)
        f();
}

}  // namespace sw
