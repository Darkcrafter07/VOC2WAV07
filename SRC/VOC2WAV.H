//==============================================================================
// VOC2WAV.H
// VOC2WAV Utility by Darkcrafter07
// License: MIT. I do NOT take any responsibility for any potential damage.
//
// Features:
// - Streaming zero-RAM-bloat converter (16KB I/O window, works on 4MB DOS PCs)
// - Input formats: Creative .VOC ...
//              ... (8/16-bit Mono/Stereo, multi-block, loops 0x06/0x07, 0x09),
//   RIFF PCM .WAV (8/16-bit Mono/Stereo) ...
//                 ... and Intel/DVI IMA ADPCM .WAV (2/3/4/5-bit Mono/Stereo)
// - Output modes:
//     -outadpcmwav [2..5] : DVI/IMA ADPCM .WAV (default 4-bit)
//     -outpcmvoc          : Creative .VOC (8-bit Mono/Stereo PCM)
//     -outpcmwav          : Standard RIFF .WAV (8-bit Mono/Stereo PCM)
// - DSP & Channel tools:
//     -invertsound        : Invert final output phase
//     -conv2stereo <0..8> : Convert Mono/Stereo to Stereo with L/R bal presets
//     -conv2mono <0..8>   : Mix Stereo to Mono with L/R balance presets
//     -conv2monoinv <0|1> : Invert Left (0) or Right (1) ch. before mono mix
// - Overwrite prompt [Y/N/A] with -replace batch override
// - Exact byte-size slicing (-slice <bytes>) with -dos83 / -lfn naming
// - Batch folder mode:
//          ... (-convallfiles, -convtofolder) & Auto-merge (-merge, -mergename)
//==============================================================================

#ifndef VOC2WAV_H
#define VOC2WAV_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#ifdef __WATCOMC__
#include <io.h>
#include <direct.h>
#include <dos.h>
#define _stricmp  stricmp
#define _strnicmp strnicmp
#define _strdup   strdup
#elif defined(_WIN32)
#include <io.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#define _stricmp  strcasecmp
#define _strnicmp strncasecmp
#define _strdup   strdup
#endif

//------------------------------------------------------------------------------
// Buffer Sizes and Protocol Limits
//------------------------------------------------------------------------------
#define README_FILENAME    "V2WREAD.TXT"
#define REPORT_FILENAME    "V2WRPT.TXT"
#define DEFAULT_CONV_DIR   "V2WCONV"
#define PATH_BUF_SIZE      512
#define SUFFIX_BUF_SIZE    32
#define IO_STREAM_BUFSZ    16384
#define MAX_ADPCM_BLK_SZ   2048
#define WAV_ADPCM_HDR_SZ   60
#define WAV_PCM_HDR_SZ     44
#define VOC_HDR_SZ         32
#define VOC_STEREO_HDR_SZ  42
#define MIN_SLICE_BYTES    128
#define MAX_MERGE_FILES    512

// Output format modes
#define OUT_FMT_AUTO       0
#define OUT_FMT_VOC        1   // -outpcmvoc
#define OUT_FMT_PCMWAV     2   // -outpcmwav
#define OUT_FMT_ADPCM      3   // -outadpcmwav [2..5]

// Channel conversion modes
#define CH_MODE_KEEP       0   // Keep source channel count (1->1, 2->2)
#define CH_MODE_TO_MONO    1   // -conv2mono <0..8>
#define CH_MODE_TO_STEREO  2   // -conv2stereo <0..8>

//------------------------------------------------------------------------------
// DSP & Channel Processing Options
//------------------------------------------------------------------------------
typedef struct
{
    int ch_mode;           // CH_MODE_KEEP, CH_MODE_TO_MONO, CH_MODE_TO_STEREO
    int balance_preset;    // 0..8 (0=100/100, 1..4=attenuate L, 5..8=attenuate R)
    int mono_inv_ch;       // -1=none, 0=invert Left before mono mix, 1=invert Right
    int invert_final;      // 1=invert final output phase (-invertsound)
} v2w_dsp_opts_t;

