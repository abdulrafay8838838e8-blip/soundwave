#pragma once
// Every fixed-size record. SIZE is the payload in bytes; Table adds a 4-byte CRC.
// documentation/database/FILE_FORMATS.md is generated from this file's comments and sizes.
#include "storage/Bytes.h"
#include "storage/TextHeap.h"

namespace sw {
using Hash32 = std::array<uint8_t, 32>;
using Salt16 = std::array<uint8_t, 16>;

inline void putRef(ByteWriter& w, TextRef r) {
    w.u64(r.offset);
    w.u32(r.length);
}
inline TextRef getRef(ByteReader& r) {
    TextRef t;
    t.offset = r.u64();
    t.length = r.u32();
    return t;
}

enum Visibility : uint8_t { Public = 0, Followers = 1, Private = 2 };

struct User {
    static constexpr size_t SIZE = 24 + 48 + 160 + 16 + 16 + 32 + 32 + 4 + 6 + 8 + 8;
    std::string username, display, bio, language;
    Salt16 salt{};
    Hash32 passHash{}, recoveryHash{};
    uint32_t avatarVersion = 0;
    uint8_t role = 0, active = 0, profile = Public, activity = Followers, simulated = 0;
    uint8_t plan = 0;  // 1 student, 2 premium; top bit set = cancelled, runs until planUntil
    uint64_t planUntil = 0, createdMs = 0;
    void encode(ByteWriter& w) const {
        w.text(username, 24);
        w.text(display, 48);
        w.text(bio, 160);
        w.text(language, 16);
        w.bytes(salt);
        w.bytes(passHash);
        w.bytes(recoveryHash);
        w.u32(avatarVersion);
        w.u8(role);
        w.u8(active);
        w.u8(profile);
        w.u8(activity);
        w.u8(plan);
        w.u8(simulated);
        w.u64(planUntil);
        w.u64(createdMs);
    }
    static User decode(ByteReader& r) {
        User u;
        u.username = r.text(24);
        u.display = r.text(48);
        u.bio = r.text(160);
        u.language = r.text(16);
        u.salt = r.bytes<16>();
        u.passHash = r.bytes<32>();
        u.recoveryHash = r.bytes<32>();
        u.avatarVersion = r.u32();
        u.role = r.u8();
        u.active = r.u8();
        u.profile = r.u8();
        u.activity = r.u8();
        u.plan = r.u8();
        u.simulated = r.u8();
        u.planUntil = r.u64();
        u.createdMs = r.u64();
        return u;
    }
};

struct Session {  // only SHA-256(token) is stored
    static constexpr size_t SIZE = 32 + 4 + 8 + 8 + 1;
    Hash32 tokenHash{};
    uint32_t user = 0;
    uint64_t createdMs = 0, expiresMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.bytes(tokenHash);
        w.u32(user);
        w.u64(createdMs);
        w.u64(expiresMs);
        w.u8(active);
    }
    static Session decode(ByteReader& r) {
        Session s;
        s.tokenHash = r.bytes<32>();
        s.user = r.u32();
        s.createdMs = r.u64();
        s.expiresMs = r.u64();
        s.active = r.u8();
        return s;
    }
};

struct Genre {
    static constexpr size_t SIZE = 32 + 4 + 1;
    std::string name;
    uint32_t parent = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.text(name, 32);
        w.u32(parent);
        w.u8(active);
    }
    static Genre decode(ByteReader& r) {
        Genre g;
        g.name = r.text(32);
        g.parent = r.u32();
        g.active = r.u8();
        return g;
    }
};

struct Artist {
    static constexpr size_t SIZE = 64 + 32 + 4 + 4 + 12 + 1;
    std::string name, origin;
    uint32_t genre = 0, owner = 0;
    TextRef bio;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.text(name, 64);
        w.text(origin, 32);
        w.u32(genre);
        w.u32(owner);
        putRef(w, bio);
        w.u8(active);
    }
    static Artist decode(ByteReader& r) {
        Artist a;
        a.name = r.text(64);
        a.origin = r.text(32);
        a.genre = r.u32();
        a.owner = r.u32();
        a.bio = getRef(r);
        a.active = r.u8();
        return a;
    }
};

