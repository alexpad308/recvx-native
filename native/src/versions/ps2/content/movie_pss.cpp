#include "versions/ps2/content/movie_pss.h"
#include <cstring>
#include <utility>
#include <new>

namespace recvx {
namespace {
uint32_t le32(const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
uint64_t timestamp(const uint8_t *p) {
    return uint64_t(p[0]>>1 & 7)<<30 | uint64_t(p[1])<<22 |
           uint64_t(p[2]>>1)<<15 | uint64_t(p[3])<<7 | uint64_t(p[4]>>1);
}
}
bool movie_pcm_wave(const MoviePcm &pcm, std::vector<uint8_t> &out, std::string &error)
{
    error.clear();
    if (pcm.rate != 48000 || pcm.channels != 2 || pcm.samples.empty() ||
        pcm.samples.size() % pcm.channels || pcm.samples.size() > (UINT32_MAX-36u)/2u) {
        error = "PCM WAVE profile/size invalid";
        return false;
    }
    try {
        const uint32_t bytes = static_cast<uint32_t>(pcm.samples.size()*2u);
        std::vector<uint8_t> staged(44u+size_t(bytes), 0);
        auto word = [&](size_t at, uint32_t value, unsigned count) {
            for (unsigned i=0;i<count;++i) staged[at+i]=uint8_t(value>>(8*i));
        };
        std::memcpy(staged.data(), "RIFF", 4); word(4,bytes+36,4);
        std::memcpy(staged.data()+8, "WAVEfmt ", 8); word(16,16,4);
        word(20,1,2); word(22,pcm.channels,2); word(24,pcm.rate,4);
        word(28,pcm.rate*4,4); word(32,4,2); word(34,16,2);
        std::memcpy(staged.data()+36,"data",4); word(40,bytes,4);
        for (size_t i=0;i<pcm.samples.size();++i)
            word(44+i*2,static_cast<uint16_t>(pcm.samples[i]),2);
        out=std::move(staged);
        return true;
    } catch (const std::bad_alloc &) { error="PCM WAVE allocation failed"; return false; }
}

MoviePssResult decode_movie_pss_pcm(const uint8_t *data, size_t size, MoviePcm &out,
                                  std::string &error, size_t max_pcm_bytes)
{
    error.clear();
    auto fail = [&](MoviePssResult result, const char *reason) { error=reason; return result; };
    if (!data || !size) return fail(MoviePssResult::malformed, "empty PSS");
    if (size > 512u*1024u*1024u) return fail(MoviePssResult::budget, "PSS byte budget");
    try {
        MoviePcm staged;
        std::vector<uint8_t> ads;
        size_t cursor=0;
        bool ended=false;
        while (cursor<size) {
            if (ended || size-cursor<4 || std::memcmp(data+cursor,"\0\0\1",3))
                return fail(MoviePssResult::malformed,"PSS packet boundary");
            const uint8_t sid=data[cursor+3];
            if (sid==0xb9) { ended=true; cursor+=4; continue; }
            size_t length;
            if (sid==0xba) {
                if (size-cursor<14 || (data[cursor+4]&0xc0)!=0x40)
                    return fail(MoviePssResult::malformed,"MPEG-2 pack header");
                length=14u+(data[cursor+13]&7u);
            } else {
                if (size-cursor<6) return fail(MoviePssResult::malformed,"packet length missing");
                length=6u+(size_t(data[cursor+4])<<8)+data[cursor+5];
                if (length==6) return fail(MoviePssResult::unsupported,"unbounded PES");
            }
            if (length>size-cursor) return fail(MoviePssResult::malformed,"packet exceeds PSS");
            if (sid==0xbd || (sid>=0xc0 && sid<=0xef)) {
                if (length<9 || (data[cursor+6]&0xc0)!=0x80)
                    return fail(MoviePssResult::malformed,"PES header");
                const unsigned kind=data[cursor+7]>>6;
                const size_t header=data[cursor+8];
                const size_t payload=9u+header;
                if (payload>length || kind==1 || (kind && header<(kind==3?10u:5u)))
                    return fail(MoviePssResult::malformed,"PES optional header");
                if (kind) {
                    const auto *p=data+cursor+9;
                    if (unsigned(p[0]>>4)!=kind || !(p[0]&p[2]&p[4]&1))
                        return fail(MoviePssResult::malformed,"PTS marker");
                    if (kind==3 && (p[5]>>4!=1 || !(p[5]&p[7]&p[9]&1)))
                        return fail(MoviePssResult::malformed,"DTS marker");
                }
                if (sid==0xbd) {
                    if (length-payload<4) return fail(MoviePssResult::malformed,"private prefix truncated");
                    if (std::memcmp(data+cursor+payload,"\xff\xa0\0\0",4))
                        return fail(MoviePssResult::unsupported,"private audio prefix");
                    if (!kind) return fail(MoviePssResult::unsupported,"private PTS missing");
                    const uint64_t time=timestamp(data+cursor+9);
                    if (staged.packets && time<staged.last_pts)
                        return fail(MoviePssResult::unsupported,"private PTS discontinuity");
                    if (!staged.packets) staged.first_pts=time;
                    staged.last_pts=time;
                    ++staged.packets;
                    const size_t bytes=length-payload-4;
                    if (ads.size()>max_pcm_bytes || bytes>max_pcm_bytes-ads.size())
                        return fail(MoviePssResult::budget,"audio assembly budget (includes header)");
                    ads.insert(ads.end(),data+cursor+payload+4,data+cursor+length);
                }
            }
            cursor+=length;
        }
        if (!ended || ads.size()<40) return fail(MoviePssResult::malformed,"PSS end/audio header missing");
        if (std::memcmp(ads.data(),"SShd",4) || std::memcmp(ads.data()+32,"SSbd",4))
            return fail(MoviePssResult::malformed,"SShd/SSbd markers");
        if (le32(ads.data()+4)!=24 || le32(ads.data()+8)!=1 ||
            le32(ads.data()+12)!=48000 || le32(ads.data()+16)!=2 ||
            le32(ads.data()+20)!=512 || le32(ads.data()+24)!=UINT32_MAX ||
            le32(ads.data()+28)!=UINT32_MAX)
            return fail(MoviePssResult::unsupported,"SShd codec/rate/channels/interleave/loop profile");
        const uint32_t body=le32(ads.data()+36);
        if (body!=ads.size()-40 || !body || body%1024)
            return fail(MoviePssResult::malformed,"SSbd body length/channel blocks");
        staged.rate=48000; staged.channels=2; staged.block_bytes=512;
        staged.samples.resize(body/2u);
        // Sony ADS codec 1: channel-major blocks -> native frame-major PCM.
        // Format semantics cross-checked with vgmstream sshd.c; no source copied.
        for (size_t block=0; block<body; block+=1024) {
            for (size_t sample=0; sample<256; ++sample) {
                for (size_t channel=0; channel<2; ++channel) {
                    const size_t at=40+block+channel*512+sample*2;
                    const uint16_t raw=uint16_t(ads[at]) | uint16_t(ads[at+1])<<8;
                    staged.samples[block/2+sample*2+channel]=
                        static_cast<int16_t>(raw<32768?int32_t(raw):int32_t(raw)-65536);
                }
            }
        }
        out=std::move(staged);
        return MoviePssResult::ok;
    } catch (const std::bad_alloc &) {
        return fail(MoviePssResult::budget,"audio allocation failed");
    }
}
}