//------------------------------------------------------------------------------
// Streaming Input Reader (supports Mono/Stereo VOC, PCM WAV, and DVI ADPCM WAV)
//------------------------------------------------------------------------------
typedef struct
{
    FILE *fp;
    char cur_path[PATH_BUF_SIZE];
    long file_len;
    long file_pos;
    unsigned char io_buf[IO_STREAM_BUFSZ];
    int  buf_pos;
    int  buf_len;

    int  in_kind;          // 1 = VOC, 2 = PCM WAV, 3 = DVI ADPCM WAV
    long sample_rate;
    int  src_bits;
    int  src_channels;     // 1 = Mono, 2 = Stereo
    long data_rem;         // Remaining compressed/PCM bytes in current chunk/block

    // VOC multi-block & loop state
    long voc_loop_pos;
    int  voc_loop_cnt;
    int  voc_silence;

    // DVI ADPCM decoder state (up to 2 channels, full-block buffered)
    int           adpcm_block_align;
    int           adpcm_bits;
    int           adpcm_samples_per_blk;
    int           adpcm_blk_samples_rem;
    unsigned char adpcm_blk[MAX_ADPCM_BLK_SZ];
    int           adpcm_predictor[2];
    int           adpcm_step_index[2];
    unsigned long adpcm_bit_buf[2];
    int           adpcm_bit_cnt[2];
    int           adpcm_ch_byte[2];
    unsigned long adpcm_fact_samples;   // Exact sample count from 'fact' chunk (0 if absent)
    unsigned long adpcm_frames_decoded; // Total stereo/mono frames decoded so far
    int           eof;
} audio_src_stream_t;

//------------------------------------------------------------------------------
// Streaming Output Writer (supports Mono/Stereo & exact byte-size slicing)
//------------------------------------------------------------------------------
typedef struct
{
    char base_path[PATH_BUF_SIZE];
    int  out_fmt;          // OUT_FMT_VOC, OUT_FMT_PCMWAV, OUT_FMT_ADPCM
    int  out_channels;     // 1 = Mono, 2 = Stereo
    int  adpcm_bits;       // 2, 3, 4, or 5
    long sample_rate;
    unsigned long slice_max_bytes;
    int  dos83_mode;
    int  replace_all;
    v2w_dsp_opts_t dsp;

    FILE *fp;
    char cur_path[PATH_BUF_SIZE];
    unsigned int slice_idx;
    unsigned long cur_file_bytes;
    unsigned long total_frames_written;

    // Output write buffer
    unsigned char out_buf[IO_STREAM_BUFSZ];
    int  out_buf_pos;

    // ADPCM encoder block state (up to 2 channels)
    int  block_align;
    unsigned char adpcm_blk[MAX_ADPCM_BLK_SZ];
    int  blk_byte_pos;
    int  blk_need_hdr;
    int  enc_predictor[2];
    int  enc_step_index[2];
    unsigned long enc_bit_buf[2];
    int  enc_bit_cnt[2];
    int  enc_ch_byte[2];
    unsigned long total_blocks_written;
} audio_dst_stream_t;

//------------------------------------------------------------------------------
// Public API
//------------------------------------------------------------------------------
int v2w_convert_single(const char *in_path, const char *out_path, int out_fmt,
                   int adpcm_bits, unsigned long slice_max_bytes,
                   int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all);

int v2w_merge_list(const char **file_list, int file_count, const char *out_path,
                   int out_fmt, int adpcm_bits, unsigned long slice_max_bytes,
                   int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all);

int v2w_merge_directory(const char *root_prefix, const char *out_path,
                   int out_fmt, int adpcm_bits, unsigned long slice_max_bytes,
                   int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all);

int v2w_convert_all_files(const char *out_dir, int out_fmt, int adpcm_bits,
                   unsigned long slice_max_bytes, int dos83_mode,
                   const v2w_dsp_opts_t *dsp, int *replace_all);

#endif // VOC2WAV_H


