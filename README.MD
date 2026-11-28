# VOC2WAV07
by Darkcrafter07, darkcrafter774@gmail.com
https://github.com

A cross-platform, modular ANSI C command-line utility (`VOC2WAV.C`) for bidirectional conversion, DSP processing, exact byte-size slicing, and seamless merging between Creative Voice (`.voc`), Standard PCM Wave (`.wav`), and Intel/DVI IMA ADPCM Wave (`.wav`) audio files.

Built with zero external dependencies and compatible with **MS-DOS 7.10 (16-bit Real Mode)**, **Windows XP (32-bit)** up to modern Windows, Linux, and macOS.

1) For DOS:
a. Run Windows 95 or MS-DOS 7.10;
b. Install Open Watcom / Watcom C/C++ 11.0;
c. Run Windows/Norton/Volkov Commander;
d. Navigate to `src` folder;
e. Run `make.bat` or execute `wmake` command;
f. The `.exe` will appear in `src` folder.

2) For modern OS like Windows XP+, Mac OS, Linux etc...
a) Get CMake v3.10+ if you don't want DOS, pick the folder you put the files in "Where is the source code" field;
b) Copy paste that folder path in "Where to build the binaries", add `/Build` after;
c) Press "Configure". Build directory does not exist, create? - YES;
d) Select MSVC 2015 or 2017 as a generator, optional platform -> `Win32`, optional toolset `v140_xp`;
e) Press "Generate";
f) Navigate to `/Build/`;
h) Find `voc2wav.sln`, open it with your MSVC 2015/2017/2022/2026 etc...;
i) You may build a "Debug" version, or "Release" to make it run fast;
j) In Solution Explorer tab find `VOC2WAV` project, click right mouse button, press "Compile";
k) The `.exe` will appear in `/Build/Debug/` or `/Build/Release/`.

## Features

* **Bidirectional Audio Conversion:** Automatically detects input format (`Creative Voice File` for `.voc`, `RIFF/WAVE` PCM or IMA ADPCM for `.wav`) and converts in either direction.
* **2-, 3-, 4-, and 5-Bit Intel/DVI IMA ADPCM Codec:** Full mono and stereo encoding and decoding compatible with Cool Edit / Adobe Audition `DVI.FLT` (`0x0011`), including continuous bit-stream packing across 32-bit DWORD boundaries and exact `wSamplesPerBlock` calculation.
* **Legacy Creative Voice (`.voc`) Support:** Reads and writes both classic 8-bit Mono (`v1.10`, Block Type `0x01`) and 8-bit Stereo (`v1.20`, Block Type `0x09`) `.voc` files, handling silence blocks (`0x03`), repeat loops (`0x06`/`0x07`), and extended rate headers (`0x08`).
* **Built-in Streaming DSP Engine:** Supports stereo-to-mono downmixing (including inverted-channel cancellation), mono-to-stereo upmixing, sample rate resampling, DC-offset removal, volume gain/attenuation, and peak normalization with zero large RAM buffers.
* **Exact Byte-Size Slicing (`-slice <bytes>`):** Splits `.voc` or `.wav` files into valid, self-contained chunks (`_01`, `_02`, ...) strictly under the specified byte limit, automatically aligning ADPCM block boundaries and updating `RIFF`, `fact`, `data`, or `.voc` block headers.
* **Seamless File Merging (`-merge` & `-mergename`):** Concatenates multiple `.voc` or `.wav` files back into a single continuous audio file, converting mismatched sample rates or formats on the fly.
* **DOS 8.3 Filename & Batch Mode Support:** Includes automatic DOS `8.3` filename truncation (`-83`), conversion reports (`V2WRPT.TXT`), and interactive scrollable help (`V2WREAD.TXT`).

## Usage

Open Command Prompt (`cmd`), DOS shell, or terminal in the folder containing `voc2wav` and your audio files.

### 1. Convert VOC <-> WAV (PCM & IMA ADPCM)

Convert `.voc` to 8-bit PCM `.wav`:
```cmd
voc2wav sound.voc sound.wav
```

Convert `.wav` back to `.voc`:
```cmd
voc2wav sound.wav sound.voc
```

Convert `.voc` or PCM `.wav` to 4-bit Intel/DVI IMA ADPCM `.wav`:
```cmd
voc2wav sound.wav sound_adpcm.wav -adpcm
```

Convert to 2-bit, 3-bit, or 5-bit IMA ADPCM `.wav` (Cool Edit / Adobe Audition format):
```cmd
voc2wav sound.wav sound_5bit.wav -adpcm:5
voc2wav sound.wav sound_3bit.wav -adpcm:3
```

### 2. Slice Files by Exact Byte Size (`-slice`)

Split an audio file into chunks no larger than `65536` bytes each (`sound_01.wav`, `sound_02.wav`, ...):
```cmd
voc2wav sound.voc sound.wav -slice 65536
```

Split a `.wav` into 4-bit ADPCM `.wav` chunks under `32768` bytes each:
```cmd
voc2wav sound.wav chunk.wav -adpcm:4 -slice 32768
```

### 3. Merge Multiple Files (`-merge` & `-mergename`)

Auto-detect and merge all sliced groups (`*_01.voc`, `*_01.wav`) in the current directory:
```cmd
voc2wav -merge
```

Auto-merge only files matching a specific root prefix (e.g., `mysnd_01.voc`, `mysnd_02.voc`, ... into `mysnd_merged.voc`):
```cmd
voc2wav -merge mysnd
```

Merge an explicit list of files in exact order (space-separated):
```cmd
voc2wav -mergename intro.wav loop.wav outro.wav full.wav
```

> **WARNING:** When converting or merging with `-replaceall` (or overwriting existing outputs), `voc2wav` will overwrite existing files without prompting!

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.
