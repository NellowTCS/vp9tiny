# Third-party code

The following code and data are copied or adapted from the WebM Project's
[libvpx](https://chromium.googlesource.com/webm/libvpx) VP9 implementation:

- `lf_nohbd.c` and `lf_strip.c` contain copied loop-filter code.
- `../lf.c` adapts the VP9 loop filter.
- `../tables.h` contains tables generated from libvpx's VP9 entropy, mode,
  scan, and quantization sources by `../../tools/gen_tables.py`.

These portions are covered by the BSD-style terms in
[LICENSE-WebM](LICENSE-WebM) and the patent grant in [PATENTS](PATENTS).
Upstream copyright notices are retained in the imported source files.
