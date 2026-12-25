#pragma once
// Live settings, stored in config.bin. Values are atomics, so a change made through
// PUT /admin/config is seen by the very next request without a restart.
#include <atomic>
#include <memory>
#include "core/Error.h"
#include "storage/FileUtil.h"

namespace sw {

enum Cfg {
    UploadLimit,
    UploadWindowMin,
    MessageLimit,
    MessageWindowMin,
    PlaylistLimit,
    PlaylistWindowMin,
    SearchLimit,
    SearchWindowMin,
    MaxUploadMb,
    MaxPlaylistSongs,
    MaxRoomMembers,
    SessionHours,
    RegistrationOpen,
    AppMode,
    CfgCount
};

struct CfgSpec {
    const char *key, *label, *help;
    int64_t def, min, max;
};

inline const CfgSpec& cfgSpec(int i) {
    static const CfgSpec s[CfgCount] = {
        {"upload_limit", "Uploads allowed", "How many songs one account can upload per window", 5, 0, 1000},
        {"upload_window_min", "Upload window (minutes)", "The upload count resets after this long", 1440, 1, 43200},
        {"message_limit", "Messages allowed", "How many messages one account can send per window", 60, 0, 10000},
        {"message_window_min", "Message window (minutes)", "The message count resets after this long", 10, 1, 43200},
        {"playlist_limit", "Playlist changes allowed", "Adds, removes, reorders and edits per window", 120, 0, 10000},
        {"playlist_window_min", "Playlist window (minutes)", "The playlist change count resets after this long", 10, 1,
         43200},
        {"search_limit", "Mood searches allowed", "How many mood searches one account can run per window", 60, 0,
         10000},
        {"search_window_min", "Search window (minutes)", "The search count resets after this long", 5, 1, 43200},
        {"max_upload_mb", "Largest upload (MB)", "Bigger audio files are refused", 20, 1, 50},
        {"max_playlist_songs", "Largest playlist (songs)", "A playlist stops accepting songs at this size", 500, 1,
         5000},
        {"max_room_members", "Listening room size", "How many people fit in one listening room", 20, 2, 200},
        {"session_hours", "Sign-in length (hours)", "New sign-ins last this long", 168, 1, 2160},
        {"registration_open", "Sign-ups open", "1 lets new accounts be created, 0 stops them", 1, 0, 1},
        {"app_mode", "App lock", "0 normal, 1 read-only (listen but not change), 2 paused for everyone but admins", 0,
         0, 2},
    };
    return s[i];
}

class Config {
public:
    Config() {
        for (int i = 0; i < CfgCount; ++i)
            v_[i] = cfgSpec(i).def;
    }
    int64_t operator[](Cfg c) const { return v_[c].load(std::memory_order_relaxed); }

    void open(const fs::path& dir) {
        path_ = dir / "config.bin";
        if (!fs::exists(path_)) {
            save();
            return;
        }
        Blob b = readWhole(path_, "CONF");
        ByteReader r(b);
        uint32_t n = r.u32();
        for (uint32_t k = 0; k < n; ++k) {
            std::string key = r.text(32);
            int64_t v = static_cast<int64_t>(r.u64());
            int i = find(key);
            if (i >= 0 && v >= cfgSpec(i).min && v <= cfgSpec(i).max) v_[i] = v;
        }
    }
    static int find(const std::string& key) {
        for (int i = 0; i < CfgCount; ++i)
            if (key == cfgSpec(i).key) return i;
        return -1;
    }

    // Validates everything first: either every change applies or none does.
    void update(const std::vector<std::pair<std::string, int64_t>>& changes) {
        std::vector<int> idx;
        for (auto& [k, v] : changes) {
            int i = find(k);
            if (i < 0) throw badInput("Unknown setting: " + k);
            auto& s = cfgSpec(i);
            if (v < s.min || v > s.max)
                throw badInput(std::string(s.label) + " must be between " + std::to_string(s.min) + " and " +
                               std::to_string(s.max) + ".");
            idx.push_back(i);
        }
        int64_t old[CfgCount];
        for (int i = 0; i < CfgCount; ++i)
            old[i] = v_[i];
        for (size_t k = 0; k < idx.size(); ++k)
            v_[idx[k]] = changes[k].second;
        try {
            save();
        } catch (...) {
            for (int i = 0; i < CfgCount; ++i)
                v_[i] = old[i];
            throw;
        }
    }

private:
    void save() {
        ByteWriter w;
        w.u32(CfgCount);
        for (int i = 0; i < CfgCount; ++i) {
            w.text(cfgSpec(i).key, 32);
            w.u64(static_cast<uint64_t>(v_[i].load()));
        }
        writeWhole(path_, "CONF", CfgCount, w.out);
    }
    fs::path path_;
    std::atomic<int64_t> v_[CfgCount];
};

}  // namespace sw
