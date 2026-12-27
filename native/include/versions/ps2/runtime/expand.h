#ifndef RECVX_EXPAND_H
#define RECVX_EXPAND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Host implementation of the PS2 room Expand stream. The output is newly
 * allocated and must be released with recvx_expand_free. Bounds and the
 * terminator are checked explicitly; this is a required parser, not a
 * fallback/no-op service. */
int recvx_expand(const uint8_t *source, size_t source_size, size_t max_output,
                 uint8_t **output, size_t *output_size, size_t *consumed,
                 char *error, size_t error_size);
void recvx_expand_free(uint8_t *output);

#ifdef __cplusplus
}
#endif

#endif
