#pragma once
// One stored vector. Dimension names live in embedding/Attributes.h.
#include "storage/Bytes.h"
namespace sw {
constexpr size_t DIM = 24;
using Vec = std::array<float, DIM>;  // each value is 0..1; 0.5 means "neutral / unknown"

struct VectorItem {
    static constexpr size_t SIZE = 4 + 4 + 4 + 2 + 1 + 1 + 4 * DIM;
    uint32_t id = 0;                  // never reused, unlike the slot it sits in
    uint32_t song = 0;                // songs.bin record holding the metadata
    uint32_t modelId = 0;             // which model produced it (0 = curated)
    uint8_t version = 1, status = 0;  // status 1 = live
    Vec v{};
    void encode(ByteWriter& w) const {
        w.u32(id);
        w.u32(song);
        w.u32(modelId);
        w.u16(DIM);
        w.u8(version);
        w.u8(status);
        for (float f : v)
            w.f32(f);
    }
    static VectorItem decode(ByteReader& r) {
        VectorItem i;
        i.id = r.u32();
        i.song = r.u32();
        i.modelId = r.u32();
        uint16_t d = r.u16();
        i.version = r.u8();
        i.status = r.u8();
        if (i.status && d != DIM) throw CorruptData("embedding has the wrong dimension");
        for (float& f : i.v)
            f = r.f32();
        return i;
    }
};
}  // namespace sw
