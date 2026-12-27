#include "versions/ps2/runtime/expand.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct ExpandState
{
    const uint8_t *source;
    size_t source_size;
    size_t source_pos;
    uint8_t descriptor;
    unsigned descriptor_bits;
    uint8_t *output;
    size_t output_size;
    size_t output_capacity;
    size_t max_output;
    char *error;
    size_t error_size;
} ExpandState;

static int fail(ExpandState *state, const char *message)
{
    if (state->error && state->error_size)
        snprintf(state->error, state->error_size, "%s", message);
    free(state->output);
    state->output = NULL;
    state->output_size = 0;
    return 0;
}

static int ensure_capacity(ExpandState *state, size_t extra)
{
    if (extra > state->max_output - state->output_size)
        return fail(state, "Expand output exceeds configured limit");
    if (extra <= state->output_capacity - state->output_size)
        return 1;
    size_t required = state->output_size + extra;
    size_t capacity = state->output_capacity ? state->output_capacity : 65536u;
    while (capacity < required)
    {
        if (capacity > state->max_output / 2u)
        {
            capacity = state->max_output;
            break;
        }
        capacity *= 2u;
    }
    uint8_t *grown = (uint8_t *)realloc(state->output, capacity);
    if (!grown)
        return fail(state, "Expand output allocation failed");
    state->output = grown;
    state->output_capacity = capacity;
    return 1;
}

static int read_byte(ExpandState *state, uint8_t *value)
{
    if (state->source_pos >= state->source_size)
        return fail(state, "Expand input ended while reading a byte");
    *value = state->source[state->source_pos++];
    return 1;
}

static int get_bit(ExpandState *state, unsigned *value)
{
    if (!state->descriptor_bits)
        return fail(state, "Expand descriptor state is invalid");
    --state->descriptor_bits;
    if (!state->descriptor_bits)
    {
        uint8_t next;
        if (!read_byte(state, &next))
            return 0;
        state->descriptor = next;
        state->descriptor_bits = 8;
    }
    *value = state->descriptor & 1u;
    state->descriptor >>= 1;
    return 1;
}

static int copy_back(ExpandState *state, int offset, size_t length)
{
    /* The matching C implementation uses do/while and therefore copies one
     * more byte than the encoded length value. */
    if (offset >= 0 || (size_t)(-offset) > state->output_size || length == SIZE_MAX)
        return fail(state, "Expand back-reference is outside produced data");
    const size_t count = length + 1u;
    if (!ensure_capacity(state, count))
        return 0;
    for (size_t i = 0; i < count; ++i)
    {
        const uint8_t value = state->output[state->output_size + offset];
        state->output[state->output_size++] = value;
    }
    return 1;
}

int recvx_expand(const uint8_t *source, size_t source_size, size_t max_output,
                 uint8_t **output, size_t *output_size, size_t *consumed,
                 char *error, size_t error_size)
{
    if (output)
        *output = NULL;
    if (output_size)
        *output_size = 0;
    if (consumed)
        *consumed = 0;
    if (error && error_size)
        *error = 0;
    if (!source || !source_size || !max_output || !output || !output_size || !consumed)
    {
        if (error && error_size)
            snprintf(error, error_size, "%s", "Invalid Expand arguments");
        return 0;
    }

    ExpandState state = {source, source_size, 0, 0, 0, NULL, 0, 0, max_output, error,
                         error_size};
    if (!read_byte(&state, &state.descriptor))
        return 0;
    /* The original C reference deliberately starts with one extra descriptor
     * bit; this is required for the supplied room data. */
    state.descriptor_bits = 9;

    for (;;)
    {
        unsigned bit;
        if (!get_bit(&state, &bit))
            return 0;
        if (bit)
        {
            uint8_t literal;
            if (!read_byte(&state, &literal) || !ensure_capacity(&state, 1))
                return 0;
            state.output[state.output_size++] = literal;
            continue;
        }

        if (!get_bit(&state, &bit))
            return 0;
        size_t length;
        int offset;
        if (!bit)
        {
            unsigned part;
            length = 0;
            if (!get_bit(&state, &part))
                return 0;
            if (part)
                length += 2;
            if (!get_bit(&state, &part))
                return 0;
            if (part)
                ++length;
            ++length;
            uint8_t encoded;
            if (!read_byte(&state, &encoded))
                return 0;
            offset = -0x100 + encoded;
        }
        else
        {
            uint8_t low, high;
            if (!read_byte(&state, &low) || !read_byte(&state, &high))
                return 0;
            const unsigned whole = (unsigned)low | ((unsigned)high << 8);
            if (!whole)
            {
                *output = state.output;
                *output_size = state.output_size;
                *consumed = state.source_pos;
                return 1;
            }
            offset = -0x2000 + (int)(whole >> 3);
            length = whole & 7u;
            if (length)
                ++length;
            else
            {
                uint8_t encoded;
                if (!read_byte(&state, &encoded))
                    return 0;
                length = encoded;
            }
        }
        if (!copy_back(&state, offset, length))
            return 0;
    }
}

void recvx_expand_free(uint8_t *output)
{
    free(output);
}
