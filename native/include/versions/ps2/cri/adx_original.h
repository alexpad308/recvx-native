#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
    void ADX_GetCoefficient(int32_t cutoff, int32_t rate, int16_t *k0, int16_t *k1);
    int32_t ADX_DecodeSteFloatAsSte(int8_t *input, int32_t blocks, int16_t *left,
                                    int16_t *left_delay, int16_t *right, int16_t *right_delay,
                                    int16_t k0, int16_t k1);
#ifdef __cplusplus
}
#endif
