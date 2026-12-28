#pragma once
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#if defined(__APPLE__)
#include <xlocale.h>
#else
#include <locale.h>
#endif

// Pure C++20 runtime loader & inference engine for YFootball2027 policy bundles.
// Bundle files: schema.json + weights.bin (YFMW v1 LE) + weights.sha256.
// Zero UE, Python, ONNX, OpenSSL, or third-party JSON dependencies.
// Inference (ForwardHead / NormalizeFeatures) performs zero heap allocations.
namespace YSim::PolicyModelLoader
{
    constexpr uint32_t kFormatVersion = 1u;
    constexpr uint32_t kEndianCheck = 0x01020304u;
    constexpr uint32_t kMaxTensorCount = 1024u;
    constexpr uint32_t kMaxTensorNameLen = 128u;
    constexpr size_t kMaxWeightsBytes = 16u * 1024u * 1024u;
    constexpr size_t kMaxSchemaBytes = 1024u * 1024u;
    constexpr size_t kMaxShaFileBytes = 4096u;
    constexpr size_t kMaxJsonDepth = 16u;
    constexpr size_t kMaxHeadLayers = 2u;

    inline constexpr std::array<uint8_t, 4> kYfmwMagic = {'Y', 'F', 'M', 'W'};

    // -------------------------------------------------------------------------
    // FNV-1a 64-bit hash (used for observation_schema_hash verification).
    // -------------------------------------------------------------------------
    constexpr uint64_t ComputeFNV1a64(const char* data, size_t len) noexcept
    {
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 0; i < len; ++i)
        {
            hash ^= static_cast<uint64_t>(static_cast<unsigned char>(data[i]));
            hash *= 1099511628211ull;
        }
        return hash;
    }

    constexpr uint64_t ComputeFNV1a64(std::string_view sv) noexcept
    {
        return ComputeFNV1a64(sv.data(), sv.size());
    }

    // -------------------------------------------------------------------------
    // Self-contained FIPS 180-4 SHA-256 implementation.
    // -------------------------------------------------------------------------
    class FSha256
    {
    public:
        FSha256() noexcept { Reset(); }

        void Reset() noexcept
        {
            State_[0] = 0x6a09e667u;
            State_[1] = 0xbb67ae85u;
            State_[2] = 0x3c6ef372u;
            State_[3] = 0xa54ff53au;
            State_[4] = 0x510e527fu;
            State_[5] = 0x9b05688cu;
            State_[6] = 0x1f83d9abu;
            State_[7] = 0x5be0cd19u;
            BitCount_ = 0u;
            BufLen_ = 0u;
        }

        void Update(const uint8_t* data, size_t len) noexcept
        {
            if (len == 0u || data == nullptr)
            {
                return;
            }
            BitCount_ += static_cast<uint64_t>(len) * 8u;
            size_t offset = 0u;
            if (BufLen_ > 0u)
            {
                const size_t fill = std::min(len, size_t{64u} - BufLen_);
                std::memcpy(Buffer_.data() + BufLen_, data, fill);
                BufLen_ += fill;
                offset += fill;
                if (BufLen_ == 64u)
                {
                    Compress(Buffer_.data());
                    BufLen_ = 0u;
                }
            }
            while (offset + 64u <= len)
            {
                Compress(data + offset);
                offset += 64u;
            }
            if (offset < len)
            {
                BufLen_ = len - offset;
                std::memcpy(Buffer_.data(), data + offset, BufLen_);
            }
        }

        std::array<uint8_t, 32> Finalize() noexcept
        {
            Buffer_[BufLen_++] = 0x80u;
            if (BufLen_ > 56u)
            {
                while (BufLen_ < 64u)
                {
                    Buffer_[BufLen_++] = 0u;
                }
                Compress(Buffer_.data());
                BufLen_ = 0u;
            }
            while (BufLen_ < 56u)
            {
                Buffer_[BufLen_++] = 0u;
            }
            for (int i = 7; i >= 0; --i)
            {
                Buffer_[BufLen_++] = static_cast<uint8_t>((BitCount_ >> (i * 8)) & 0xffu);
            }
            Compress(Buffer_.data());
            BufLen_ = 0u;

            std::array<uint8_t, 32> digest{};
            for (size_t i = 0; i < 8u; ++i)
            {
                digest[i * 4u + 0u] = static_cast<uint8_t>((State_[i] >> 24) & 0xffu);
                digest[i * 4u + 1u] = static_cast<uint8_t>((State_[i] >> 16) & 0xffu);
                digest[i * 4u + 2u] = static_cast<uint8_t>((State_[i] >> 8) & 0xffu);
                digest[i * 4u + 3u] = static_cast<uint8_t>(State_[i] & 0xffu);
            }
            return digest;
        }

    private:
        static constexpr uint32_t RotR(uint32_t x, uint32_t n) noexcept
        {
            return (x >> n) | (x << (32u - n));
        }

        void Compress(const uint8_t* block) noexcept
        {
            static constexpr std::array<uint32_t, 64> kRound = {
                0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
                0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
                0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
                0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
                0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
                0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
                0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
                0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
                0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
                0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
                0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
                0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
                0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
                0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
                0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
                0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
            };

            std::array<uint32_t, 64> w{};
            for (size_t i = 0; i < 16u; ++i)
            {
                w[i] = (static_cast<uint32_t>(block[i * 4u + 0u]) << 24) |
                       (static_cast<uint32_t>(block[i * 4u + 1u]) << 16) |
                       (static_cast<uint32_t>(block[i * 4u + 2u]) << 8) |
                       static_cast<uint32_t>(block[i * 4u + 3u]);
            }
            for (size_t i = 16; i < 64u; ++i)
            {
                const uint32_t s0 = RotR(w[i - 15u], 7u) ^ RotR(w[i - 15u], 18u) ^ (w[i - 15u] >> 3u);
                const uint32_t s1 = RotR(w[i - 2u], 17u) ^ RotR(w[i - 2u], 19u) ^ (w[i - 2u] >> 10u);
                w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
            }

            uint32_t a = State_[0];
            uint32_t b = State_[1];
            uint32_t c = State_[2];
            uint32_t d = State_[3];
            uint32_t e = State_[4];
            uint32_t f = State_[5];
            uint32_t g = State_[6];
            uint32_t h = State_[7];

            for (size_t i = 0; i < 64u; ++i)
            {
                const uint32_t sig1 = RotR(e, 6u) ^ RotR(e, 11u) ^ RotR(e, 25u);
                const uint32_t ch = (e & f) ^ ((~e) & g);
                const uint32_t temp1 = h + sig1 + ch + kRound[i] + w[i];
                const uint32_t sig0 = RotR(a, 2u) ^ RotR(a, 13u) ^ RotR(a, 22u);
                const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                const uint32_t temp2 = sig0 + maj;

                h = g;
                g = f;
                f = e;
                e = d + temp1;
                d = c;
                c = b;
                b = a;
                a = temp1 + temp2;
            }

            State_[0] += a;
            State_[1] += b;
            State_[2] += c;
            State_[3] += d;
            State_[4] += e;
            State_[5] += f;
            State_[6] += g;
            State_[7] += h;
        }

        std::array<uint32_t, 8> State_{};
        std::array<uint8_t, 64> Buffer_{};
        uint64_t BitCount_ = 0u;
        size_t BufLen_ = 0u;
    };

    inline std::array<uint8_t, 32> Sha256(std::span<const uint8_t> data) noexcept
    {
        FSha256 ctx;
        ctx.Update(data.data(), data.size());
        return ctx.Finalize();
    }

    inline std::string Sha256Hex(const uint8_t* data, size_t len)
    {
        FSha256 ctx;
        ctx.Update(data, len);
        const std::array<uint8_t, 32> digest = ctx.Finalize();
        static constexpr char kHex[] = "0123456789abcdef";
        std::string out(64u, '0');
        for (size_t i = 0; i < 32u; ++i)
        {
            out[i * 2u + 0u] = kHex[(digest[i] >> 4) & 0x0fu];
            out[i * 2u + 1u] = kHex[digest[i] & 0x0fu];
        }
        return out;
    }

    inline std::string Sha256Hex(std::span<const uint8_t> data)
    {
        return Sha256Hex(data.data(), data.size());
    }

    // -------------------------------------------------------------------------
    // Schema & Model metadata structs.
    // -------------------------------------------------------------------------
    enum class EActivation : uint8_t
    {
        None = 0,
        Relu = 1,
        Tanh = 2,
        Sigmoid = 3
    };

    struct FLayerSpec
    {
        std::string WeightTensor;
        std::string BiasTensor;
        uint32_t InputDim = 0u;
        uint32_t OutputDim = 0u;
        EActivation Activation = EActivation::None;
        // Resolved at load time for zero-lookup inference.
        int32_t WeightTensorIndex = -1;
        int32_t BiasTensorIndex = -1;
    };

    struct FHeadSpec
    {
        std::string Name;
        uint32_t InputDim = 0u;
        uint32_t OutputDim = 0u;
        std::vector<FLayerSpec> Layers; // 1 (linear) or 2 (MLP) layers
    };

    struct FModelSchema
    {
        uint32_t Version = 0u;
        std::string SimVersion;
        uint64_t ObservationSchemaHash = 0u;
        std::vector<std::string> FeatureNames;
        std::vector<float> NormMean;
        std::vector<float> NormStd;
        float LegacyScoreMean = 0.f;
        float LegacyScoreStd = 1.f;
        std::string WeightsSha256;
        float CalibrationBrier = 0.f;
        bool bCalibrated = false;
        std::vector<float> ConfidenceTable;
        std::vector<FHeadSpec> Heads;
    };

    struct FTensorDesc
    {
        std::string Name;
        std::array<uint32_t, 4> Dims{1u, 1u, 1u, 1u};
        uint64_t ByteOffset = 0u;
        uint64_t ByteLen = 0u;
        size_t FloatOffset = 0u;
        size_t FloatCount = 0u;
    };

    struct FLoadOptions
    {
        bool bVerifySchemaHash = true;
        bool bRequireCalibrated = false;
        size_t MaxMemoryBytes = kMaxWeightsBytes;
    };

    namespace Detail
    {
        inline void SetErr(std::string* outError, std::string_view msg)
        {
            if (outError != nullptr)
            {
                outError->assign(msg);
            }
        }

        inline uint32_t ReadU32LE(const uint8_t* ptr) noexcept
        {
            return static_cast<uint32_t>(ptr[0]) |
                   (static_cast<uint32_t>(ptr[1]) << 8) |
                   (static_cast<uint32_t>(ptr[2]) << 16) |
                   (static_cast<uint32_t>(ptr[3]) << 24);
        }

        inline uint64_t ReadU64LE(const uint8_t* ptr) noexcept
        {
            return static_cast<uint64_t>(ReadU32LE(ptr)) |
                   (static_cast<uint64_t>(ReadU32LE(ptr + 4u)) << 32);
        }

        inline float ReadF32LE(const uint8_t* ptr) noexcept
        {
            const uint32_t bits = ReadU32LE(ptr);
            float out = 0.f;
            std::memcpy(&out, &bits, sizeof(float));
            return out;
        }

        inline bool IsHexChar(char ch) noexcept
        {
            return (ch >= '0' && ch <= '9') ||
                   (ch >= 'a' && ch <= 'f') ||
                   (ch >= 'A' && ch <= 'F');
        }

        inline char ToLowerAscii(char ch) noexcept
        {
            return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + ('a' - 'A')) : ch;
        }

        inline bool NormalizeSha256Hex(std::string_view raw, std::string& outLower)
        {
            if (raw.size() != 64u)
            {
                return false;
            }
            outLower.resize(64u);
            for (size_t i = 0; i < 64u; ++i)
            {
                if (!IsHexChar(raw[i]))
                {
                    return false;
                }
                outLower[i] = ToLowerAscii(raw[i]);
            }
            return true;
        }

        inline bool ParseSha256FileText(std::string_view text, std::string& outLower)
        {
            size_t start = 0u;
            while (start < text.size() &&
                   (text[start] == ' ' || text[start] == '\t' ||
                    text[start] == '\r' || text[start] == '\n'))
            {
                ++start;
            }
            if (text.size() - start < 64u)
            {
                return false;
            }
            const std::string_view token = text.substr(start, 64u);
            if (!NormalizeSha256Hex(token, outLower))
            {
                return false;
            }
            const size_t after = start + 64u;
            if (after < text.size())
            {
                const char sep = text[after];
                if (sep != ' ' && sep != '\t' && sep != '\r' && sep != '\n')
                {
                    return false;
                }
            }
            return true;
        }

        inline bool ParseHexU64(std::string_view raw, uint64_t& outVal) noexcept
        {
            if (raw.size() >= 2u && raw[0] == '0' && (raw[1] == 'x' || raw[1] == 'X'))
            {
                raw.remove_prefix(2u);
            }
            if (raw.empty() || raw.size() > 16u)
            {
                return false;
            }
            uint64_t acc = 0u;
            for (const char ch : raw)
            {
                uint64_t digit = 0u;
                if (ch >= '0' && ch <= '9')
                {
                    digit = static_cast<uint64_t>(ch - '0');
                }
                else if (ch >= 'a' && ch <= 'f')
                {
                    digit = static_cast<uint64_t>(10 + (ch - 'a'));
                }
                else if (ch >= 'A' && ch <= 'F')
                {
                    digit = static_cast<uint64_t>(10 + (ch - 'A'));
                }
                else
                {
                    return false;
                }
                acc = (acc << 4) | digit;
            }
            outVal = acc;
            return true;
        }

        inline bool ParseActivation(std::string_view s, EActivation& outAct) noexcept
        {
            if (s == "none" || s == "linear")
            {
                outAct = EActivation::None;
                return true;
            }
            if (s == "relu")
            {
                outAct = EActivation::Relu;
                return true;
            }
            if (s == "tanh")
            {
                outAct = EActivation::Tanh;
                return true;
            }
            if (s == "sigmoid")
            {
                outAct = EActivation::Sigmoid;
                return true;
            }
            return false;
        }

        inline float ApplyActivation(float x, EActivation act) noexcept
        {
            switch (act)
            {
                case EActivation::None:
                    return x;
                case EActivation::Relu:
                    return x > 0.f ? x : 0.f;
                case EActivation::Tanh:
                    return std::tanh(x);
                case EActivation::Sigmoid:
                {
                    if (x >= 0.f)
                    {
                        const float z = std::exp(-x);
                        return 1.f / (1.f + z);
                    }
                    const float z = std::exp(x);
                    return z / (1.f + z);
                }
            }
            return std::numeric_limits<float>::quiet_NaN();
        }

        inline bool CheckedMulU64(uint64_t a, uint64_t b, uint64_t& out) noexcept
        {
            if (a != 0u && b > std::numeric_limits<uint64_t>::max() / a)
            {
                return false;
            }
            out = a * b;
            return true;
        }

        inline bool ReadFileBounded(const std::string& path,
                                    size_t maxBytes,
                                    std::vector<uint8_t>& outBytes,
                                    std::string* outError)
        {
            std::ifstream stream(path, std::ios::binary | std::ios::ate);
            if (!stream.is_open())
            {
                SetErr(outError, "failed to open file: " + path);
                return false;
            }
            const std::streamoff fileSize = stream.tellg();
            if (fileSize < 0)
            {
                SetErr(outError, "failed to determine file size: " + path);
                return false;
            }
            if (static_cast<uint64_t>(fileSize) > static_cast<uint64_t>(maxBytes))
            {
                SetErr(outError, "file exceeds size limit: " + path);
                return false;
            }
            outBytes.resize(static_cast<size_t>(fileSize));
            stream.seekg(0, std::ios::beg);
            if (fileSize > 0)
            {
                if (!stream.read(reinterpret_cast<char*>(outBytes.data()), fileSize))
                {
                    outBytes.clear();
                    SetErr(outError, "failed to read file: " + path);
                    return false;
                }
            }
            return true;
        }

        // Strict recursive-descent JSON subset parser for schema.json.
        class FSchemaJsonParser
        {
        public:
            explicit FSchemaJsonParser(std::string_view text) noexcept
                : Text_(text)
            {
            }

            bool Parse(FModelSchema& outSchema, std::string* outError)
            {
                outSchema = FModelSchema{};
                SkipWs();
                if (!Consume('{'))
                {
                    return Fail(outError, "schema.json must start with '{'");
                }
                ++Depth_;

                bool hasVersion = false;
                bool hasSimVersion = false;
                bool hasSchemaHash = false;
                bool hasFeatureNames = false;
                bool hasNormMean = false;
                bool hasNormStd = false;
                bool hasLegacyMean = false;
                bool hasLegacyStd = false;
                bool hasWeightsSha = false;
                bool hasBrier = false;
                bool hasCalibrated = false;
                bool hasConfidence = false;
                bool hasHeads = false;

                SkipWs();
                if (Peek() == '}')
                {
                    return Fail(outError, "schema.json cannot be empty");
                }

                while (true)
                {
                    std::string key;
                    if (!ParseString(key, outError))
                    {
                        return false;
                    }
                    SkipWs();
                    if (!Consume(':'))
                    {
                        return Fail(outError, "expected ':' after key in schema.json");
                    }
                    SkipWs();

                    auto dupErr = [&](std::string_view k)
                    {
                        return Fail(outError, "duplicate key in schema.json: " + std::string(k));
                    };

                    if (key == "version")
                    {
                        if (hasVersion) { return dupErr(key); }
                        uint64_t val = 0u;
                        if (!ParseUInt64(val, outError) || val > std::numeric_limits<uint32_t>::max())
                        {
                            return Fail(outError, "invalid schema version");
                        }
                        outSchema.Version = static_cast<uint32_t>(val);
                        hasVersion = true;
                    }
                    else if (key == "sim_version")
                    {
                        if (hasSimVersion) { return dupErr(key); }
                        if (!ParseString(outSchema.SimVersion, outError)) { return false; }
                        hasSimVersion = true;
                    }
                    else if (key == "observation_schema_hash")
                    {
                        if (hasSchemaHash) { return dupErr(key); }
                        if (Peek() == '"')
                        {
                            std::string hexStr;
                            if (!ParseString(hexStr, outError) ||
                                !ParseHexU64(hexStr, outSchema.ObservationSchemaHash))
                            {
                                return Fail(outError, "invalid observation_schema_hash hex string");
                            }
                        }
                        else
                        {
                            if (!ParseUInt64(outSchema.ObservationSchemaHash, outError))
                            {
                                return Fail(outError, "invalid observation_schema_hash integer");
                            }
                        }
                        hasSchemaHash = true;
                    }
                    else if (key == "feature_names")
                    {
                        if (hasFeatureNames) { return dupErr(key); }
                        if (!ParseStringArray(outSchema.FeatureNames, outError)) { return false; }
                        hasFeatureNames = true;
                    }
                    else if (key == "norm_mean")
                    {
                        if (hasNormMean) { return dupErr(key); }
                        if (!ParseFloatArray(outSchema.NormMean, outError)) { return false; }
                        hasNormMean = true;
                    }
                    else if (key == "norm_std")
                    {
                        if (hasNormStd) { return dupErr(key); }
                        if (!ParseFloatArray(outSchema.NormStd, outError)) { return false; }
                        hasNormStd = true;
                    }
                    else if (key == "legacy_score_mean")
                    {
                        if (hasLegacyMean) { return dupErr(key); }
                        if (!ParseFloat(outSchema.LegacyScoreMean, outError)) { return false; }
                        hasLegacyMean = true;
                    }
                    else if (key == "legacy_score_std")
                    {
                        if (hasLegacyStd) { return dupErr(key); }
                        if (!ParseFloat(outSchema.LegacyScoreStd, outError)) { return false; }
                        hasLegacyStd = true;
                    }
                    else if (key == "weights_sha256")
                    {
                        if (hasWeightsSha) { return dupErr(key); }
                        std::string rawSha;
                        if (!ParseString(rawSha, outError) ||
                            !NormalizeSha256Hex(rawSha, outSchema.WeightsSha256))
                        {
                            return Fail(outError, "invalid weights_sha256 in schema.json");
                        }
                        hasWeightsSha = true;
                    }
                    else if (key == "calibration_brier")
                    {
                        if (hasBrier) { return dupErr(key); }
                        if (!ParseFloat(outSchema.CalibrationBrier, outError)) { return false; }
                        hasBrier = true;
                    }
                    else if (key == "calibrated")
                    {
                        if (hasCalibrated) { return dupErr(key); }
                        if (!ParseBool(outSchema.bCalibrated, outError)) { return false; }
                        hasCalibrated = true;
                    }
                    else if (key == "confidence_table")
                    {
                        if (hasConfidence) { return dupErr(key); }
                        if (!ParseFloatArray(outSchema.ConfidenceTable, outError)) { return false; }
                        hasConfidence = true;
                    }
                    else if (key == "heads")
                    {
                        if (hasHeads) { return dupErr(key); }
                        if (!ParseHeads(outSchema.Heads, outError)) { return false; }
                        hasHeads = true;
                    }
                    else
                    {
                        return Fail(outError, "unknown key in schema.json: " + key);
                    }

                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == '}')
                        {
                            return Fail(outError, "trailing comma in schema.json");
                        }
                        continue;
                    }
                    if (Consume('}'))
                    {
                        break;
                    }
                    return Fail(outError, "expected ',' or '}' in schema.json");
                }

                --Depth_;
                SkipWs();
                if (Pos_ != Text_.size())
                {
                    return Fail(outError, "unexpected trailing content in schema.json");
                }

                if (!hasVersion || !hasSimVersion || !hasSchemaHash || !hasFeatureNames ||
                    !hasNormMean || !hasNormStd || !hasLegacyMean || !hasLegacyStd ||
                    !hasWeightsSha || !hasBrier || !hasCalibrated || !hasConfidence || !hasHeads)
                {
                    return Fail(outError, "schema.json is missing one or more required keys");
                }
                return true;
            }

        private:
            bool Fail(std::string* outError, std::string_view msg) const noexcept
            {
                SetErr(outError, msg);
                return false;
            }

            char Peek() const noexcept
            {
                return Pos_ < Text_.size() ? Text_[Pos_] : '\0';
            }

            bool Consume(char expected) noexcept
            {
                if (Peek() == expected)
                {
                    ++Pos_;
                    return true;
                }
                return false;
            }

            void SkipWs() noexcept
            {
                while (Pos_ < Text_.size())
                {
                    const char ch = Text_[Pos_];
                    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
                    {
                        ++Pos_;
                    }
                    else
                    {
                        break;
                    }
                }
            }

            bool EnterDepth(std::string* outError) noexcept
            {
                if (Depth_ >= kMaxJsonDepth)
                {
                    return Fail(outError, "schema.json exceeded maximum nesting depth");
                }
                ++Depth_;
                return true;
            }

            bool ParseString(std::string& outStr, std::string* outError)
            {
                outStr.clear();
                SkipWs();
                if (!Consume('"'))
                {
                    return Fail(outError, "expected JSON string");
                }
                while (Pos_ < Text_.size())
                {
                    const char ch = Text_[Pos_++];
                    if (ch == '"')
                    {
                        return true;
                    }
                    if (static_cast<unsigned char>(ch) < 0x20u)
                    {
                        return Fail(outError, "unescaped control character in JSON string");
                    }
                    if (ch == '\\')
                    {
                        if (Pos_ >= Text_.size())
                        {
                            return Fail(outError, "unterminated escape in JSON string");
                        }
                        const char esc = Text_[Pos_++];
                        switch (esc)
                        {
                            case '"':  outStr.push_back('"'); break;
                            case '\\': outStr.push_back('\\'); break;
                            case '/':  outStr.push_back('/'); break;
                            case 'b':  outStr.push_back('\b'); break;
                            case 'f':  outStr.push_back('\f'); break;
                            case 'n':  outStr.push_back('\n'); break;
                            case 'r':  outStr.push_back('\r'); break;
                            case 't':  outStr.push_back('\t'); break;
                            default:
                                return Fail(outError, "unsupported escape sequence in JSON string");
                        }
                    }
                    else
                    {
                        outStr.push_back(ch);
                    }
                }
                return Fail(outError, "unterminated JSON string");
            }

            bool ParseBool(bool& outVal, std::string* outError) noexcept
            {
                SkipWs();
                if (Text_.substr(Pos_, 4u) == "true")
                {
                    Pos_ += 4u;
                    outVal = true;
                    return true;
                }
                if (Text_.substr(Pos_, 5u) == "false")
                {
                    Pos_ += 5u;
                    outVal = false;
                    return true;
                }
                return Fail(outError, "expected JSON boolean");
            }

            bool ParseUInt64(uint64_t& outVal, std::string* outError) noexcept
            {
                SkipWs();
                const size_t start = Pos_;
                if (Pos_ >= Text_.size() || Text_[Pos_] < '0' || Text_[Pos_] > '9')
                {
                    return Fail(outError, "expected unsigned JSON integer");
                }
                if (Text_[Pos_] == '0' && Pos_ + 1u < Text_.size() &&
                    Text_[Pos_ + 1u] >= '0' && Text_[Pos_ + 1u] <= '9')
                {
                    return Fail(outError, "leading zero in JSON integer");
                }
                uint64_t acc = 0u;
                while (Pos_ < Text_.size() && Text_[Pos_] >= '0' && Text_[Pos_] <= '9')
                {
                    const uint64_t digit = static_cast<uint64_t>(Text_[Pos_] - '0');
                    if (acc > (std::numeric_limits<uint64_t>::max() - digit) / 10u)
                    {
                        return Fail(outError, "JSON integer overflow");
                    }
                    acc = acc * 10u + digit;
                    ++Pos_;
                }
                if (Pos_ == start)
                {
                    return Fail(outError, "empty JSON integer");
                }
                if (Pos_ < Text_.size() &&
                    (Text_[Pos_] == '.' || Text_[Pos_] == 'e' || Text_[Pos_] == 'E'))
                {
                    return Fail(outError, "expected integer, found floating-point token");
                }
                outVal = acc;
                return true;
            }

            bool ParseFloat(float& outVal, std::string* outError)
            {
                SkipWs();
                const size_t start = Pos_;
                if (Peek() == '-')
                {
                    ++Pos_;
                }
                if (Pos_ >= Text_.size() || Text_[Pos_] < '0' || Text_[Pos_] > '9')
                {
                    return Fail(outError, "expected JSON number");
                }
                if (Text_[Pos_] == '0')
                {
                    ++Pos_;
                    if (Pos_ < Text_.size() && Text_[Pos_] >= '0' && Text_[Pos_] <= '9')
                    {
                        return Fail(outError, "leading zero in JSON number");
                    }
                }
                else
                {
                    while (Pos_ < Text_.size() && Text_[Pos_] >= '0' && Text_[Pos_] <= '9')
                    {
                        ++Pos_;
                    }
                }
                if (Peek() == '.')
                {
                    ++Pos_;
                    if (Pos_ >= Text_.size() || Text_[Pos_] < '0' || Text_[Pos_] > '9')
                    {
                        return Fail(outError, "invalid fractional part in JSON number");
                    }
                    while (Pos_ < Text_.size() && Text_[Pos_] >= '0' && Text_[Pos_] <= '9')
                    {
                        ++Pos_;
                    }
                }
                if (Peek() == 'e' || Peek() == 'E')
                {
                    ++Pos_;
                    if (Peek() == '+' || Peek() == '-')
                    {
                        ++Pos_;
                    }
                    if (Pos_ >= Text_.size() || Text_[Pos_] < '0' || Text_[Pos_] > '9')
                    {
                        return Fail(outError, "invalid exponent in JSON number");
                    }
                    while (Pos_ < Text_.size() && Text_[Pos_] >= '0' && Text_[Pos_] <= '9')
                    {
                        ++Pos_;
                    }
                }
                const std::string_view token = Text_.substr(start, Pos_ - start);
                char stackBuf[65];
                std::string heapBuf;
                const char* cstr = nullptr;
                if (token.size() < sizeof(stackBuf))
                {
                    std::memcpy(stackBuf, token.data(), token.size());
                    stackBuf[token.size()] = '\0';
                    cstr = stackBuf;
                }
                else
                {
                    heapBuf.assign(token);
                    cstr = heapBuf.c_str();
                }
                char* endPtr = nullptr;
                errno = 0;
#if defined(__APPLE__)
                const double parsed = strtod_l(cstr, &endPtr, LC_C_LOCALE);
#elif defined(_WIN32)
                static const _locale_t kCLocale = _create_locale(LC_NUMERIC, "C");
                const double parsed = (kCLocale != nullptr)
                    ? _strtod_l(cstr, &endPtr, kCLocale)
                    : std::strtod(cstr, &endPtr);
#else
                static const locale_t kCLocale = newlocale(LC_NUMERIC_MASK, "C", static_cast<locale_t>(nullptr));
                const double parsed = (kCLocale != nullptr)
                    ? strtod_l(cstr, &endPtr, kCLocale)
                    : std::strtod(cstr, &endPtr);
#endif
                if (errno == ERANGE || endPtr != cstr + token.size() || !std::isfinite(parsed))
                {
                    return Fail(outError, "non-finite or invalid JSON number");
                }
                const float fval = static_cast<float>(parsed);
                if (!std::isfinite(fval))
                {
                    return Fail(outError, "JSON number overflows float32");
                }
                outVal = fval;
                return true;
            }

            bool ParseStringArray(std::vector<std::string>& outArr, std::string* outError)
            {
                outArr.clear();
                if (!EnterDepth(outError)) { return false; }
                if (!Consume('['))
                {
                    return Fail(outError, "expected '[' for string array");
                }
                SkipWs();
                if (Consume(']'))
                {
                    --Depth_;
                    return true;
                }
                while (true)
                {
                    std::string item;
                    if (!ParseString(item, outError)) { return false; }
                    outArr.push_back(std::move(item));
                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == ']') { return Fail(outError, "trailing comma in JSON array"); }
                        continue;
                    }
                    if (Consume(']'))
                    {
                        --Depth_;
                        return true;
                    }
                    return Fail(outError, "expected ',' or ']' in string array");
                }
            }

            bool ParseFloatArray(std::vector<float>& outArr, std::string* outError)
            {
                outArr.clear();
                if (!EnterDepth(outError)) { return false; }
                if (!Consume('['))
                {
                    return Fail(outError, "expected '[' for float array");
                }
                SkipWs();
                if (Consume(']'))
                {
                    --Depth_;
                    return true;
                }
                while (true)
                {
                    float item = 0.f;
                    if (!ParseFloat(item, outError)) { return false; }
                    outArr.push_back(item);
                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == ']') { return Fail(outError, "trailing comma in JSON array"); }
                        continue;
                    }
                    if (Consume(']'))
                    {
                        --Depth_;
                        return true;
                    }
                    return Fail(outError, "expected ',' or ']' in float array");
                }
            }

            bool ParseLayer(FLayerSpec& outLayer, std::string* outError)
            {
                outLayer = FLayerSpec{};
                if (!EnterDepth(outError)) { return false; }
                if (!Consume('{'))
                {
                    return Fail(outError, "expected '{' for layer object");
                }
                bool hasWeight = false;
                bool hasBias = false;
                bool hasIn = false;
                bool hasOut = false;
                bool hasAct = false;

                SkipWs();
                if (Peek() == '}')
                {
                    return Fail(outError, "layer object cannot be empty");
                }
                while (true)
                {
                    std::string key;
                    if (!ParseString(key, outError)) { return false; }
                    SkipWs();
                    if (!Consume(':')) { return Fail(outError, "expected ':' in layer object"); }
                    SkipWs();

                    if (key == "weight")
                    {
                        if (hasWeight) { return Fail(outError, "duplicate layer weight key"); }
                        if (!ParseString(outLayer.WeightTensor, outError)) { return false; }
                        hasWeight = true;
                    }
                    else if (key == "bias")
                    {
                        if (hasBias) { return Fail(outError, "duplicate layer bias key"); }
                        if (!ParseString(outLayer.BiasTensor, outError)) { return false; }
                        hasBias = true;
                    }
                    else if (key == "input_dim")
                    {
                        if (hasIn) { return Fail(outError, "duplicate layer input_dim key"); }
                        uint64_t val = 0u;
                        if (!ParseUInt64(val, outError) || val == 0u ||
                            val > std::numeric_limits<uint32_t>::max())
                        {
                            return Fail(outError, "invalid layer input_dim");
                        }
                        outLayer.InputDim = static_cast<uint32_t>(val);
                        hasIn = true;
                    }
                    else if (key == "output_dim")
                    {
                        if (hasOut) { return Fail(outError, "duplicate layer output_dim key"); }
                        uint64_t val = 0u;
                        if (!ParseUInt64(val, outError) || val == 0u ||
                            val > std::numeric_limits<uint32_t>::max())
                        {
                            return Fail(outError, "invalid layer output_dim");
                        }
                        outLayer.OutputDim = static_cast<uint32_t>(val);
                        hasOut = true;
                    }
                    else if (key == "activation")
                    {
                        if (hasAct) { return Fail(outError, "duplicate layer activation key"); }
                        std::string actStr;
                        if (!ParseString(actStr, outError) ||
                            !ParseActivation(actStr, outLayer.Activation))
                        {
                            return Fail(outError, "invalid layer activation");
                        }
                        hasAct = true;
                    }
                    else
                    {
                        return Fail(outError, "unknown key in layer object: " + key);
                    }

                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == '}') { return Fail(outError, "trailing comma in layer object"); }
                        continue;
                    }
                    if (Consume('}'))
                    {
                        break;
                    }
                    return Fail(outError, "expected ',' or '}' in layer object");
                }
                --Depth_;
                if (!hasWeight || !hasBias || !hasIn || !hasOut || !hasAct)
                {
                    return Fail(outError, "layer object missing required fields");
                }
                return true;
            }

            bool ParseHead(FHeadSpec& outHead, std::string* outError)
            {
                outHead = FHeadSpec{};
                if (!EnterDepth(outError)) { return false; }
                if (!Consume('{'))
                {
                    return Fail(outError, "expected '{' for head object");
                }
                bool hasName = false;
                bool hasIn = false;
                bool hasOut = false;
                bool hasLayers = false;

                SkipWs();
                if (Peek() == '}')
                {
                    return Fail(outError, "head object cannot be empty");
                }
                while (true)
                {
                    std::string key;
                    if (!ParseString(key, outError)) { return false; }
                    SkipWs();
                    if (!Consume(':')) { return Fail(outError, "expected ':' in head object"); }
                    SkipWs();

                    if (key == "name")
                    {
                        if (hasName) { return Fail(outError, "duplicate head name key"); }
                        if (!ParseString(outHead.Name, outError)) { return false; }
                        hasName = true;
                    }
                    else if (key == "input_dim")
                    {
                        if (hasIn) { return Fail(outError, "duplicate head input_dim key"); }
                        uint64_t val = 0u;
                        if (!ParseUInt64(val, outError) || val == 0u ||
                            val > std::numeric_limits<uint32_t>::max())
                        {
                            return Fail(outError, "invalid head input_dim");
                        }
                        outHead.InputDim = static_cast<uint32_t>(val);
                        hasIn = true;
                    }
                    else if (key == "output_dim")
                    {
                        if (hasOut) { return Fail(outError, "duplicate head output_dim key"); }
                        uint64_t val = 0u;
                        if (!ParseUInt64(val, outError) || val == 0u ||
                            val > std::numeric_limits<uint32_t>::max())
                        {
                            return Fail(outError, "invalid head output_dim");
                        }
                        outHead.OutputDim = static_cast<uint32_t>(val);
                        hasOut = true;
                    }
                    else if (key == "layers")
                    {
                        if (hasLayers) { return Fail(outError, "duplicate head layers key"); }
                        if (!EnterDepth(outError)) { return false; }
                        if (!Consume('[')) { return Fail(outError, "expected '[' for head layers"); }
                        SkipWs();
                        if (Peek() == ']')
                        {
                            return Fail(outError, "head layers cannot be empty");
                        }
                        while (true)
                        {
                            FLayerSpec layer;
                            if (!ParseLayer(layer, outError)) { return false; }
                            outHead.Layers.push_back(std::move(layer));
                            if (outHead.Layers.size() > kMaxHeadLayers)
                            {
                                return Fail(outError, "head exceeds max supported 2 MLP layers");
                            }
                            SkipWs();
                            if (Consume(','))
                            {
                                SkipWs();
                                if (Peek() == ']') { return Fail(outError, "trailing comma in layers"); }
                                continue;
                            }
                            if (Consume(']'))
                            {
                                break;
                            }
                            return Fail(outError, "expected ',' or ']' in head layers");
                        }
                        --Depth_;
                        hasLayers = true;
                    }
                    else
                    {
                        return Fail(outError, "unknown key in head object: " + key);
                    }

                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == '}') { return Fail(outError, "trailing comma in head object"); }
                        continue;
                    }
                    if (Consume('}'))
                    {
                        break;
                    }
                    return Fail(outError, "expected ',' or '}' in head object");
                }
                --Depth_;
                if (!hasName || !hasIn || !hasOut || !hasLayers)
                {
                    return Fail(outError, "head object missing required fields");
                }
                return true;
            }

            bool ParseHeads(std::vector<FHeadSpec>& outHeads, std::string* outError)
            {
                outHeads.clear();
                if (!EnterDepth(outError)) { return false; }
                if (!Consume('['))
                {
                    return Fail(outError, "expected '[' for heads");
                }
                SkipWs();
                if (Consume(']'))
                {
                    --Depth_;
                    return true;
                }
                while (true)
                {
                    FHeadSpec head;
                    if (!ParseHead(head, outError)) { return false; }
                    outHeads.push_back(std::move(head));
                    SkipWs();
                    if (Consume(','))
                    {
                        SkipWs();
                        if (Peek() == ']') { return Fail(outError, "trailing comma in heads"); }
                        continue;
                    }
                    if (Consume(']'))
                    {
                        --Depth_;
                        return true;
                    }
                    return Fail(outError, "expected ',' or ']' in heads");
                }
            }

            std::string_view Text_;
            size_t Pos_ = 0u;
            size_t Depth_ = 0u;
        };
    } // namespace Detail

    struct FLayerWeightsView
    {
        std::span<const float> Weights{}; // Row-major [OutputDim, InputDim]
        std::span<const float> Biases{};  // [OutputDim]
        uint32_t InputDim = 0u;
        uint32_t OutputDim = 0u;
        EActivation Activation = EActivation::None;
    };

    inline float ApplyActivation(float x, EActivation act) noexcept
    {
        return Detail::ApplyActivation(x, act);
    }

    // -------------------------------------------------------------------------
    // Policy model container: hard-validated load + zero-allocation forward.
    // -------------------------------------------------------------------------
    class FPolicyModel
    {
    public:
        void Clear() noexcept
        {
            bLoaded_ = false;
            Schema_ = FModelSchema{};
            Tensors_.clear();
            Weights_.clear();
            ActualSha256_.clear();
        }

        bool IsLoaded() const noexcept { return bLoaded_; }
        const FModelSchema& Schema() const noexcept { return Schema_; }
        const std::vector<FTensorDesc>& Tensors() const noexcept { return Tensors_; }
        const std::string& WeightsSha256() const noexcept { return ActualSha256_; }
        bool IsCalibrated() const noexcept { return bLoaded_ && Schema_.bCalibrated; }

        std::span<const float> TensorData(size_t tensorIdx) const noexcept
        {
            if (!bLoaded_ || tensorIdx >= Tensors_.size())
            {
                return {};
            }
            const FTensorDesc& desc = Tensors_[tensorIdx];
            return std::span<const float>(Weights_.data() + desc.FloatOffset, desc.FloatCount);
        }

        bool GetLayerWeightsView(size_t headIdx,
                                 size_t layerIdx,
                                 FLayerWeightsView& outView) const noexcept
        {
            outView = FLayerWeightsView{};
            if (!bLoaded_ || headIdx >= Schema_.Heads.size())
            {
                return false;
            }
            const FHeadSpec& head = Schema_.Heads[headIdx];
            if (layerIdx >= head.Layers.size())
            {
                return false;
            }
            const FLayerSpec& layer = head.Layers[layerIdx];
            if (layer.WeightTensorIndex < 0 || layer.BiasTensorIndex < 0)
            {
                return false;
            }
            outView.Weights = TensorData(static_cast<size_t>(layer.WeightTensorIndex));
            outView.Biases = TensorData(static_cast<size_t>(layer.BiasTensorIndex));
            outView.InputDim = layer.InputDim;
            outView.OutputDim = layer.OutputDim;
            outView.Activation = layer.Activation;
            return outView.Weights.size() == static_cast<size_t>(layer.OutputDim) * static_cast<size_t>(layer.InputDim) &&
                   outView.Biases.size() == static_cast<size_t>(layer.OutputDim);
        }

        int32_t FindHead(std::string_view name) const noexcept
        {
            for (size_t i = 0; i < Schema_.Heads.size(); ++i)
            {
                if (Schema_.Heads[i].Name == name)
                {
                    return static_cast<int32_t>(i);
                }
            }
            return -1;
        }

        int32_t FindTensor(std::string_view name) const noexcept
        {
            for (size_t i = 0; i < Tensors_.size(); ++i)
            {
                if (Tensors_[i].Name == name)
                {
                    return static_cast<int32_t>(i);
                }
            }
            return -1;
        }

        size_t RequiredScratchFloats(size_t headIdx) const noexcept
        {
            if (!bLoaded_ || headIdx >= Schema_.Heads.size())
            {
                return 0u;
            }
            const FHeadSpec& head = Schema_.Heads[headIdx];
            if (head.Layers.size() <= 1u)
            {
                return 0u;
            }
            return static_cast<size_t>(head.Layers[0].OutputDim);
        }

        bool LoadFromMemory(std::string_view schemaJson,
                            std::span<const uint8_t> weightsBytes,
                            std::string_view expectedWeightsSha256,
                            uint64_t expectedSchemaHash,
                            const FLoadOptions& options = {},
                            std::string* outError = nullptr)
        {
            Clear();

            const size_t memCap = std::min(options.MaxMemoryBytes, kMaxWeightsBytes);
            if (schemaJson.empty() || schemaJson.size() > kMaxSchemaBytes)
            {
                Detail::SetErr(outError, "schema.json is empty or exceeds size limit");
                return false;
            }
            if (weightsBytes.size() < 16u || weightsBytes.size() > memCap)
            {
                Detail::SetErr(outError, "weights.bin size out of bounds");
                return false;
            }

            std::string normalizedShaFile;
            if (!Detail::NormalizeSha256Hex(expectedWeightsSha256, normalizedShaFile))
            {
                Detail::SetErr(outError, "expected weights.sha256 is not valid 64-char hex");
                return false;
            }

            // 1. Parse and validate schema.json.
            FModelSchema parsedSchema;
            Detail::FSchemaJsonParser parser(schemaJson);
            if (!parser.Parse(parsedSchema, outError))
            {
                return false;
            }
            if (parsedSchema.Version != kFormatVersion)
            {
                Detail::SetErr(outError, "unsupported schema.json version");
                return false;
            }
            if (options.bVerifySchemaHash && parsedSchema.ObservationSchemaHash != expectedSchemaHash)
            {
                Detail::SetErr(outError, "observation_schema_hash mismatch");
                return false;
            }
            if (parsedSchema.FeatureNames.empty() ||
                parsedSchema.FeatureNames.size() != parsedSchema.NormMean.size() ||
                parsedSchema.FeatureNames.size() != parsedSchema.NormStd.size())
            {
                Detail::SetErr(outError, "feature_names/norm_mean/norm_std length mismatch or empty");
                return false;
            }
            for (size_t i = 0; i < parsedSchema.FeatureNames.size(); ++i)
            {
                if (parsedSchema.FeatureNames[i].empty() ||
                    !std::isfinite(parsedSchema.NormMean[i]) ||
                    !std::isfinite(parsedSchema.NormStd[i]) ||
                    parsedSchema.NormStd[i] <= 0.f)
                {
                    Detail::SetErr(outError, "invalid feature name or normalization stat");
                    return false;
                }
            }
            if (!std::isfinite(parsedSchema.LegacyScoreMean) ||
                !std::isfinite(parsedSchema.LegacyScoreStd) ||
                parsedSchema.LegacyScoreStd <= 0.f)
            {
                Detail::SetErr(outError, "invalid legacy score normalization stats");
                return false;
            }
            if (!std::isfinite(parsedSchema.CalibrationBrier) || parsedSchema.CalibrationBrier < 0.f)
            {
                Detail::SetErr(outError, "invalid calibration_brier value");
                return false;
            }
            for (const float conf : parsedSchema.ConfidenceTable)
            {
                if (!std::isfinite(conf) || conf < 0.f || conf > 1.f)
                {
                    Detail::SetErr(outError, "invalid confidence_table entry (must be finite in [0,1])");
                    return false;
                }
            }
            if (options.bRequireCalibrated && !parsedSchema.bCalibrated)
            {
                Detail::SetErr(outError, "model rejected because calibrated=false");
                return false;
            }

            // 2. Verify SHA-256 against both weights.sha256 and schema.json.
            const std::string actualSha = Sha256Hex(weightsBytes);
            if (actualSha != normalizedShaFile)
            {
                Detail::SetErr(outError, "weights.bin SHA-256 mismatch vs weights.sha256");
                return false;
            }
            if (actualSha != parsedSchema.WeightsSha256)
            {
                Detail::SetErr(outError, "weights.bin SHA-256 mismatch vs schema.json");
                return false;
            }

            // 3. Parse and validate YFMW binary header.
            const uint8_t* raw = weightsBytes.data();
            const size_t totalSize = weightsBytes.size();
            if (std::memcmp(raw, kYfmwMagic.data(), kYfmwMagic.size()) != 0)
            {
                Detail::SetErr(outError, "invalid YFMW magic");
                return false;
            }
            const uint32_t version = Detail::ReadU32LE(raw + 4u);
            if (version != kFormatVersion)
            {
                Detail::SetErr(outError, "unsupported YFMW version");
                return false;
            }
            const uint32_t endian = Detail::ReadU32LE(raw + 8u);
            if (endian != kEndianCheck)
            {
                Detail::SetErr(outError, "YFMW endian_check mismatch");
                return false;
            }
            const uint32_t tensorCount = Detail::ReadU32LE(raw + 12u);
            if (tensorCount > kMaxTensorCount)
            {
                Detail::SetErr(outError, "YFMW tensor_count exceeds cap");
                return false;
            }

            // 4. Parse descriptors with strict overflow & bounds checks.
            size_t cursor = 16u;
            std::vector<FTensorDesc> parsedTensors;
            parsedTensors.reserve(tensorCount);
            struct FByteRange
            {
                uint64_t Begin = 0u;
                uint64_t End = 0u;
            };
            std::vector<FByteRange> ranges;
            ranges.reserve(tensorCount);
            uint64_t totalFloats = 0u;

            for (uint32_t t = 0; t < tensorCount; ++t)
            {
                if (totalSize - cursor < 4u)
                {
                    Detail::SetErr(outError, "truncated YFMW descriptor (name_len)");
                    return false;
                }
                const uint32_t nameLen = Detail::ReadU32LE(raw + cursor);
                cursor += 4u;
                if (nameLen == 0u || nameLen > kMaxTensorNameLen)
                {
                    Detail::SetErr(outError, "invalid YFMW tensor name_len");
                    return false;
                }
                if (totalSize - cursor < static_cast<size_t>(nameLen) + 32u)
                {
                    Detail::SetErr(outError, "truncated YFMW descriptor payload");
                    return false;
                }
                FTensorDesc desc;
                desc.Name.assign(reinterpret_cast<const char*>(raw + cursor), nameLen);
                cursor += nameLen;
                for (const char ch : desc.Name)
                {
                    if (static_cast<unsigned char>(ch) < 0x20u)
                    {
                        Detail::SetErr(outError, "control char in YFMW tensor name");
                        return false;
                    }
                }
                for (const auto& existing : parsedTensors)
                {
                    if (existing.Name == desc.Name)
                    {
                        Detail::SetErr(outError, "duplicate YFMW tensor name: " + desc.Name);
                        return false;
                    }
                }

                uint64_t elemCount = 1u;
                for (size_t d = 0; d < 4u; ++d)
                {
                    desc.Dims[d] = Detail::ReadU32LE(raw + cursor);
                    cursor += 4u;
                    if (desc.Dims[d] == 0u)
                    {
                        Detail::SetErr(outError, "YFMW tensor dimension cannot be 0");
                        return false;
                    }
                    if (!Detail::CheckedMulU64(elemCount, desc.Dims[d], elemCount))
                    {
                        Detail::SetErr(outError, "YFMW tensor dimension product overflow");
                        return false;
                    }
                }
                uint64_t expectedByteLen = 0u;
                if (!Detail::CheckedMulU64(elemCount, 4u, expectedByteLen) ||
                    expectedByteLen > static_cast<uint64_t>(memCap))
                {
                    Detail::SetErr(outError, "YFMW tensor byte size overflow or exceeds cap");
                    return false;
                }

                desc.ByteOffset = Detail::ReadU64LE(raw + cursor);
                cursor += 8u;
                desc.ByteLen = Detail::ReadU64LE(raw + cursor);
                cursor += 8u;
                if (desc.ByteLen != expectedByteLen)
                {
                    Detail::SetErr(outError, "YFMW tensor byte_len does not match dims product");
                    return false;
                }
                if ((desc.ByteOffset & 3u) != 0u)
                {
                    Detail::SetErr(outError, "YFMW tensor byte_offset is not 4-byte aligned");
                    return false;
                }
                if (desc.ByteOffset > static_cast<uint64_t>(totalSize) ||
                    desc.ByteLen > static_cast<uint64_t>(totalSize) - desc.ByteOffset)
                {
                    Detail::SetErr(outError, "YFMW tensor payload out of file bounds");
                    return false;
                }
                if (totalFloats > (static_cast<uint64_t>(memCap) / 4u) - elemCount)
                {
                    Detail::SetErr(outError, "YFMW aggregate tensor memory exceeds cap");
                    return false;
                }

                desc.FloatOffset = static_cast<size_t>(totalFloats);
                desc.FloatCount = static_cast<size_t>(elemCount);
                totalFloats += elemCount;

                ranges.push_back(FByteRange{desc.ByteOffset, desc.ByteOffset + desc.ByteLen});
                parsedTensors.push_back(std::move(desc));
            }

            // Ensure descriptors do not collide with payload region or overlap each other.
            const uint64_t dataStart = static_cast<uint64_t>(cursor);
            std::sort(ranges.begin(), ranges.end(),
                      [](const FByteRange& lhs, const FByteRange& rhs)
                      {
                          return lhs.Begin < rhs.Begin ||
                                 (lhs.Begin == rhs.Begin && lhs.End < rhs.End);
                      });
            uint64_t prevEnd = dataStart;
            for (const FByteRange& range : ranges)
            {
                if (range.Begin < prevEnd)
                {
                    Detail::SetErr(outError, "YFMW tensor data overlaps header or another tensor");
                    return false;
                }
                prevEnd = range.End;
            }

            // 5. Decode all float32 payloads and verify every value is finite.
            std::vector<float> decodedWeights;
            decodedWeights.resize(static_cast<size_t>(totalFloats));
            for (const FTensorDesc& desc : parsedTensors)
            {
                const uint8_t* tensorRaw = raw + static_cast<size_t>(desc.ByteOffset);
                float* dst = decodedWeights.data() + desc.FloatOffset;
                for (size_t i = 0; i < desc.FloatCount; ++i)
                {
                    const float val = Detail::ReadF32LE(tensorRaw + i * 4u);
                    if (!std::isfinite(val))
                    {
                        Detail::SetErr(outError, "non-finite float32 weight in tensor: " + desc.Name);
                        return false;
                    }
                    dst[i] = val;
                }
            }

            // 6. Validate head definitions and bind tensor indices.
            for (size_t h = 0; h < parsedSchema.Heads.size(); ++h)
            {
                FHeadSpec& head = parsedSchema.Heads[h];
                if (head.Name.empty())
                {
                    Detail::SetErr(outError, "head name cannot be empty");
                    return false;
                }
                for (size_t prev = 0; prev < h; ++prev)
                {
                    if (parsedSchema.Heads[prev].Name == head.Name)
                    {
                        Detail::SetErr(outError, "duplicate head name: " + head.Name);
                        return false;
                    }
                }
                if (head.Layers.empty() || head.Layers.size() > kMaxHeadLayers)
                {
                    Detail::SetErr(outError, "head must have 1 or 2 layers");
                    return false;
                }
                uint32_t expectedIn = head.InputDim;
                for (FLayerSpec& layer : head.Layers)
                {
                    if (layer.InputDim != expectedIn)
                    {
                        Detail::SetErr(outError, "head layer input_dim chain mismatch: " + head.Name);
                        return false;
                    }
                    int32_t wIdx = -1;
                    int32_t bIdx = -1;
                    for (size_t t = 0; t < parsedTensors.size(); ++t)
                    {
                        if (parsedTensors[t].Name == layer.WeightTensor)
                        {
                            wIdx = static_cast<int32_t>(t);
                        }
                        if (parsedTensors[t].Name == layer.BiasTensor)
                        {
                            bIdx = static_cast<int32_t>(t);
                        }
                    }
                    if (wIdx < 0 || bIdx < 0)
                    {
                        Detail::SetErr(outError, "head references missing tensor: " + head.Name);
                        return false;
                    }
                    const FTensorDesc& wDesc = parsedTensors[static_cast<size_t>(wIdx)];
                    const FTensorDesc& bDesc = parsedTensors[static_cast<size_t>(bIdx)];
                    if (wDesc.Dims[0] != layer.OutputDim || wDesc.Dims[1] != layer.InputDim ||
                        wDesc.Dims[2] != 1u || wDesc.Dims[3] != 1u)
                    {
                        Detail::SetErr(outError, "weight tensor dims mismatch for layer: " + layer.WeightTensor);
                        return false;
                    }
                    if (bDesc.Dims[0] != layer.OutputDim || bDesc.Dims[1] != 1u ||
                        bDesc.Dims[2] != 1u || bDesc.Dims[3] != 1u)
                    {
                        Detail::SetErr(outError, "bias tensor dims mismatch for layer: " + layer.BiasTensor);
                        return false;
                    }
                    layer.WeightTensorIndex = wIdx;
                    layer.BiasTensorIndex = bIdx;
                    expectedIn = layer.OutputDim;
                }
                if (expectedIn != head.OutputDim)
                {
                    Detail::SetErr(outError, "head final output_dim mismatch: " + head.Name);
                    return false;
                }
            }

            Schema_ = std::move(parsedSchema);
            Tensors_ = std::move(parsedTensors);
            Weights_ = std::move(decodedWeights);
            ActualSha256_ = actualSha;
            bLoaded_ = true;
            return true;
        }

        bool LoadFromFiles(const std::string& schemaPath,
                           const std::string& weightsPath,
                           const std::string& sha256Path,
                           uint64_t expectedSchemaHash,
                           const FLoadOptions& options = {},
                           std::string* outError = nullptr)
        {
            Clear();
            std::vector<uint8_t> schemaBytes;
            std::vector<uint8_t> weightsBytes;
            std::vector<uint8_t> shaBytes;

            const size_t memCap = std::min(options.MaxMemoryBytes, kMaxWeightsBytes);
            if (!Detail::ReadFileBounded(schemaPath, kMaxSchemaBytes, schemaBytes, outError) ||
                !Detail::ReadFileBounded(weightsPath, memCap, weightsBytes, outError) ||
                !Detail::ReadFileBounded(sha256Path, kMaxShaFileBytes, shaBytes, outError))
            {
                return false;
            }

            std::string normalizedSha;
            const std::string_view shaText(reinterpret_cast<const char*>(shaBytes.data()), shaBytes.size());
            if (!Detail::ParseSha256FileText(shaText, normalizedSha))
            {
                Detail::SetErr(outError, "malformed weights.sha256 file");
                return false;
            }
            const std::string_view schemaText(reinterpret_cast<const char*>(schemaBytes.data()), schemaBytes.size());
            return LoadFromMemory(schemaText, weightsBytes, normalizedSha, expectedSchemaHash, options, outError);
        }

        bool LoadFromDirectory(const std::string& dirPath,
                               uint64_t expectedSchemaHash,
                               const FLoadOptions& options = {},
                               std::string* outError = nullptr)
        {
            const std::string sep = (!dirPath.empty() && dirPath.back() == '/') ? "" : "/";
            return LoadFromFiles(dirPath + sep + "schema.json",
                                 dirPath + sep + "weights.bin",
                                 dirPath + sep + "weights.sha256",
                                 expectedSchemaHash,
                                 options,
                                 outError);
        }

        // Zero-heap-allocation feature z-normalization.
        bool NormalizeFeatures(std::span<const float> raw,
                               std::span<float> normalized) const noexcept
        {
            if (!bLoaded_ ||
                raw.size() != Schema_.FeatureNames.size() ||
                normalized.size() != Schema_.FeatureNames.size())
            {
                return false;
            }
            for (size_t i = 0; i < raw.size(); ++i)
            {
                if (!std::isfinite(raw[i]))
                {
                    return false;
                }
                const float val = (raw[i] - Schema_.NormMean[i]) / Schema_.NormStd[i];
                if (!std::isfinite(val))
                {
                    return false;
                }
                normalized[i] = val;
            }
            return true;
        }

        // Zero-heap-allocation forward pass for linear or <=2-layer MLP head.
        // Rejects NaN/Inf inputs, intermediate activations, and outputs.
        bool ForwardHead(size_t headIdx,
                         std::span<const float> input,
                         std::span<float> output,
                         std::span<float> scratch = {}) const noexcept
        {
            if (!bLoaded_ || headIdx >= Schema_.Heads.size())
            {
                return false;
            }
            const FHeadSpec& head = Schema_.Heads[headIdx];
            if (input.size() != head.InputDim || output.size() != head.OutputDim)
            {
                return false;
            }
            if (scratch.size() < RequiredScratchFloats(headIdx))
            {
                return false;
            }
            for (const float v : input)
            {
                if (!std::isfinite(v))
                {
                    return false;
                }
            }

            if (head.Layers.size() == 1u)
            {
                return RunLayer(head.Layers[0], input, output);
            }
            const FLayerSpec& layer0 = head.Layers[0];
            const FLayerSpec& layer1 = head.Layers[1];
            const std::span<float> hidden = scratch.subspan(0u, layer0.OutputDim);
            if (!RunLayer(layer0, input, hidden))
            {
                return false;
            }
            return RunLayer(layer1, hidden, output);
        }

    private:
        bool RunLayer(const FLayerSpec& layer,
                      std::span<const float> inVec,
                      std::span<float> outVec) const noexcept
        {
            const FTensorDesc& wDesc = Tensors_[static_cast<size_t>(layer.WeightTensorIndex)];
            const FTensorDesc& bDesc = Tensors_[static_cast<size_t>(layer.BiasTensorIndex)];
            const float* wData = Weights_.data() + wDesc.FloatOffset;
            const float* bData = Weights_.data() + bDesc.FloatOffset;
            const size_t outDim = static_cast<size_t>(layer.OutputDim);
            const size_t inDim = static_cast<size_t>(layer.InputDim);

            for (size_t o = 0; o < outDim; ++o)
            {
                const float* row = wData + o * inDim;
                float acc = bData[o];
                for (size_t k = 0; k < inDim; ++k)
                {
                    acc += row[k] * inVec[k];
                }
                if (!std::isfinite(acc))
                {
                    return false;
                }
                const float activated = Detail::ApplyActivation(acc, layer.Activation);
                if (!std::isfinite(activated))
                {
                    return false;
                }
                outVec[o] = activated;
            }
            return true;
        }

        bool bLoaded_ = false;
        FModelSchema Schema_{};
        std::vector<FTensorDesc> Tensors_{};
        std::vector<float> Weights_{};
        std::string ActualSha256_{};
    };
} // namespace YSim::PolicyModelLoader
