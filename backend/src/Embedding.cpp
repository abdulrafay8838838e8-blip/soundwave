#include "embedding/Embedding.h"
#include <chrono>
#include <cmath>

namespace sw {

void Embedding::save(const fs::path& p, const TextPipeline& t, const NeuralNet& n, const ModelInfo& i) {
    ByteWriter w;
    w.u32(i.epochs);
    w.u32(i.trainSamples);
    w.u32(i.valSamples);
    w.f32(i.trainLoss);
    w.f32(i.valLoss);
    w.f32(i.valMae);
    w.u64(i.trainedMs);
    w.u32(DIM);
    for (auto* a : ATTRIBUTES)
        w.text(a, 16);
    w.u32(static_cast<uint32_t>(t.vocabulary().size()));
    for (auto& s : t.vocabulary())
        w.str(s);
    n.encode(w);
    writeWhole(p, "MODL", 1, w.out);
}

void Embedding::load(const fs::path& p, const fs::path& cacheFile) {
    ready_ = false;
    if (!fs::exists(p)) throw CorruptData("model_weights.bin is missing. Run soundwave_train to create it.");
    FileHeader h;
    Blob b = readWhole(p, "MODL", &h);
    ByteReader r(b);
    info_.id = h.payloadCrc;
    info_.epochs = r.u32();
    info_.trainSamples = r.u32();
    info_.valSamples = r.u32();
    info_.trainLoss = r.f32();
    info_.valLoss = r.f32();
    info_.valMae = r.f32();
    info_.trainedMs = r.u64();
    if (r.u32() != DIM) throw CorruptData("the model was trained with a different number of attributes");
    for (auto* a : ATTRIBUTES)
        if (r.text(16) != a) throw CorruptData("the model was trained with different attributes");
    uint32_t n = r.u32();
    std::vector<std::string> words;
    for (uint32_t i = 0; i < n; ++i)
        words.push_back(r.str());
    text_.setVocabulary(std::move(words));
    net_ = NeuralNet::decode(r);
    if (net_.inputs() != text_.inputSize()) throw CorruptData("the model does not match its vocabulary");
    try {
        cache.load(cacheFile, info_.id);
    } catch (const CorruptData&) {
        cache.clear();
    }  // a cache can always be refilled
    ready_ = true;
    problem_.clear();
}

Embedding::Result Embedding::embed(const std::string& raw) {
    if (!ready_) throw ApiError(503, "model_unavailable", "Mood search is off: " + problem_);
    auto t0 = std::chrono::steady_clock::now();
    Result r;
    r.unknown = text_.unknownWords(raw);
    std::string key;
    for (auto& t : TextPipeline::tokenize(raw))
        key += (key.empty() ? "" : " ") + t;
    if (!text_.knownWords(raw))
        throw ApiError(422, "not_understood",
                       "I don't know those words yet. Try describing a mood, a sound or a moment, like \"soft sad "
                       "songs for a rainy night\".");
    r.cached = cache.get(key, r.v);
    if (!r.cached) {
        r.v = net_.forward(text_.features(raw));
        cache.put(key, r.v);
    }
    r.confidence = 0;
    for (float f : r.v)
        r.confidence = std::max(r.confidence, std::fabs(2 * f - 1));
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (r.confidence < 0.25f)
        throw ApiError(422, "not_understood",
                       "That was too vague to turn into a mood. Add a word for how it should feel or sound.");
    return r;
}

}  // namespace sw
