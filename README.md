# vp9tiny

vp9tiny is a small C implementation for parsing and decoding VP9.

## Build

The default build needs CMake 3.16 or newer and a C compiler:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The `vp9tiny` executable prints frame headers and parsing statistics:

```sh
./build/vp9tiny clips/tiny.ivf
```

### Optional lean decoder

The lean host decoder uses DSP sources from a separate libvpx checkout:

```sh
cmake -S . -B build \
  -DVP9TINY_BUILD_LEAN=ON \
  -DVPX_SRC=/path/to/libvpx \
  -DVPX_BUILD=/path/to/libvpx-build
cmake --build build
```

`VPX_BUILD` must contain the generated libvpx configuration headers.

### Optional Cortex-M0 firmware

Firmware builds require `arm-none-eabi-gcc` and an IVF input clip:

```sh
cmake -S . -B build-fw \
  -DVP9TINY_BUILD_FIRMWARE=ON \
  -DVP9TINY_FIRMWARE_CLIP=/path/to/clip.ivf
cmake --build build-fw --target firmware
```

The lean firmware target additionally requires `VPX_SRC` and `VPX_BUILD` and is
enabled with `-DVP9TINY_BUILD_LEAN_FIRMWARE=ON`.

## Third-party notices

Some loop-filter code and generated tables are derived from WebM Project
libvpx. See [the reference-code notices](src/ref/README.md) for the affected
files and applicable license terms.
