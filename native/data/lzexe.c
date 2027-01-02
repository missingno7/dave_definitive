#include "internal.h"

/* LZEXE mixes 16-bit groups of control bits with the bytes they describe.
 * Input past the end reads as zero. The caller checks the finished image. */
struct reader {
    const uint8_t *at, *end;
    unsigned bits, left;
};

static unsigned next_byte(struct reader *in)
{
    return in->at < in->end ? *in->at++ : 0;
}

static void load_bits(struct reader *in)
{
    in->bits = next_byte(in);
    in->bits |= next_byte(in) << 8;
    in->left = 16;
}

static unsigned next_bit(struct reader *in)
{
    const unsigned bit = in->bits & 1;
    in->bits >>= 1;
    if (--in->left == 0)
        load_bits(in);
    return bit;
}

int data_unpack(const uint8_t *packed, size_t size, uint8_t *image)
{
    if (size < 32)
        return 0;
    /* The unpacking code starts with its own table. Word 4 is the length of
     * the packed data in front of it, in paragraphs. */
    const size_t stub = 16u * ((size_t)data_u16(packed + 8) + data_u16(packed + 22));
    if (stub > size || size - stub < 10)
        return 0;
    const size_t back = 16u * (size_t)data_u16(packed + stub + 8);
    if (back > stub)
        return 0;

    struct reader in = {packed + stub - back, packed + size, 0, 0};
    load_bits(&in);
    size_t length = 0;
    while (length < IMAGE_BYTES) {
        if (next_bit(&in)) {
            image[length++] = (uint8_t)next_byte(&in);
            continue;
        }
        size_t distance, count;
        if (!next_bit(&in)) {
            count = 2 + 2 * next_bit(&in);
            count += next_bit(&in);
            distance = 256 - next_byte(&in);
        } else {
            const unsigned low = next_byte(&in), high = next_byte(&in);
            distance = 0x2000 - (low | (high & 0xF8) << 5);
            count = (high & 7) + 2;
            if (count == 2) {
                const unsigned extra = next_byte(&in);
                if (extra == 0)
                    break;
                if (extra == 1)
                    continue;
                count = extra + 1;
            }
        }
        if (distance > length || count > IMAGE_BYTES - length)
            return 0;
        for (; count; --count, ++length)
            image[length] = image[length - distance];
    }
    return length == IMAGE_BYTES;
}
