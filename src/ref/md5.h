
#include <stdint.h>
#include <string.h>
typedef struct
{
    uint32_t a, b, c, d;
    uint64_t n;
    uint8_t buf[64];
} MD5_CTX;
static const uint32_t K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                          5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                          4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                          6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
static void md5_block(MD5_CTX *c, const uint8_t *p)
{
    uint32_t M[16];
    for (int i = 0; i < 16; i++)
        M[i] = p[4 * i] | p[4 * i + 1] << 8 | p[4 * i + 2] << 16 | (uint32_t)p[4 * i + 3] << 24;
    uint32_t A = c->a, B = c->b, C = c->c, D = c->d;
    for (int i = 0; i < 64; i++)
    {
        uint32_t F;
        int g;
        if (i < 16)
        {
            F = (B & C) | (~B & D);
            g = i;
        }
        else if (i < 32)
        {
            F = (D & B) | (~D & C);
            g = (5 * i + 1) & 15;
        }
        else if (i < 48)
        {
            F = B ^ C ^ D;
            g = (3 * i + 5) & 15;
        }
        else
        {
            F = C ^ (B | ~D);
            g = (7 * i) & 15;
        }
        F = F + A + K[i] + M[g];
        A = D;
        D = C;
        C = B;
        B = B + ((F << S[i]) | (F >> (32 - S[i])));
    }
    c->a += A;
    c->b += B;
    c->c += C;
    c->d += D;
}
static void MD5_Init(MD5_CTX *c)
{
    c->a = 0x67452301;
    c->b = 0xefcdab89;
    c->c = 0x98badcfe;
    c->d = 0x10325476;
    c->n = 0;
}
static void MD5_Update(MD5_CTX *c, const void *v, size_t len)
{
    const uint8_t *p = v;
    while (len--)
    {
        c->buf[c->n & 63] = *p++;
        c->n++;
        if ((c->n & 63) == 0)
            md5_block(c, c->buf);
    }
}
static void MD5_Final(unsigned char *out, MD5_CTX *c)
{
    uint64_t bits = c->n * 8;
    uint8_t pad = 0x80;
    MD5_Update(c, &pad, 1);
    pad = 0;
    while ((c->n & 63) != 56)
        MD5_Update(c, &pad, 1);
    uint8_t l[8];
    for (int i = 0; i < 8; i++)
        l[i] = (uint8_t)(bits >> (8 * i));
    MD5_Update(c, l, 8);
    uint32_t v[4] = {c->a, c->b, c->c, c->d};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            out[4 * i + j] = (uint8_t)(v[i] >> (8 * j));
}
