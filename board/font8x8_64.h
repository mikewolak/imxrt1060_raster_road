/*
 * font8x8_64.h - 64-bit aligned font data for ARM Cortex-M7
 *
 * Generated from: IBM_XT286_V1_8x8.bin
 * Font: 128 chars x 8x8 pixels
 *
 * Each glyph is stored as a uint64_t (8 bytes = 8 rows).
 * Use LDRD instruction to load entire glyph in one 64-bit access.
 * Row 0 is in the LSB, Row 7 is in the MSB.
 */

#ifndef FONT8X8_64_H
#define FONT8X8_64_H

#include <stdint.h>

#define FONT8X8_NUM_CHARS 128

/* 64-bit aligned font data - one uint64_t per glyph */
static const uint64_t font8x8_data[128] __attribute__((aligned(8))) = {
    0x0000000000000000ULL, 0x7e8199bd81a5817eULL, 0x7effe7c3ffdbff7eULL, 0x0010387cfefefe6cULL,  /*   0-3   */
    0x0010387cfe7c3810ULL, 0x7c387cfefe387c38ULL, 0x7c387cfe7c381010ULL, 0x0000183c3c180000ULL,  /*   4-7   */
    0xffffe7c3c3e7ffffULL, 0x003c664242663c00ULL, 0xffc399bdbd99c3ffULL, 0x78cccccc7d0f070fULL,  /*   8-11  */
    0x187e183c6666663cULL, 0xe0f07030303f333fULL, 0xc0e66763637f637fULL, 0x995a3ce7e73c5a99ULL,  /*  12-15  */
    0x0080e0f8fef8e080ULL, 0x00020e3efe3e0e02ULL, 0x183c7e18187e3c18ULL, 0x0066006666666666ULL,  /*  16-19  */
    0x001b1b1b7bdbdb7fULL, 0x78cc386c6c38633eULL, 0x007e7e7e00000000ULL, 0xff183c7e187e3c18ULL,  /*  20-23  */
    0x00181818187e3c18ULL, 0x00183c7e18181818ULL, 0x0000180cfe0c1800ULL, 0x00003060fe603000ULL,  /*  24-27  */
    0x0000fec0c0c00000ULL, 0x00002466ff662400ULL, 0x0000ffff7e3c1800ULL, 0x0000183c7effff00ULL,  /*  28-31  */
    0x0000000000000000ULL, 0x0030003030787830ULL, 0x00000000006c6c6cULL, 0x006c6cfe6cfe6c6cULL,  /*  32-35  ' ' '!' '"' '#' */
    0x0030f80c78c07c30ULL, 0x00c6663018ccc600ULL, 0x0076ccdc76386c38ULL, 0x0000000000c06060ULL,  /*  36-39  '$' '%' '&' ''' */
    0x0018306060603018ULL, 0x0060301818183060ULL, 0x0000663cff3c6600ULL, 0x00003030fc303000ULL,  /*  40-43  '(' ')' '*' '+' */
    0x6030300000000000ULL, 0x00000000fc000000ULL, 0x0030300000000000ULL, 0x0080c06030180c06ULL,  /*  44-47  ',' '-' '.' '/' */
    0x007ce6f6decec67cULL, 0x00fc303030307030ULL, 0x00fccc60380ccc78ULL, 0x0078cc0c380ccc78ULL,  /*  48-51  '0' '1' '2' '3' */
    0x001e0cfecc6c3c1cULL, 0x0078cc0c0cf8c0fcULL, 0x0078ccccf8c06038ULL, 0x00303030180cccfcULL,  /*  52-55  '4' '5' '6' '7' */
    0x0078cccc78cccc78ULL, 0x0070180c7ccccc78ULL, 0x0030300000303000ULL, 0x6030300000303000ULL,  /*  56-59  '8' '9' ':' ';' */
    0x00183060c0603018ULL, 0x0000fc0000fc0000ULL, 0x006030180c183060ULL, 0x00300030180ccc78ULL,  /*  60-63  '<' '=' '>' '?' */
    0x0078c0dededec67cULL, 0x00ccccfccccc7830ULL, 0x00fc66667c6666fcULL, 0x003c66c0c0c0663cULL,  /*  64-67  '@' 'A' 'B' 'C' */
    0x00f86c6666666cf8ULL, 0x00fe6268786862feULL, 0x00f06068786862feULL, 0x003e66cec0c0663cULL,  /*  68-71  'D' 'E' 'F' 'G' */
    0x00ccccccfcccccccULL, 0x0078303030303078ULL, 0x0078cccc0c0c0c1eULL, 0x00e6666c786c66e6ULL,  /*  72-75  'H' 'I' 'J' 'K' */
    0x00fe6662606060f0ULL, 0x00c6c6d6fefeeec6ULL, 0x00c6c6cedef6e6c6ULL, 0x00386cc6c6c66c38ULL,  /*  76-79  'L' 'M' 'N' 'O' */
    0x00f060607c6666fcULL, 0x001c78dccccccc78ULL, 0x00e6666c7c6666fcULL, 0x0078cc1c70e0cc78ULL,  /*  80-83  'P' 'Q' 'R' 'S' */
    0x007830303030b4fcULL, 0x00fcccccccccccccULL, 0x003078ccccccccccULL, 0x00c6eefed6c6c6c6ULL,  /*  84-87  'T' 'U' 'V' 'W' */
    0x00c66c38386cc6c6ULL, 0x0078303078ccccccULL, 0x00fe6632188cc6feULL, 0x0078606060606078ULL,  /*  88-91  'X' 'Y' 'Z' '[' */
    0x0002060c183060c0ULL, 0x0078181818181878ULL, 0x00000000c66c3810ULL, 0xff00000000000000ULL,  /*  92-95  '\' ']' '^' '_' */
    0x0000000000183030ULL, 0x0076cc7c0c780000ULL, 0x00dc66667c6060e0ULL, 0x0078ccc0cc780000ULL,  /*  96-99  '`' 'a' 'b' 'c' */
    0x0076cccc7c0c0c1cULL, 0x0078c0fccc780000ULL, 0x00f06060f0606c38ULL, 0xf80c7ccccc760000ULL,  /* 100-103 'd' 'e' 'f' 'g' */
    0x00e66666766c60e0ULL, 0x0078303030700030ULL, 0x78cccc0c0c0c000cULL, 0x00e66c786c6660e0ULL,  /* 104-107 'h' 'i' 'j' 'k' */
    0x0078303030303070ULL, 0x00c6d6fefecc0000ULL, 0x00ccccccccf80000ULL, 0x0078cccccc780000ULL,  /* 108-111 'l' 'm' 'n' 'o' */
    0xf0607c6666dc0000ULL, 0x1e0c7ccccc760000ULL, 0x00f0606676dc0000ULL, 0x00f80c78c07c0000ULL,  /* 112-115 'p' 'q' 'r' 's' */
    0x00183430307c3010ULL, 0x0076cccccccc0000ULL, 0x003078cccccc0000ULL, 0x006cfefed6c60000ULL,  /* 116-119 't' 'u' 'v' 'w' */
    0x00c66c386cc60000ULL, 0xf80c7ccccccc0000ULL, 0x00fc643098fc0000ULL, 0x001c3030e030301cULL,  /* 120-123 'x' 'y' 'z' '{' */
    0x0018181800181818ULL, 0x00e030301c3030e0ULL, 0x000000000000dc76ULL, 0x00fec6c66c381000ULL  /* 124-127 '|' '}' '~' */
};

/*
 * Load entire glyph with single 64-bit access (ARM Cortex-M7)
 * Returns packed glyph: row0 in bits 0-7, row7 in bits 56-63
 */
static inline uint64_t font8x8_get_glyph(uint8_t ch)
{
    uint64_t glyph;
    const uint64_t *ptr = &font8x8_data[ch];
    __asm__ volatile(
        "ldrd %0, %H0, [%1]"
        : "=r"(glyph)
        : "r"(ptr)
    );
    return glyph;
}

/*
 * Get a single row from packed glyph
 */
static inline uint8_t font8x8_get_row(uint64_t glyph, int row)
{
    return (uint8_t)(glyph >> (row << 3));
}

/*
 * Test if pixel is set (x: 0-7, row from glyph)
 * MSB is leftmost pixel (x=0)
 */
static inline int font8x8_get_pixel(uint64_t glyph, int x, int y)
{
    uint8_t row = font8x8_get_row(glyph, y);
    return (row >> (7 - x)) & 1;
}

#endif /* FONT8X8_64_H */
