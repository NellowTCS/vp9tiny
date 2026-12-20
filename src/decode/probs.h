#ifndef VP9TINY_PROBS_H
#define VP9TINY_PROBS_H

#include "internal/types.h"

/* Read the compressed header; updates h->refmode and returns the tx mode. */
int read_compressed(Bool *b, vp9_header *h, Probs *p);
void init_probs(Probs *p);

#endif