struct Album {
    static constexpr size_t SIZE = 64 + 4 + 2 + 8 + 1;
    std::string title;
    uint32_t artist = 0;
    uint16_t year = 0;
    uint64_t addedMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.text(title, 64);
        w.u32(artist);
        w.u16(year);
        w.u64(addedMs);
        w.u8(active);
    }
    static Album decode(ByteReader& r) {
        Album a;
        a.title = r.text(64);
        a.artist = r.u32();
        a.year = r.u16();
        a.addedMs = r.u64();
        a.active = r.u8();
        return a;
    }
};

// Where a song's 24 attributes came from. Shown in the interface, never blurred together.
enum Provenance : uint8_t { Curated = 1, Predicted = 2 };

struct Song {
    static constexpr size_t SIZE = 80 + 16 + 64 + 12 + 32 + 4 * 5 + 2 + 2 + 8 + 8 + 4;
    std::string title, language, moods;  // moods: comma-separated tags
    TextRef description;
    Hash32 audioHash{};
    uint32_t artist = 0, album = 0, genre = 0, uploader = 0, durationMs = 0;
    uint16_t year = 0, bpm = 0;  // bpm 0 = unknown
    uint64_t bytes = 0, addedMs = 0;
    uint8_t format = 0, provenance = 0, visibility = Public, active = 0;  // format: 1 wav, 2 mp3
    void encode(ByteWriter& w) const {
        w.text(title, 80);
        w.text(language, 16);
        w.text(moods, 64);
        putRef(w, description);
        w.bytes(audioHash);
        w.u32(artist);
        w.u32(album);
        w.u32(genre);
        w.u32(uploader);
        w.u32(durationMs);
        w.u16(year);
        w.u16(bpm);
        w.u64(bytes);
        w.u64(addedMs);
        w.u8(format);
        w.u8(provenance);
        w.u8(visibility);
        w.u8(active);
    }
    static Song decode(ByteReader& r) {
        Song s;
        s.title = r.text(80);
        s.language = r.text(16);
        s.moods = r.text(64);
        s.description = getRef(r);
        s.audioHash = r.bytes<32>();
        s.artist = r.u32();
        s.album = r.u32();
        s.genre = r.u32();
        s.uploader = r.u32();
        s.durationMs = r.u32();
        s.year = r.u16();
        s.bpm = r.u16();
        s.bytes = r.u64();
        s.addedMs = r.u64();
        s.format = r.u8();
        s.provenance = r.u8();
        s.visibility = r.u8();
        s.active = r.u8();
        return s;
    }
};

struct Playlist {
    static constexpr size_t SIZE = 64 + 160 + 4 + 8 + 8 + 3;
    std::string name, description;
    uint32_t owner = 0;
    uint64_t createdMs = 0, updatedMs = 0;
    uint8_t collaborative = 0, isPublic = 0, active = 0;
    void encode(ByteWriter& w) const {
        w.text(name, 64);
        w.text(description, 160);
        w.u32(owner);
        w.u64(createdMs);
        w.u64(updatedMs);
        w.u8(collaborative);
        w.u8(isPublic);
        w.u8(active);
    }
    static Playlist decode(ByteReader& r) {
        Playlist p;
        p.name = r.text(64);
        p.description = r.text(160);
        p.owner = r.u32();
        p.createdMs = r.u64();
        p.updatedMs = r.u64();
        p.collaborative = r.u8();
        p.isPublic = r.u8();
        p.active = r.u8();
        return p;
    }
};

struct PlaylistItem {
    static constexpr size_t SIZE = 4 * 4 + 8 + 1;
    uint32_t playlist = 0, song = 0, addedBy = 0, position = 0;
    uint64_t addedMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.u32(playlist);
        w.u32(song);
        w.u32(addedBy);
        w.u32(position);
        w.u64(addedMs);
        w.u8(active);
    }
    static PlaylistItem decode(ByteReader& r) {
        PlaylistItem p;
        p.playlist = r.u32();
        p.song = r.u32();
        p.addedBy = r.u32();
        p.position = r.u32();
        p.addedMs = r.u64();
        p.active = r.u8();
        return p;
    }
};

