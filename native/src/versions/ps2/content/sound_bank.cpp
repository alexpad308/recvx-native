#include "versions/ps2/content/sound_bank.h"
#include "versions/ps2/content/baseline.h"
#include "versions/ps2/content/sound_adpcm.h"
#include "versions/ps2/audio/sampled_owner.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace recvx
{
namespace
{
struct View
{
    const uint8_t *bytes;
    size_t size;
    View slice(size_t offset, size_t length) const
    {
        if (offset > size || length > size - offset)
            throw std::runtime_error("Sound bank reference exceeds its container");
        return {bytes + offset, length};
    }
    uint8_t u8(size_t offset) const
    {
        return *slice(offset, 1).bytes;
    }
    uint16_t u16(size_t offset) const
    {
        const auto p = slice(offset, 2).bytes;
        return static_cast<uint16_t>(p[0] | (p[1] << 8));
    }
    uint32_t u32(size_t offset) const
    {
        return static_cast<uint32_t>(u16(offset)) | (static_cast<uint32_t>(u16(offset + 2)) << 16);
    }
    void tag(const char *expected) const
    {
        if (memcmp(slice(0, 8).bytes, expected, 8))
            throw std::runtime_error("Unexpected system bank chunk tag");
    }
};
View chunk(View header, size_t offset, const char *tag)
{
    const auto prefix = header.slice(offset, 12);
    const uint32_t length = prefix.u32(8);
    if (length < 16)
        throw std::runtime_error("Invalid sound chunk length");
    auto value = header.slice(offset, length);
    value.tag(tag);
    return value;
}
uint32_t count(View chunk)
{
    const uint32_t maximum = chunk.u32(12);
    if (maximum >= 128)
        throw std::runtime_error("System bank index limit exceeded");
    chunk.slice(16, (maximum + 1) * 4);
    return maximum + 1;
}
View record(View chunk, uint32_t index, size_t length)
{
    const uint32_t total = count(chunk);
    if (index >= total)
        throw std::runtime_error("System bank index outside table");
    const uint32_t offset = chunk.u32(16 + index * 4);
    if (offset < 16 + total * 4)
        throw std::runtime_error("System bank record overlaps offset table");
    return chunk.slice(offset, length);
}
} // namespace

bool decode_spu_adpcm(const uint8_t *bytes, size_t size, std::vector<int16_t> &pcm,
                      std::string &error)
{
    pcm.clear();
    error.clear();
    if (!bytes || !size || size % 16 || size > 16 * 1024 * 1024)
    {
        error = "Invalid ADPCM buffer/alignment/size";
        return false;
    }
    RecvxAdpcmStream stream{};
    if (recvx_adpcm_stream_init(size,&stream)) {
        error="Invalid ADPCM stream size";return false;
    }
    bool ended = false;
    std::vector<int16_t> decoded;
    for (size_t offset = 0; offset < size; offset += 16)
    {
        const unsigned predictor = bytes[offset] >> 4, shift = bytes[offset] & 15;
        const unsigned flags = bytes[offset + 1];
        if (ended)
        {
            // COMMON.MLT has exactly one hardware stop/padding block after end.
            if (offset + 16 != size || bytes[offset] != 0 || flags != 7)
            {
                error = "Unsupported bytes after ADPCM end block";
                return false;
            }
            continue;
        }
        if (predictor > 4 || shift > 12 || (flags != 0 && flags != 1))
        {
            error = "Unsupported ADPCM predictor/shift/loop flags";
            return false;
        }
        int16_t samples[28];
        if (stream.next_block!=offset || recvx_adpcm_stream_next(bytes,size,&stream,samples)) {
            error="ADPCM block decode failed";return false;
        }
        decoded.insert(decoded.end(),samples,samples+28);
        ended = flags == 1;
    }
    if (!ended)
    {
        error = "Missing ADPCM end block";
        return false;
    }
    pcm.swap(decoded);
    return true;
}

bool parse_system_bank(const uint8_t *bytes, size_t size, std::vector<SystemSample> &samples,
                       std::string &error)
{
    samples.clear();
    error.clear();
    try
    {
        if (!bytes || size > 16 * 1024 * 1024)
            throw std::runtime_error("Invalid system bank buffer/size");
        const View bank{bytes, size};
        size_t end = 24;
        for (unsigned i = 0; i < 3; ++i)
        {
            const uint32_t offset = bank.u32(i * 8), length = bank.u32(i * 8 + 4);
            if (!length || offset < end)
                throw std::runtime_error("Overlapping or empty system bank sections");
            bank.slice(offset, length);
            end = static_cast<size_t>(offset) + length;
        }
        const auto header = bank.slice(bank.u32(0), bank.u32(4));
        const auto body = bank.slice(bank.u32(8), bank.u32(12));
        auto version = chunk(header, 0, "IECSsreV");
        if (version.size != 16 || version.u32(12) != 0x01010000)
            throw std::runtime_error("Unsupported system bank version");
        const auto head = chunk(header, 16, "IECSdaeH");
        if (head.size != 64 || head.u32(12) != header.size || head.u32(16) != body.size)
            throw std::runtime_error("System bank header/body sizes disagree");
        const auto programs = chunk(header, head.u32(20), "IECSgorP");
        const auto sets = chunk(header, head.u32(24), "IECStesS");
        const auto params = chunk(header, head.u32(28), "IECSlpmS");
        const auto waves = chunk(header, head.u32(32), "IECSigaV");
        // Verify this baseline's sequential chunk ownership, not merely tags.
        size_t next = 80;
        for (unsigned field : {32u, 28u, 24u, 20u})
        {
            if (head.u32(field) != next)
                throw std::runtime_error("Unexpected/overlapping system bank chunks");
            next += header.u32(next + 8);
        }
        if (next != header.size)
            throw std::runtime_error("Unaccounted system bank header bytes");
        std::vector<SystemSample> decoded;
        for (uint32_t index = 0; index < count(programs); ++index)
        {
            SystemSample sample;
            sample.program = index;
            const auto program = record(programs, index, 36);
            if (program.u8(4) != 1 || program.u8(5) != 20 || program.u32(0) != 36)
                throw std::runtime_error("Unsupported program split layout");
            const auto full = record(programs, index, 56);
            const auto split = full.slice(36, 20);
            sample.sample_set = split.u16(0);
            const auto set = record(sets, sample.sample_set, 6);
            if (set.u8(3) != 1)
                throw std::runtime_error("Unsupported layered sample set");
            sample.sample = set.u16(4);
            const auto param = record(params, sample.sample, 42);
            sample.wave = param.u16(0);
            const auto wave = record(waves, sample.wave, 8);
            if (wave.u8(6) != 0 || (wave.u8(7) != 0 && wave.u8(7) != 255))
                throw std::runtime_error("Unsupported looped system waveform");
            sample.body_offset = wave.u32(0);
            const uint32_t stop = sample.wave + 1 < count(waves)
                                      ? record(waves, sample.wave + 1, 8).u32(0)
                                      : static_cast<uint32_t>(body.size);
            if (stop <= sample.body_offset || sample.body_offset % 16)
                throw std::runtime_error("Invalid waveform order/alignment");
            sample.stored_bytes = stop - sample.body_offset;
            const auto adpcm = body.slice(sample.body_offset, sample.stored_bytes);
            sample.rate = wave.u16(4);
            if (sample.rate < 8000 || sample.rate > 48000)
                throw std::runtime_error("Unsupported waveform rate");
            sample.adsr1 = param.u16(18);
            sample.adsr2 = param.u16(20);
            sample.base_note = param.u8(11);
            sample.program_volume = program.u8(6);
            sample.split_volume = split.u8(16);
            sample.sample_volume = param.u8(16);
            sample.program_pan = program.u8(7);
            sample.split_pan = split.u8(17);
            sample.sample_pan = param.u8(13);
            sample.spu_attributes = param.u8(41);
            if (index <= 7 || index == 9 || index == 10)
            {
                auto profile_hash = [](View view, size_t reference, const char *expected)
                {
                    std::vector<uint8_t> normalized(view.bytes, view.bytes + view.size);
                    normalized[reference] = normalized[reference + 1] = 0;
                    char hash[65];
                    return recvx_sha256_bytes(normalized.data(), normalized.size(), hash) &&
                           !strcmp(hash, expected);
                };
                sample.start_profile_verified =
                    profile_hash(
                        full, 36,
                        "830311bdcc1978816d48642d434807da373e021daad321d5f079e665659c3160") &&
                    profile_hash(
                        set, 4,
                        "aea697a9f7e53cde23f67d64eb7ede4804c57c7835262107acdbe44540e09e2a") &&
                    profile_hash(
                        param, 0,
                        "be4901c81d9b400e7238b6107115fcc218fd429c3e143c5d5ec887a1df57a14f");
            }
            if (!decode_spu_adpcm(adpcm.bytes, adpcm.size, sample.pcm, error))
                return false;
            sample.adpcm.assign(adpcm.bytes,adpcm.bytes+adpcm.size);
            if(SampledResource::load(bytes,size,index,sample.resource)) {
                error="System sampled resource binding failed";
                return false;
            }
            decoded.push_back(std::move(sample));
        }
        samples.swap(decoded);
        return true;
    }
    catch (const std::exception &exception)
    {
        error = exception.what();
        return false;
    }
}

bool load_system_bank(RecvxDisc &disc, std::vector<SystemSample> &samples, std::string &error)
{
    samples.clear();
    RecvxRange range;
    char hash[65];
    if (!recvx_verify_us_baseline(&disc, hash) || !recvx_disc_find(&disc, "COMMON.MLT", &range) ||
        range.size != 58848)
    {
        error = "System bank requires the pinned US executable and COMMON.MLT size";
        return false;
    }
    std::vector<uint8_t> data(static_cast<size_t>(range.size));
    if (!recvx_disc_read(&disc, range, 0, data.data(), data.size()) ||
        !recvx_sha256_bytes(data.data(), data.size(), hash) ||
        strcmp(hash, "464977f3534e3fa9c9a0deec6bca8d4ba8791100ce6a18df31eb561e2220b21a"))
    {
        error = "System bank read/identity check failed";
        return false;
    }
    return parse_system_bank(data.data(), data.size(), samples, error);
}
} // namespace recvx
