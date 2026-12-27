#include "versions/ps2/content/title_adx.h"
#include "versions/ps2/cri/adx_original.h"
#include "versions/ps2/content/baseline.h"
#include <cstring>

namespace recvx
{
static bool decode_plate(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                         std::string &error, bool japan)
{
    pcm.clear();
    error.clear();
    char hash[65];
    // Limit before hashing, allocation or calling an unbounded original decoder.
    // This profile is deliberately closed until other assets are audited.
    const char *expected = japan ?
        "88d6a0c261c0ae9fb2a47be43db92f667b153e675003cbc4234583e14efb1aaa" :
        "08e340abc8d74a25e923d00a66b2192001ff88cdc7f59125b5fdbb2fbaede594";
    if (bytes.size() != (japan ? 191322u : 229878u) ||
        !recvx_sha256_bytes(bytes.data(), bytes.size(), hash) || strcmp(hash, expected))
    {
        error = "Unsupported Title ADX identity/length";
        return false;
    }
    // Verified v3: encoding3, 18-byte blocks, 4-bit stereo, 48kHz,
    // Both have cutoff500, header36 and footer18. Only US has 16 pad samples.
    const size_t pairs = japan ? 5313u : 6384u;
    const size_t frames = japan ? 170016u : 204272u;
    std::vector<int16_t> left(pairs * 32), right(pairs * 32);
    // Aligned mutable storage: original decoder's API is non-const and performs
    // 16-bit reads. No const cast, unaligned overlay or disc struct reinterpretation.
    std::vector<int16_t> input(pairs * 18);
    memcpy(input.data(), bytes.data() + 36, input.size() * sizeof(int16_t));
    int16_t k0, k1, dl[2]{}, dr[2]{};
    ADX_GetCoefficient(500, 48000, &k0, &k1);
    if (k0 != 7400 || k1 != -3342 ||
        ADX_DecodeSteFloatAsSte(reinterpret_cast<int8_t *>(input.data()),
                                static_cast<int32_t>(pairs * 2), left.data(), dl, right.data(), dr,
                                k0, k1) != static_cast<int32_t>(pairs * 2))
    {
        error = "Original Title ADX coefficient/decode contract changed";
        return false;
    }
    pcm.resize(frames * 2);
    for (size_t i = 0; i < frames; ++i)
    {
        pcm[i * 2] = left[i];
        pcm[i * 2 + 1] = right[i];
    }
    return true;
}

bool decode_title_adx(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                      std::string &error)
{
    return decode_plate(bytes, pcm, error, false);
}

bool decode_title_japanese(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                           std::string &error)
{
    return decode_plate(bytes, pcm, error, true);
}

bool load_title_adx(RecvxDisc &disc, std::vector<int16_t> &pcm, std::string &error)
{
    pcm.clear();
    RecvxRange archive{}, entry{};
    RecvxAfs afs{};
    if (!recvx_disc_find(&disc, "ADV.AFS", &archive) || !recvx_afs_open(&disc, archive, &afs) ||
        !recvx_afs_entry(&disc, &afs, 3, &entry) || entry.size != 229878)
    {
        error = "Title ADX archive/entry rejected";
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(entry.size));
    if (!recvx_disc_read(&disc, entry, 0, bytes.data(), bytes.size()))
    {
        error = disc.error;
        return false;
    }
    return decode_title_adx(bytes, pcm, error);
}
} // namespace recvx
