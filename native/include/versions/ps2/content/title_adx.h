#pragma once
#include "host/disc/disc.h"
#include <string>
#include <vector>

namespace recvx
{
// Narrow, identity-gated ADV.AFS entry 3. Original floating decoder, one host
// batch. CRI ring-buffer chunk scheduling and PS2 floating parity are unverified.
bool decode_title_adx(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                      std::string &error);
bool decode_title_japanese(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                           std::string &error);
bool load_title_adx(RecvxDisc &disc, std::vector<int16_t> &pcm, std::string &error);
} // namespace recvx