// One user-to-something link: likes, follows, blocks, feedback, playlist members.
enum LinkKind : uint8_t {
    LikeSong = 1,
    SaveAlbum = 2,
    FollowUser = 3,
    FollowArtist = 4,
    BlockUser = 5,
    MoreLike = 6,
    LessLike = 7,
    PlaylistEditor = 8
};
struct Link {
    static constexpr size_t SIZE = 1 + 4 + 4 + 8 + 1;
    uint8_t kind = 0;
    uint32_t from = 0, to = 0;
    uint64_t atMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.u8(kind);
        w.u32(from);
        w.u32(to);
        w.u64(atMs);
        w.u8(active);
    }
    static Link decode(ByteReader& r) {
        Link l;
        l.kind = r.u8();
        l.from = r.u32();
        l.to = r.u32();
        l.atMs = r.u64();
        l.active = r.u8();
        return l;
    }
};

struct Play {
    static constexpr size_t SIZE = 4 + 4 + 8 + 4;
    uint32_t user = 0, song = 0;
    uint64_t atMs = 0;
    uint32_t playedMs = 0;
    void encode(ByteWriter& w) const {
        w.u32(user);
        w.u32(song);
        w.u64(atMs);
        w.u32(playedMs);
    }
    static Play decode(ByteReader& r) {
        Play p;
        p.user = r.u32();
        p.song = r.u32();
        p.atMs = r.u64();
        p.playedMs = r.u32();
        return p;
    }
};

struct Conversation {
    static constexpr size_t SIZE = 64 + 1 + 4 + 8 + 8 + 1;
    std::string title;
    uint8_t group = 0;
    uint32_t creator = 0;
    uint64_t createdMs = 0, lastMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.text(title, 64);
        w.u8(group);
        w.u32(creator);
        w.u64(createdMs);
        w.u64(lastMs);
        w.u8(active);
    }
    static Conversation decode(ByteReader& r) {
        Conversation c;
        c.title = r.text(64);
        c.group = r.u8();
        c.creator = r.u32();
        c.createdMs = r.u64();
        c.lastMs = r.u64();
        c.active = r.u8();
        return c;
    }
};

struct Member {  // state: 0 invited, 1 joined, 2 left
    static constexpr size_t SIZE = 4 + 4 + 1 + 1 + 4 + 4;
    uint32_t conversation = 0, user = 0;
    uint8_t admin = 0, state = 0;
    uint32_t lastRead = 0, clearedUpTo = 0;
    void encode(ByteWriter& w) const {
        w.u32(conversation);
        w.u32(user);
        w.u8(admin);
        w.u8(state);
        w.u32(lastRead);
        w.u32(clearedUpTo);
    }
    static Member decode(ByteReader& r) {
        Member m;
        m.conversation = r.u32();
        m.user = r.u32();
        m.admin = r.u8();
        m.state = r.u8();
        m.lastRead = r.u32();
        m.clearedUpTo = r.u32();
        return m;
    }
};

enum MessageKind : uint8_t { TextMsg = 0, SongCard = 1, PlaylistCard = 2, SystemMsg = 3 };
struct Message {
    static constexpr size_t SIZE = 4 + 4 + 1 + 4 + 12 + 8 + 1;
    uint32_t conversation = 0, sender = 0;
    uint8_t kind = 0;
    uint32_t ref = 0;
    TextRef body;
    uint64_t atMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.u32(conversation);
        w.u32(sender);
        w.u8(kind);
        w.u32(ref);
        putRef(w, body);
        w.u64(atMs);
        w.u8(active);
    }
    static Message decode(ByteReader& r) {
        Message m;
        m.conversation = r.u32();
        m.sender = r.u32();
        m.kind = r.u8();
        m.ref = r.u32();
        m.body = getRef(r);
        m.atMs = r.u64();
        m.active = r.u8();
        return m;
    }
};

struct Request {  // state: 1 pending, 2 accepted, 3 rejected
    static constexpr size_t SIZE = 4 + 4 + 4 + 8 + 1;
    uint32_t conversation = 0, from = 0, to = 0;
    uint64_t atMs = 0;
    uint8_t state = 0;
    void encode(ByteWriter& w) const {
        w.u32(conversation);
        w.u32(from);
        w.u32(to);
        w.u64(atMs);
        w.u8(state);
    }
    static Request decode(ByteReader& r) {
        Request q;
        q.conversation = r.u32();
        q.from = r.u32();
        q.to = r.u32();
        q.atMs = r.u64();
        q.state = r.u8();
        return q;
    }
};

