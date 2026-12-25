#pragma once
// Query text -> sparse input features. Steps: normalize, tokenize, mark negation,
// look up words and word pairs in the vocabulary, hash letter trigrams.
#include "structures/Structures.h"
#include "storage/Bytes.h"

namespace sw {

struct Feature {
    uint32_t index;
    float value;
};

class TextPipeline {
public:
    static constexpr uint32_t TRIGRAM_BUCKETS = 256;
    static std::string normalize(const std::string& raw);
    static std::vector<std::string> tokenize(
        const std::string& raw);  // "without cheerful" -> "without", "not_cheerful"
    static bool isStopword(const std::string& t);

    void buildVocabulary(const std::vector<std::string>& texts, int minCount);
    void setVocabulary(std::vector<std::string> words);
    const std::vector<std::string>& vocabulary() const { return words_; }
    size_t inputSize() const { return words_.size() + TRIGRAM_BUCKETS; }
    std::vector<Feature> features(const std::string& raw) const;
    std::vector<std::string> unknownWords(const std::string& raw) const;
    size_t knownWords(const std::string& raw) const;  // content words the model was trained on
private:
    std::vector<std::string> words_;
    HashTable<std::string, uint32_t> id_;
};

}  // namespace sw
