#ifndef VP9TINY_DECODE_TABLES_H
#define VP9TINY_DECODE_TABLES_H

#include <stdint.h>

/* block tables */
static const uint8_t W4[13] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16};
static const uint8_t H4[13] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16};
static const uint8_t MAXTX[13] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
static const uint8_t PCTX[13][2] = {{15, 15},
                                    {15, 14},
                                    {14, 15},
                                    {14, 14},
                                    {14, 12},
                                    {12, 14},
                                    {12, 12},
                                    {12, 8},
                                    {8, 12},
                                    {8, 8},
                                    {8, 0},
                                    {0, 8},
                                    {0, 0}};
static const uint8_t SUBSZ[4][4] = {{3, 6, 9, 12}, {2, 5, 8, 11}, {1, 4, 7, 10}, {0, 3, 6, 9}};
static const uint8_t MODE2TX[10] = {0, 1, 2, 0, 3, 1, 2, 2, 1, 3};
static const uint8_t TXMODE_MAX[5] = {0, 1, 2, 3, 3};
static const int8_t INTRA_TREE[18] = {
    0, 2, -9, 4, -1, 6, 8, 12, -2, 10, -4, -5, -3, 14, -8, 16, -6, -7};
static const int8_t SEG_TREE[14] = {2, 4, 6, 8, 10, 12, 0, -1, -2, -3, -4, -5, -6, -7};

#endif
