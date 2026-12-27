#include "versions/ps2/audio/sound_interpolation.h"
#include <array>
#include <cmath>

namespace recvx {
namespace {
using Table=std::array<std::array<int16_t,4>,256>;
const Table &coefficients()
{
    // Reconstructed windowed-sinc model: Near, nocash and Ryphecha are
    // credited by PCSX2's interpolate_table.h. Normalization and rounding
    // are checked against all1024 entries of the pinned reference by test.
    static const Table table=[] {
        constexpr double pi=3.141592653589793238462643383279502884;
        std::array<double,512> kernel{};
        double sum=0;
        for(unsigned i=0;i<512;++i) {
            const double x=static_cast<double>(511-i)+0.5;
            kernel[i]=std::sin(pi*x/500.0)*
                (0.42+0.5*std::cos(2*pi*x/1023.0)+0.08*std::cos(4*pi*x/1023.0))/x;
            sum+=kernel[i];
        }
        for(auto &v:kernel) v*=32640.0*128.0/sum;
        Table values{};
        for(unsigned phase=0;phase<256;++phase) {
            const unsigned index[4]={255-phase,511-phase,256+phase,phase};
            double total=0;
            for(auto i:index) total+=kernel[i];
            const double correction=(total-32640.0)/4;
            for(unsigned tap=0;tap<4;++tap)
                values[phase][tap]=static_cast<int16_t>(std::round(kernel[index[tap]]-correction));
        }
        return values;
    }();
    return table;
}
}

bool sound_gaussian(const int16_t samples[4], unsigned fraction, int32_t &output)
{
    if(!samples || fraction>4095) return false;
    int32_t sum=0;
    for(unsigned tap=0;tap<4;++tap) {
        const int32_t product=static_cast<int32_t>(samples[tap])*coefficients()[fraction>>4][tap];
        // Per-tap arithmetic shift, BEFORE summation; negative values floor.
        sum+=product>=0 ? product/32768 : -((-product+32767)/32768);
    }
    output=sum;
    return true;
}
}
