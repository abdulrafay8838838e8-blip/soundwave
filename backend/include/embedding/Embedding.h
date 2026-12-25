#pragma once
// Room 3's front door (this replaced the Gemini client). Loads our own trained model and
// turns text into a 24-attribute vector. No network calls, no pretrained weights.
#include "core/Error.h"
#include "embedding/Attributes.h"
#include "embedding/EmbeddingCache.h"
#include "embedding/NeuralNet.h"

namespace sw {

struct ModelInfo {
    uint32_t id = 0;
    uint32_t epochs = 0, trainSamples = 0, valSamples = 0;
    float trainLoss = 0, valLoss = 0, valMae = 0;
    uint64_t trainedMs = 0;
};

class Embedding {
public:
    void load(const fs::path& modelFile, const fs::path& cacheFile);  // throws CorruptData with a clear reason
    bool ready() const { return ready_; }
    const std::string& problem() const { return problem_; }
    void setProblem(std::string p) { problem_ = std::move(p); }
    const ModelInfo& info() const { return info_; }
    const TextPipeline& text() const { return text_; }
    const NeuralNet& net() const { return net_; }

    struct Result {
        Vec v;
        bool cached;
        double ms;
        std::vector<std::string> unknown;
        float confidence;
    };
    Result embed(const std::string& raw);  // throws ApiError if the text says nothing it knows
    EmbeddingCache cache;

    static void save(const fs::path& p, const TextPipeline& t, const NeuralNet& n, const ModelInfo& i);

private:
    TextPipeline text_;
    NeuralNet net_;
    ModelInfo info_;
    bool ready_ = false;
    std::string problem_ = "no model has been loaded";
};

}  // namespace sw