struct Reaction {
    static constexpr size_t SIZE = 4 + 4 + 16 + 1;
    uint32_t message = 0, user = 0;
    std::string emoji;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.u32(message);
        w.u32(user);
        w.text(emoji, 16);
        w.u8(active);
    }
    static Reaction decode(ByteReader& r) {
        Reaction x;
        x.message = r.u32();
        x.user = r.u32();
        x.emoji = r.text(16);
        x.active = r.u8();
        return x;
    }
};

struct Report {
    static constexpr size_t SIZE = 4 + 4 + 200 + 8 + 1;
    uint32_t reporter = 0, target = 0;
    std::string reason;
    uint64_t atMs = 0;
    uint8_t state = 0;  // 1 open, 2 resolved
    void encode(ByteWriter& w) const {
        w.u32(reporter);
        w.u32(target);
        w.text(reason, 200);
        w.u64(atMs);
        w.u8(state);
    }
    static Report decode(ByteReader& r) {
        Report x;
        x.reporter = r.u32();
        x.target = r.u32();
        x.reason = r.text(200);
        x.atMs = r.u64();
        x.state = r.u8();
        return x;
    }
};

enum class Limit : uint8_t { Uploads = 1, Messages = 2, PlaylistEdits = 3, Searches = 4 };
struct Usage {  // the X-per-Y counter, one per account and action
    static constexpr size_t SIZE = 4 + 1 + 8 + 4;
    uint32_t user = 0;
    uint8_t action = 0;
    uint64_t windowStartMs = 0;
    uint32_t used = 0;
    void encode(ByteWriter& w) const {
        w.u32(user);
        w.u8(action);
        w.u64(windowStartMs);
        w.u32(used);
    }
    static Usage decode(ByteReader& r) {
        Usage u;
        u.user = r.u32();
        u.action = r.u8();
        u.windowStartMs = r.u64();
        u.used = r.u32();
        return u;
    }
};

struct Bill {  // demo payments only; no card or wallet data exists here
    static constexpr size_t SIZE = 4 + 1 + 4 + 8 + 16 + 24;
    uint32_t user = 0;
    uint8_t plan = 0;
    uint32_t amountPkr = 0;
    uint64_t atMs = 0;
    std::string provider, reference;
    void encode(ByteWriter& w) const {
        w.u32(user);
        w.u8(plan);
        w.u32(amountPkr);
        w.u64(atMs);
        w.text(provider, 16);
        w.text(reference, 24);
    }
    static Bill decode(ByteReader& r) {
        Bill b;
        b.user = r.u32();
        b.plan = r.u8();
        b.amountPkr = r.u32();
        b.atMs = r.u64();
        b.provider = r.text(16);
        b.reference = r.text(24);
        return b;
    }
};

struct ArchiveEntry {  // offset table for compressed_archive.bin
    static constexpr size_t SIZE = 4 + 8 + 12 + 4 + 4 + 4;
    uint32_t user = 0;
    uint64_t atMs = 0;
    TextRef data;
    uint32_t originalSize = 0, plays = 0, originalCrc = 0;
    void encode(ByteWriter& w) const {
        w.u32(user);
        w.u64(atMs);
        putRef(w, data);
        w.u32(originalSize);
        w.u32(plays);
        w.u32(originalCrc);
    }
    static ArchiveEntry decode(ByteReader& r) {
        ArchiveEntry a;
        a.user = r.u32();
        a.atMs = r.u64();
        a.data = getRef(r);
        a.originalSize = r.u32();
        a.plays = r.u32();
        a.originalCrc = r.u32();
        return a;
    }
};

struct SearchEntry {
    static constexpr size_t SIZE = 4 + 120 + 8 + 1;
    uint32_t user = 0;
    std::string query;
    uint64_t atMs = 0;
    uint8_t active = 0;
    void encode(ByteWriter& w) const {
        w.u32(user);
        w.text(query, 120);
        w.u64(atMs);
        w.u8(active);
    }
    static SearchEntry decode(ByteReader& r) {
        SearchEntry s;
        s.user = r.u32();
        s.query = r.text(120);
        s.atMs = r.u64();
        s.active = r.u8();
        return s;
    }
};

}  // namespace sw
