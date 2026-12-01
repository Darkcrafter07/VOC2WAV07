//==============================================================================
// VOC2WAV.C
// VOC2WAV Utility by Darkcrafter07
// License: MIT. I do NOT take any responsibility for any potential damage.
//==============================================================================
#include "VOC2WAV.H"

//==============================================================================
// 1. Intel/DVI IMA ADPCM Lookup Tables & 2/3/4/5-Bit Codec
//==============================================================================
static const int stepSizADPCMTabDVI[89] =
{
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 599, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static const int idxAdjADPCMTabDVI2b[2]  = { -1, 2 };
static const int idxAdjADPCMTabDVI3b[4]  = { -1, -1, 1, 2 };
static const int idxAdjADPCMTabDVI4b[8]  = { -1, -1, -1, -1, 2, 4, 6, 8 };
static const int idxAdjADPCMTabDVI5b[16] = { -1, -1, -1, -1, -1, -1, -1, -1,
                                              1,  2,  4,  6,  8, 10, 13, 16 };

static short Decode_ADPCM_DVI_smp(int code, int bits, int *predictor, int *step_index)
{
    int i, step, vpdiff, sign_mask, mag_mask, sign, magnitude;

    sign_mask = 1 << (bits - 1);
    mag_mask  = sign_mask - 1;
    step      = stepSizADPCMTabDVI[*step_index];
    sign      = code & sign_mask;
    magnitude = code & mag_mask;

    vpdiff = 0;
    for (i = bits - 2; i >= 0; i--)
    {
        if (magnitude & (1 << i))
        {
            vpdiff += (step >> ((bits - 2) - i));
        }
    }
    vpdiff += (step >> (bits - 1));

    if (sign)
    {
        *predictor -= vpdiff;
        if (*predictor < -32768) *predictor = -32768;
    }
    else
    {
        *predictor += vpdiff;
        if (*predictor > 32767) *predictor = 32767;
    }

    if (bits == 2)      *step_index += idxAdjADPCMTabDVI2b[magnitude & 1];
    else if (bits == 3) *step_index += idxAdjADPCMTabDVI3b[magnitude & 3];
    else if (bits == 4) *step_index += idxAdjADPCMTabDVI4b[magnitude & 7];
    else                *step_index += idxAdjADPCMTabDVI5b[magnitude & 15];

    if (*step_index < 0)  *step_index = 0;
    if (*step_index > 88) *step_index = 88;

    return (short)(*predictor);
}

static int Encode_ADPCM_DVI_smp(int sample16, int bits, int *predictor, int *step_index)
{
    int diff, sign, code, step, vpdiff, i, sign_mask;

    diff = sample16 - *predictor;
    sign_mask = 1 << (bits - 1);

    if (diff < 0)
    {
        sign = sign_mask;
        diff = -diff;
    }
    else
    {
        sign = 0;
    }

    step   = stepSizADPCMTabDVI[*step_index];
    code   = 0;
    vpdiff = step >> (bits - 1);

    for (i = bits - 2; i >= 0; i--)
    {
        if (diff >= step)
        {
            code |= (1 << i);
            diff -= step;
            vpdiff += step;
        }
        step >>= 1;
    }

    if (sign)
    {
        *predictor -= vpdiff;
        if (*predictor < -32768) *predictor = -32768;
    }
    else
    {
        *predictor += vpdiff;
        if (*predictor > 32767) *predictor = 32767;
    }

    if (bits == 2)      *step_index += idxAdjADPCMTabDVI2b[code & 1];
    else if (bits == 3) *step_index += idxAdjADPCMTabDVI3b[code & 3];
    else if (bits == 4) *step_index += idxAdjADPCMTabDVI4b[code & 7];
    else                *step_index += idxAdjADPCMTabDVI5b[code & 15];

    if (*step_index < 0)  *step_index = 0;
    if (*step_index > 88) *step_index = 88;

    return (code | sign);
}

//==============================================================================
// 2. Path Helpers & Overwrite Confirmation Prompt
//==============================================================================
static FILE *g_rpt_fp = NULL;

static void rpt_open(void)
{
    if (!g_rpt_fp)
    {
        g_rpt_fp = fopen(REPORT_FILENAME, "wt");
        if (g_rpt_fp)
        {
            fprintf(g_rpt_fp, "=== VOC2WAV OPERATION REPORT ===\n\n");
        }
    }
}

static void rpt_close(void)
{
    if (g_rpt_fp)
    {
        fclose(g_rpt_fp);
        g_rpt_fp = NULL;
        printf("Report saved -> %s\n", REPORT_FILENAME);
    }
}

static void build_out_path(const char *in_path, const char *new_ext, char *out_buf, size_t buf_sz)
{
    const char *dot = strrchr(in_path, '.');
    const char *slash1 = strrchr(in_path, '\\');
    const char *slash2 = strrchr(in_path, '/');
    const char *last_slash = (slash1 > slash2) ? slash1 : slash2;
    size_t base_len;

    if (dot && (!last_slash || dot > last_slash))
        base_len = (size_t)(dot - in_path);
    else
        base_len = strlen(in_path);

    if (base_len + strlen(new_ext) + 1 > buf_sz)
        base_len = buf_sz - strlen(new_ext) - 1;

    memcpy(out_buf, in_path, base_len);
    strcpy(out_buf + base_len, new_ext);
}

// Inserts 0-based slice suffix:
// - LFN mode   : "bigtrack.wav" -> "bigtrack_00.wav", "bigtrack_01.wav"
// - DOS83 mode : "bigtrack.wav" -> "BIGTRA00.WAV", "BIGTRA01.WAV" (strict 8.3, no '_')
static void build_slice_path_0based(const char *base_out_path, unsigned int slice_idx,
                                    int dos83_mode, char *slice_buf, size_t buf_sz)
{
    char suffix[SUFFIX_BUF_SIZE];
    const char *ext = "";
    const char *dot = strrchr(base_out_path, '.');
    const char *slash1 = strrchr(base_out_path, '\\');
    const char *slash2 = strrchr(base_out_path, '/');
    const char *last_slash = (slash1 > slash2) ? slash1 : slash2;
    const char *name_start = last_slash ? (last_slash + 1) : base_out_path;
    size_t name_len, max_base;
    size_t dir_len = (size_t)(name_start - base_out_path);

    if (dot && dot > name_start)
    {
        name_len = (size_t)(dot - name_start);
        ext = dot;
    }
    else
    {
        name_len = strlen(name_start);
    }

    if (dos83_mode)
    {
        if (slice_idx < 100U)
        {
            sprintf(suffix, "%02u", slice_idx);
            max_base = 6;
        }
        else
        {
            sprintf(suffix, "%03u", slice_idx);
            max_base = 5;
        }
        if (name_len > max_base) name_len = max_base;
    }
    else
    {
        sprintf(suffix, "_%02u", slice_idx);
    }

    if (dir_len + name_len + strlen(suffix) + strlen(ext) + 1 > buf_sz)
    {
        if (buf_sz > dir_len + strlen(suffix) + strlen(ext) + 1)
            name_len = buf_sz - dir_len - strlen(suffix) - strlen(ext) - 1;
        else
            name_len = 0;
    }

    memcpy(slice_buf, base_out_path, dir_len);
    memcpy(slice_buf + dir_len, name_start, name_len);
    strcpy(slice_buf + dir_len + name_len, suffix);
    strcat(slice_buf + dir_len + name_len, ext);

    if (dos83_mode)
    {
        size_t k;
        for (k = dir_len; slice_buf[k] != '\0'; k++)
        {
            if (slice_buf[k] >= 'a' && slice_buf[k] <= 'z')
                slice_buf[k] = (char)(slice_buf[k] - 'a' + 'A');
        }
    }
}

static int file_exists_on_disk(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
    {
        fclose(f);
        return 1;
    }
    return 0;
}

static int confirm_overwrite_file(const char *path, int *replace_all)
{
    int ch, c;
    if (replace_all && *replace_all) return 1;
    if (!file_exists_on_disk(path)) return 1;

    printf("Output file '%s' already exists. Overwrite? [Y]es / [N]o / [A]ll: ", path);
    fflush(stdout);

    ch = getchar();
    while (ch != '\n' && ch != EOF)
    {
        c = getchar();
        if (c == '\n' || c == EOF) break;
    }

    if (ch == 'a' || ch == 'A')
    {
        if (replace_all) *replace_all = 1;
        return 1;
    }
    if (ch == 'y' || ch == 'Y')
    {
        return 1;
    }
    printf("Skipped '%s'.\n", path);
    return 0;
}

//==============================================================================
// 3. Streaming Input Reader (Mono/Stereo VOC, PCM WAV, and DVI ADPCM WAV)
//==============================================================================
static int src_read_byte(audio_src_stream_t *st, unsigned char *out_b)
{
    size_t to_read;
    if (st->buf_pos >= st->buf_len)
    {
        if (st->file_pos >= st->file_len) return 0;
        to_read = (size_t)(st->file_len - st->file_pos);
        if (to_read > IO_STREAM_BUFSZ) to_read = IO_STREAM_BUFSZ;
        st->buf_len = (int)fread(st->io_buf, 1, to_read, st->fp);
        st->buf_pos = 0;
        if (st->buf_len <= 0) return 0;
        st->file_pos += st->buf_len;
    }
    *out_b = st->io_buf[st->buf_pos++];
    return 1;
}

static void src_seek_abs(audio_src_stream_t *st, long abs_pos)
{
    fseek(st->fp, abs_pos, SEEK_SET);
    st->file_pos = abs_pos;
    st->buf_pos  = 0;
    st->buf_len  = 0;
}

#define V2W_PROBE_SZ 32
static int src_stream_open(audio_src_stream_t *st, const char *path)
{
    int fmt_found, fmt_tag, hdr_off, hdr_b, max_smp;
    long pos, chunk_sz, data_off, data_sz;
    unsigned char probe[V2W_PROBE_SZ];

    memset(st, 0, sizeof(audio_src_stream_t));
    strncpy(st->cur_path, path, PATH_BUF_SIZE - 1);
    st->cur_path[PATH_BUF_SIZE - 1] = '\0';

    st->fp = fopen(path, "rb");
    if (!st->fp)
    {
        fprintf(stderr, "Error: Cannot open input file '%s': %s\n", path, strerror(errno));
        return 0;
    }

    fseek(st->fp, 0L, SEEK_END);
    st->file_len = ftell(st->fp);
    fseek(st->fp, 0L, SEEK_SET);

    if (st->file_len <= 32)
    {
        fprintf(stderr, "Error: File '%s' is too small or empty\n", path);
        fclose(st->fp);
        st->fp = NULL;
        return 0;
    }

    if (fread(probe, 1, 32, st->fp) != 32)
    {
        fprintf(stderr, "Error: Failed reading header of '%s': %s\n", path, strerror(errno));
        fclose(st->fp);
        st->fp = NULL;
        return 0;
    }

    st->sample_rate  = 11025;
    st->src_bits     = 8;
    st->src_channels = 1;

    // 1. Creative Voice File (.VOC)
    if (memcmp(probe, "Creative Voice File", 19) == 0)
    {
        hdr_off = (int)(probe[0x14] | (probe[0x15] << 8));
        if (hdr_off < 26 || hdr_off >= st->file_len)
        {
            fprintf(stderr, "Error: Invalid VOC header offset in '%s'\n", path);
            fclose(st->fp);
            st->fp = NULL;
            return 0;
        }
        st->in_kind = 1;
        src_seek_abs(st, (long)hdr_off);
        return 1;
    }

    // 2. Microsoft RIFF/WAVE (.WAV) - Mono/Stereo PCM or DVI/IMA ADPCM
    if (memcmp(probe, "RIFF", 4) == 0 && memcmp(probe + 8, "WAVE", 4) == 0)
    {
        fmt_found = 0;
        fmt_tag   = 0;
        data_off  = 0;
        data_sz   = 0;
        pos       = 12;
        fseek(st->fp, pos, SEEK_SET);

        // Scan all top-level RIFF chunks ('fmt ', 'fact', 'data')
        while ((pos + 8) <= st->file_len)
        {
            if (fread(probe, 1, 8, st->fp) != 8) break;
            chunk_sz = (long)((unsigned long)probe[4] |
                             ((unsigned long)probe[5] << 8) |
                             ((unsigned long)probe[6] << 16) |
                             ((unsigned long)probe[7] << 24));
            if (chunk_sz < 0 || (pos + 8 + chunk_sz) > st->file_len) break;

            if (memcmp(probe, "fmt ", 4) == 0 && chunk_sz >= 16)
            {
                if (fread(probe + 8, 1, 16, st->fp) != 16) break;
                fmt_tag               = (int)(probe[8]  | (probe[9]  << 8));
                st->src_channels      = (int)(probe[10] | (probe[11] << 8));
                st->sample_rate       = (long)((unsigned long)probe[12] |
                                              ((unsigned long)probe[13] << 8) |
                                              ((unsigned long)probe[14] << 16) |
                                              ((unsigned long)probe[15] << 24));
                st->adpcm_block_align = (int)(probe[20] | (probe[21] << 8));
                st->src_bits          = (int)(probe[22] | (probe[23] << 8));

                // Read wSamplesPerBlock from extended IMA ADPCM fmt chunk if present
                if (fmt_tag == 0x0011 && chunk_sz >= 20)
                {
                    if (fread(probe + 24, 1, 4, st->fp) == 4)
                    {
                        st->adpcm_samples_per_blk = (int)(probe[26] | (probe[27] << 8));
                    }
                }
                fmt_found = 1;
            }
            else if (memcmp(probe, "fact", 4) == 0 && chunk_sz >= 4)
            {
                // Read exact total frame count so trailing ADPCM block padding is omitted
                if (fread(probe + 8, 1, 4, st->fp) == 4)
                {
                    st->adpcm_fact_samples = (unsigned long)probe[8] |
                                             ((unsigned long)probe[9]  << 8) |
                                             ((unsigned long)probe[10] << 16) |
                                             ((unsigned long)probe[11] << 24);
                }
            }
            else if (memcmp(probe, "data", 4) == 0 && data_off == 0)
            {
                data_off = pos + 8;
                data_sz  = chunk_sz;
                // Do not break early: 'fact' chunk may appear after 'data' in some encoders
            }

            pos += 8 + chunk_sz + (chunk_sz & 1);
            fseek(st->fp, pos, SEEK_SET);
        }

        if (!fmt_found || (st->src_channels != 1 && st->src_channels != 2) ||
            data_off <= 0 || data_sz <= 4)
        {
            fprintf(stderr, "Error: Unsupported WAV format/channels in '%s'\n", path);
            fclose(st->fp);
            st->fp = NULL;
            return 0;
        }

        if (fmt_tag == 1 && (st->src_bits == 8 || st->src_bits == 16))
        {
            st->in_kind  = 2; // Uncompressed Mono/Stereo PCM WAV
            st->data_rem = data_sz;
            src_seek_abs(st, data_off);
            return 1;
        }
        else if (fmt_tag == 0x0011 &&
                 st->adpcm_block_align > (4 * st->src_channels) &&
                 st->adpcm_block_align <= MAX_ADPCM_BLK_SZ)
        {
            hdr_b          = 4 * st->src_channels;
            st->in_kind    = 3; // DVI/IMA ADPCM Mono/Stereo WAV
            st->adpcm_bits = (st->src_bits >= 2 && st->src_bits <= 5) ? st->src_bits : 4;
            max_smp        = 1 + (((st->adpcm_block_align - hdr_b) * 8) /
                                  (st->adpcm_bits * st->src_channels));
            if (st->adpcm_samples_per_blk <= 0 || st->adpcm_samples_per_blk > max_smp)
            {
                st->adpcm_samples_per_blk = max_smp;
            }
            st->data_rem = data_sz;
            src_seek_abs(st, data_off);
            return 1;
        }
        else
        {
            fprintf(stderr, "Error: Unsupported WAV encoding (fmt=0x%04X, bits=%d) in '%s'\n",
                    fmt_tag, st->src_bits, path);
            fclose(st->fp);
            st->fp = NULL;
            return 0;
        }
    }

    fprintf(stderr, "Error: Unknown container format in '%s' (expected 'Creative Voice File' or 'RIFF/WAVE')\n", path);
    fclose(st->fp);
    st->fp = NULL;
    return 0;
}

static void src_stream_close(audio_src_stream_t *st)
{
    if (st->fp)
    {
        fclose(st->fp);
        st->fp = NULL;
    }
}

// Helper: pull one sample from a single channel of the buffered ADPCM block
static int src_adpcm_next_ch_sample(audio_src_stream_t *st, int ch, int *out_smp16)
{
    int code, mask, blk_off, half_bytes;
    unsigned char b0;

    mask = (1 << st->adpcm_bits) - 1;
    while (st->adpcm_bit_cnt[ch] < st->adpcm_bits)
    {
        if (st->src_channels == 1)
        {
            blk_off = 4 + st->adpcm_ch_byte[0];
            if (blk_off >= st->adpcm_block_align)
                return 0;
            b0 = st->adpcm_blk[blk_off];
            st->adpcm_ch_byte[0]++;
        }
        else
        {
            half_bytes = (st->adpcm_block_align - 8) / 2;
            if (st->adpcm_ch_byte[ch] >= half_bytes)
                return 0;
            // Mirror the encoder's 4-byte DWORD channel interleaving layout
            blk_off = 8 + ((st->adpcm_ch_byte[ch] >> 2) * 8) + (ch * 4) + (st->adpcm_ch_byte[ch] & 3);
            if (blk_off >= st->adpcm_block_align)
                return 0;
            b0 = st->adpcm_blk[blk_off];
            st->adpcm_ch_byte[ch]++;
        }

        st->adpcm_bit_buf[ch] |= ((unsigned long)b0) << st->adpcm_bit_cnt[ch];
        st->adpcm_bit_cnt[ch] += 8;
    }

    code = (int)(st->adpcm_bit_buf[ch] & (unsigned long)mask);
    st->adpcm_bit_buf[ch] >>= st->adpcm_bits;
    st->adpcm_bit_cnt[ch] -= st->adpcm_bits;
    *out_smp16 = (int)Decode_ADPCM_DVI_smp(code, st->adpcm_bits,
                                           &st->adpcm_predictor[ch],
                                           &st->adpcm_step_index[ch]);
    return 1;
}

// Pulls the next decoded 16-bit signed frame (out_l, out_r) from Mono or Stereo source
static int src_next_frame16(audio_src_stream_t *st, int *out_l, int *out_r)
{
    int k, cnt, voc_fmt, ch;
    int hdr_bytes, step_idx, h_off;
    unsigned int tc16;
    long blk_len, skip_pos, cur_off;
    unsigned char b0, b1, b2, b3;
    unsigned char b9[12];

    if (st->eof) return 0;

    // --- Case A: DVI/IMA ADPCM WAV (2, 3, 4, or 5 bits/sample, Mono or Stereo) ---
    if (st->in_kind == 3)
    {
        // Stop strictly at exact sample count specified by 'fact' chunk (prevents trailing padding)
        if (st->adpcm_fact_samples > 0 && st->adpcm_frames_decoded >= st->adpcm_fact_samples)
        {
            st->eof = 1;
            return 0;
        }

        // Load the next full ADPCM block when the current block's samples are exhausted
        if (st->adpcm_blk_samples_rem <= 0)
        {
            if (st->data_rem <= 0)
            {
                st->eof = 1;
                return 0;
            }
            if (st->data_rem < (long)st->adpcm_block_align)
            {
                cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
                fprintf(stderr, "Error: Truncated ADPCM block in '%s' at offset 0x%lX (%ld bytes rem)\n",
                        st->cur_path, cur_off, st->data_rem);
                if (g_rpt_fp) fprintf(g_rpt_fp, "  [ERR] Truncated ADPCM block in '%s' at 0x%lX\n", st->cur_path, cur_off);
                st->eof = 1;
                return 0;
            }

            // Read entire block into memory in one pass; any trailing padding is auto-discarded
            for (k = 0; k < st->adpcm_block_align; k++)
            {
                if (!src_read_byte(st, &st->adpcm_blk[k]))
                {
                    cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
                    fprintf(stderr, "Error: Unexpected EOF reading ADPCM block in '%s' at 0x%lX\n",
                            st->cur_path, cur_off);
                    st->eof = 1;
                    return 0;
                }
            }
            st->data_rem -= (long)st->adpcm_block_align;

            // Parse initial predictor and step index for each channel from block header
            for (ch = 0; ch < st->src_channels; ch++)
            {
                h_off = ch * 4;
                step_idx = (int)st->adpcm_blk[h_off + 2];
                if (step_idx < 0)  step_idx = 0;
                if (step_idx > 88) step_idx = 88;
                st->adpcm_predictor[ch]  = (int)(short)(st->adpcm_blk[h_off] | (st->adpcm_blk[h_off + 1] << 8));
                st->adpcm_step_index[ch] = step_idx;
                st->adpcm_bit_buf[ch]    = 0;
                st->adpcm_bit_cnt[ch]    = 0;
                st->adpcm_ch_byte[ch]    = 0;
            }

            st->adpcm_blk_samples_rem = st->adpcm_samples_per_blk - 1;
            st->adpcm_frames_decoded++;
            *out_l = st->adpcm_predictor[0];
            *out_r = (st->src_channels == 2) ? st->adpcm_predictor[1] : st->adpcm_predictor[0];
            return 1;
        }

        if (!src_adpcm_next_ch_sample(st, 0, out_l))
        {
            st->eof = 1;
            return 0;
        }
        if (st->src_channels == 2)
        {
            if (!src_adpcm_next_ch_sample(st, 1, out_r))
            {
                st->eof = 1;
                return 0;
            }
        }
        else
        {
            *out_r = *out_l;
        }

        st->adpcm_blk_samples_rem--;
        st->adpcm_frames_decoded++;
        return 1;
    }

    // --- Case B: Creative VOC or Uncompressed PCM WAV ---
    while (st->data_rem <= 0)
    {
        if (st->in_kind != 1)
        {
            st->eof = 1;
            return 0;
        }
        st->voc_silence = 0;
        cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
        if (!src_read_byte(st, &b0) || b0 == 0x00)
        {
            st->eof = 1;
            return 0;
        }
        if (!src_read_byte(st, &b1) || !src_read_byte(st, &b2) || !src_read_byte(st, &b3))
        {
            fprintf(stderr, "Error: Truncated VOC block header (type 0x%02X) in '%s' at offset 0x%lX\n",
                    b0, st->cur_path, cur_off);
            if (g_rpt_fp) fprintf(g_rpt_fp, "  [ERR] Truncated VOC block 0x%02X in '%s' at 0x%lX\n", b0, st->cur_path, cur_off);
            st->eof = 1;
            return 0;
        }
        blk_len = (long)(b1 | (b2 << 8) | ((long)b3 << 16));
        if (blk_len < 0)
        {
            fprintf(stderr, "Error: Invalid negative VOC block length (%ld) in '%s' at offset 0x%lX\n",
                    blk_len, st->cur_path, cur_off);
            st->eof = 1;
            return 0;
        }
        if (b0 == 0x01 && blk_len > 2)
        {
            src_read_byte(st, &b1); // TC
            src_read_byte(st, &b2); // Pack
            if (b2 != 0)
            {
                fprintf(stderr, "Error: Unsupported VOC compression (pack=%u, expected 0=PCM) in '%s' at offset 0x%lX\n",
                        b2, st->cur_path, cur_off);
                if (g_rpt_fp) fprintf(g_rpt_fp, "  [ERR] Unsupported VOC pack=%u in '%s' at 0x%lX\n", b2, st->cur_path, cur_off);
                st->eof = 1;
                return 0;
            }
            if (st->src_channels != 2)
            {
                st->sample_rate = 1000000L / (256L - (long)b1);
                st->src_channels = 1;
            }
            st->src_bits = 8;
            st->data_rem = blk_len - 2;
        }
        else if (b0 == 0x02 && blk_len > 0)
        {
            st->data_rem = blk_len;
        }
        else if (b0 == 0x03 && blk_len >= 3)
        {
            src_read_byte(st, &b1);
            src_read_byte(st, &b2);
            src_read_byte(st, &b3);
            st->data_rem = (long)(b1 | (b2 << 8)) + 1L;
            if (st->sample_rate <= 0) st->sample_rate = 1000000L / (256L - (long)b3);
            st->voc_silence = 1;
        }
        else if (b0 == 0x06 && blk_len >= 2)
        {
            src_read_byte(st, &b1);
            src_read_byte(st, &b2);
            cnt = (int)(b1 | (b2 << 8));
            st->voc_loop_cnt = (cnt == 0xFFFF || cnt < 0) ? 0 : cnt;
            st->voc_loop_pos = st->file_pos - (long)(st->buf_len - st->buf_pos);
        }
        else if (b0 == 0x07)
        {
            if (st->voc_loop_cnt > 0 && st->voc_loop_pos > 0)
            {
                st->voc_loop_cnt--;
                src_seek_abs(st, st->voc_loop_pos);
            }
        }
        else if (b0 == 0x08 && blk_len >= 4)
        {
            src_read_byte(st, &b1);
            src_read_byte(st, &b2);
            src_read_byte(st, &b3); // pack
            src_read_byte(st, &b0); // mode: 0 = mono, 1 = stereo
            tc16 = (unsigned int)(b1 | (b2 << 8));
            st->src_channels = (b0 == 1) ? 2 : 1;
            st->sample_rate = (long)(256000000UL / ((unsigned long)st->src_channels * (65536UL - (unsigned long)tc16)));
        }
        else if (b0 == 0x09 && blk_len > 12)
        {
            for (k = 0; k < 12; k++) src_read_byte(st, &b9[k]);
            st->sample_rate = (long)(b9[0] | (b9[1] << 8) | (b9[2] << 16) | ((long)b9[3] << 24));
            st->src_bits = (int)b9[4];
            st->src_channels = (int)b9[5];
            voc_fmt = (int)(b9[6] | (b9[7] << 8));
            if ((voc_fmt != 0 && voc_fmt != 4) ||
                (st->src_channels != 1 && st->src_channels != 2) ||
                (st->src_bits != 8 && st->src_bits != 16))
            {
                fprintf(stderr, "Error: Unsupported VOC block 0x09 format (fmt=0x%04X, %d-bit, %d-ch) in '%s' at 0x%lX\n",
                        voc_fmt, st->src_bits, st->src_channels, st->cur_path, cur_off);
                if (g_rpt_fp) fprintf(g_rpt_fp, "  [ERR] Unsupported VOC 0x09 (fmt=0x%04X, %db, %dch) in '%s'\n",
                                      voc_fmt, st->src_bits, st->src_channels, st->cur_path);
                st->eof = 1;
                return 0;
            }
            st->data_rem = blk_len - 12;
        }
        else
        {
            skip_pos = (st->file_pos - (long)(st->buf_len - st->buf_pos)) + blk_len;
            src_seek_abs(st, skip_pos);
        }
    }

    if (st->voc_silence)
    {
        st->data_rem--;
        *out_l = 0;
        *out_r = 0;
        return 1;
    }

    if (st->src_bits == 16)
    {
        if (st->data_rem < 2 || !src_read_byte(st, &b0) || !src_read_byte(st, &b1))
        {
            cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
            fprintf(stderr, "Error: Unexpected EOF in 16-bit PCM stream of '%s' at offset 0x%lX\n",
                    st->cur_path, cur_off);
            st->eof = 1;
            return 0;
        }
        st->data_rem -= 2;
        *out_l = (int)(short)(b0 | (b1 << 8));
        if (st->src_channels == 2)
        {
            if (st->data_rem < 2 || !src_read_byte(st, &b0) || !src_read_byte(st, &b1))
            {
                cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
                fprintf(stderr, "Error: Unexpected EOF in 16-bit Stereo PCM stream of '%s' at offset 0x%lX\n",
                        st->cur_path, cur_off);
                st->eof = 1;
                return 0;
            }
            st->data_rem -= 2;
            *out_r = (int)(short)(b0 | (b1 << 8));
        }
        else
        {
            *out_r = *out_l;
        }
        return 1;
    }
    else
    {
        if (!src_read_byte(st, &b0))
        {
            cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
            fprintf(stderr, "Error: Unexpected EOF in 8-bit PCM stream of '%s' at offset 0x%lX\n",
                    st->cur_path, cur_off);
            st->eof = 1;
            return 0;
        }
        st->data_rem--;
        *out_l = ((int)b0 - 128) << 8;
        if (st->src_channels == 2)
        {
            if (!src_read_byte(st, &b1))
            {
                cur_off = st->file_pos - (long)(st->buf_len - st->buf_pos);
                fprintf(stderr, "Error: Unexpected EOF in 8-bit Stereo PCM stream of '%s' at offset 0x%lX\n",
                        st->cur_path, cur_off);
                st->eof = 1;
                return 0;
            }
            st->data_rem--;
            *out_r = ((int)b1 - 128) << 8;
        }
        else
        {
            *out_r = *out_l;
        }
        return 1;
    }
}

//==============================================================================
// 4. DSP Core Processing Unit
//==============================================================================

static int clamp16(int v)
{
    if (v > 32767)  return 32767;
    if (v < -32768) return -32768;
    return v;
}

static int invert16(int v)
{
    if (v <= -32768) return 32767;
    return -v;
}

static void apply_balance_preset(int *l_smp, int *r_smp, int preset)
{
    int l = *l_smp;
    int r = *r_smp;

    switch (preset)
    {
        case 1: l = (l * 3) >> 2; break; // L -25%
        case 2: l = l >> 1;       break; // L -50%
        case 3: l = l >> 2;       break; // L -75%
        case 4: l = 0;            break; // L mute
        case 5: r = (r * 3) >> 2; break; // R -25%
        case 6: r = r >> 1;       break; // R -50%
        case 7: r = r >> 2;       break; // R -75%
        case 8: r = 0;            break; // R mute
        default: break;                  // 0: 100% / 100%
    }

    *l_smp = l;
    *r_smp = r;
}

// Transforms input (src_ch, in_l, in_r) into output (out_ch, out_l, out_r)
static void process_dsp_frame(int src_ch, int in_l, int in_r,
                              const v2w_dsp_opts_t *dsp,
                              int out_ch, int *out_l, int *out_r)
{
    int mixed;
    int l = in_l;
    int r = (src_ch == 2) ? in_r : in_l;

    if (out_ch == 1)
    {
        if (src_ch == 2)
        {
            if (dsp->mono_inv_ch == 0)      l = invert16(l);
            else if (dsp->mono_inv_ch == 1) r = invert16(r);

            apply_balance_preset(&l, &r, dsp->balance_preset);
            mixed = clamp16((l + r) >> 1);
        }
        else
        {
            mixed = l;
        }

        if (dsp->invert_final) mixed = invert16(mixed);
        *out_l = mixed;
        *out_r = mixed;
    }
    else
    {
        // out_ch == 2 (Stereo)
        if (dsp->ch_mode == CH_MODE_TO_STEREO)
        {
            apply_balance_preset(&l, &r, dsp->balance_preset);
        }

        if (dsp->invert_final)
        {
            l = invert16(l);
            r = invert16(r);
        }

        *out_l = clamp16(l);
        *out_r = clamp16(r);
    }
}

//==============================================================================
// 5. Streaming Output Writer (Mono/Stereo VOC, PCM WAV, and DVI ADPCM WAV)
//==============================================================================
static void dst_flush_pcm_buf(audio_dst_stream_t *dst)
{
    if (dst->out_buf_pos > 0 && dst->fp)
    {
        if (fwrite(dst->out_buf, 1, (size_t)dst->out_buf_pos, dst->fp) != (size_t)dst->out_buf_pos)
        {
            fprintf(stderr, "Error: Write failed on '%s': %s\n", dst->cur_path, strerror(errno));
            if (g_rpt_fp)
            {
                fprintf(g_rpt_fp, "  [ERR] Write failed on '%s': %s\n", dst->cur_path, strerror(errno));
            }
        }
        dst->out_buf_pos = 0;
    }
}

static size_t dst_header_size(const audio_dst_stream_t *dst)
{
    if (dst->out_fmt == OUT_FMT_ADPCM)  return WAV_ADPCM_HDR_SZ;
    if (dst->out_fmt == OUT_FMT_PCMWAV) return WAV_PCM_HDR_SZ;
    return (dst->out_channels == 2) ? VOC_STEREO_HDR_SZ : VOC_HDR_SZ;
}

static int dst_open_next_file(audio_dst_stream_t *dst)
{
    unsigned char blank_hdr[WAV_ADPCM_HDR_SZ];
    size_t hdr_sz;

    if (dst->slice_max_bytes > 0)
        build_slice_path_0based(dst->base_path, dst->slice_idx, dst->dos83_mode,
                                dst->cur_path, sizeof(dst->cur_path));
    else
        strcpy(dst->cur_path, dst->base_path);

    if (!confirm_overwrite_file(dst->cur_path, &dst->replace_all))
        return 0;

    dst->fp = fopen(dst->cur_path, "wb");
    if (!dst->fp)
    {
        fprintf(stderr, "Error: Cannot create output file '%s': %s\n", dst->cur_path, strerror(errno));
        return -1;
    }

    memset(blank_hdr, 0, sizeof(blank_hdr));
    hdr_sz = dst_header_size(dst);
    fwrite(blank_hdr, 1, hdr_sz, dst->fp);

    dst->cur_file_bytes       = (unsigned long)hdr_sz;
    dst->total_frames_written = 0;
    dst->total_blocks_written = 0;
    dst->out_buf_pos          = 0;
    dst->blk_byte_pos         = 0;
    dst->blk_need_hdr         = 1;

    *(dst->enc_predictor + 0)  = 0;
    *(dst->enc_predictor + 1)  = 0;
    *(dst->enc_step_index + 0) = 0;
    *(dst->enc_step_index + 1) = 0;
    *(dst->enc_bit_buf + 0)    = 0;
    *(dst->enc_bit_buf + 1)    = 0;
    *(dst->enc_bit_cnt + 0)    = 0;
    *(dst->enc_bit_cnt + 1)    = 0;
    return 1;
}

static void dst_flush_adpcm_block(audio_dst_stream_t *dst, int pad_with_silence)
{
    int code, ch, half_bytes, dst_off;

    if (dst->blk_need_hdr) return;

    if (dst->out_channels == 1)
    {
        if (pad_with_silence)
        {
            while (dst->blk_byte_pos < dst->block_align)
            {
                while (*(dst->enc_bit_cnt + 0) < 8)
                {
                    code = Encode_ADPCM_DVI_smp(0, dst->adpcm_bits,
                                                dst->enc_predictor + 0, dst->enc_step_index + 0);
                    *(dst->enc_bit_buf + 0) |= ((unsigned long)code) << (*(dst->enc_bit_cnt + 0));
                    *(dst->enc_bit_cnt + 0) += dst->adpcm_bits;
                }
                *(dst->adpcm_blk + dst->blk_byte_pos) = (unsigned char)((*(dst->enc_bit_buf + 0)) & 0xFF);
                dst->blk_byte_pos++;
                *(dst->enc_bit_buf + 0) >>= 8;
                *(dst->enc_bit_cnt + 0) -= 8;
            }
        }
        else if (*(dst->enc_bit_cnt + 0) > 0 && dst->blk_byte_pos < dst->block_align)
        {
            *(dst->adpcm_blk + dst->blk_byte_pos) = (unsigned char)((*(dst->enc_bit_buf + 0)) & 0xFF);
            dst->blk_byte_pos++;
        }
    }
    else
    {
        half_bytes = (dst->block_align - 8) / 2;
        if (pad_with_silence)
        {
            for (ch = 0; ch < 2; ch++)
            {
                while (*(dst->enc_ch_byte + ch) < half_bytes)
                {
                    while (*(dst->enc_bit_cnt + ch) < 8)
                    {
                        code = Encode_ADPCM_DVI_smp(0, dst->adpcm_bits,
                                                    dst->enc_predictor + ch, dst->enc_step_index + ch);
                        *(dst->enc_bit_buf + ch) |= ((unsigned long)code) << (*(dst->enc_bit_cnt + ch));
                        *(dst->enc_bit_cnt + ch) += dst->adpcm_bits;
                    }
                    dst_off = 8 + ((*(dst->enc_ch_byte + ch) >> 2) * 8) + (ch * 4) + (*(dst->enc_ch_byte + ch) & 3);
                    *(dst->adpcm_blk + dst_off) = (unsigned char)((*(dst->enc_bit_buf + ch)) & 0xFF);
                    (*(dst->enc_ch_byte + ch))++;
                    *(dst->enc_bit_buf + ch) >>= 8;
                    *(dst->enc_bit_cnt + ch) -= 8;
                }
            }
            dst->blk_byte_pos = dst->block_align;
        }
        else
        {
            for (ch = 0; ch < 2; ch++)
            {
                if (*(dst->enc_bit_cnt + ch) > 0 && *(dst->enc_ch_byte + ch) < half_bytes)
                {
                    dst_off = 8 + ((*(dst->enc_ch_byte + ch) >> 2) * 8) + (ch * 4) + (*(dst->enc_ch_byte + ch) & 3);
                    *(dst->adpcm_blk + dst_off) = (unsigned char)((*(dst->enc_bit_buf + ch)) & 0xFF);
                    (*(dst->enc_ch_byte + ch))++;
                }
            }
            dst->blk_byte_pos = dst->block_align;
        }
    }

    if (dst->blk_byte_pos >= dst->block_align && dst->fp)
    {
        if (fwrite(dst->adpcm_blk, 1, (size_t)dst->block_align, dst->fp) != (size_t)dst->block_align)
        {
            fprintf(stderr, "Error: Write failed on '%s': %s\n", dst->cur_path, strerror(errno));
            if (g_rpt_fp)
            {
                fprintf(g_rpt_fp, "  [ERR] Write failed on '%s': %s\n", dst->cur_path, strerror(errno));
            }
        }
        dst->cur_file_bytes       += (unsigned long)dst->block_align;
        dst->total_blocks_written += 1UL;
        dst->blk_byte_pos          = 0;
        dst->blk_need_hdr          = 1;
        *(dst->enc_bit_buf + 0)    = 0;
        *(dst->enc_bit_buf + 1)    = 0;
        *(dst->enc_bit_cnt + 0)    = 0;
        *(dst->enc_bit_cnt + 1)    = 0;
        *(dst->enc_ch_byte + 0)    = 0;
        *(dst->enc_ch_byte + 1)    = 0;
    }
}

static void dst_close_current_file(audio_dst_stream_t *dst)
{
    int tc, hdr_bytes;
    unsigned char wav_hdr[WAV_ADPCM_HDR_SZ];
    unsigned char voc_hdr[VOC_STEREO_HDR_SZ];
    unsigned char voc_eof = 0x00;
    unsigned long out_data_sz, voc_blk_len, avg_bytes_sec;
    unsigned short smp_per_blk;

    if (!dst->fp) return;

    if (dst->out_fmt == OUT_FMT_ADPCM)
    {
        dst_flush_adpcm_block(dst, 1);
        out_data_sz = dst->total_blocks_written * (unsigned long)dst->block_align;
        hdr_bytes   = 4 * dst->out_channels;

        smp_per_blk = (unsigned short)(1 + (((dst->block_align - hdr_bytes) * 8) /
                                            (dst->adpcm_bits * dst->out_channels)));

        avg_bytes_sec = (unsigned long)((dst->sample_rate * (long)dst->block_align) / (long)smp_per_blk);
        if (avg_bytes_sec == 0) avg_bytes_sec = 1;

        memset(wav_hdr, 0, sizeof(wav_hdr));
        memcpy(wav_hdr + 0,  "RIFF", 4);
        *(unsigned long *)(wav_hdr + 4)   = 52UL + out_data_sz;
        memcpy(wav_hdr + 8,  "WAVE", 4);
        memcpy(wav_hdr + 12, "fmt ", 4);
        *(unsigned long *)(wav_hdr + 16)  = 20UL;
        *(unsigned short *)(wav_hdr + 20) = 0x0011;
        *(unsigned short *)(wav_hdr + 22) = (unsigned short)dst->out_channels;
        *(unsigned long *)(wav_hdr + 24)  = (unsigned long)dst->sample_rate;
        *(unsigned long *)(wav_hdr + 28)  = avg_bytes_sec;
        *(unsigned short *)(wav_hdr + 32) = (unsigned short)dst->block_align;
        *(unsigned short *)(wav_hdr + 34) = (unsigned short)dst->adpcm_bits;
        *(unsigned short *)(wav_hdr + 36) = 2;
        *(unsigned short *)(wav_hdr + 38) = smp_per_blk;
        memcpy(wav_hdr + 40, "fact", 4);
        *(unsigned long *)(wav_hdr + 44)  = 4UL;
        *(unsigned long *)(wav_hdr + 48)  = dst->total_frames_written;
        memcpy(wav_hdr + 52, "data", 4);
        *(unsigned long *)(wav_hdr + 56)  = out_data_sz;

        fseek(dst->fp, 0L, SEEK_SET);
        fwrite(wav_hdr, 1, WAV_ADPCM_HDR_SZ, dst->fp);
        printf("Saved %d-bit %s ADPCM WAV -> %s (%lu bytes, %ld Hz)\n",
               dst->adpcm_bits, (dst->out_channels == 2) ? "Stereo" : "Mono",
               dst->cur_path, 60UL + out_data_sz, dst->sample_rate);
        if (g_rpt_fp)
        {
            fprintf(g_rpt_fp, "  [OUT] %-18s | %d-bit %s ADPCM | %ld Hz | %lu bytes | %lu frames\n",
                    dst->cur_path, dst->adpcm_bits, (dst->out_channels == 2) ? "Stereo" : "Mono",
                    dst->sample_rate, 60UL + out_data_sz, dst->total_frames_written);
        }
    }
    else if (dst->out_fmt == OUT_FMT_PCMWAV)
    {
        dst_flush_pcm_buf(dst);
        out_data_sz = dst->total_frames_written * (unsigned long)dst->out_channels;

        memset(wav_hdr, 0, sizeof(wav_hdr));
        memcpy(wav_hdr + 0,  "RIFF", 4);
        *(unsigned long *)(wav_hdr + 4)   = 36UL + out_data_sz;
        memcpy(wav_hdr + 8,  "WAVE", 4);
        memcpy(wav_hdr + 12, "fmt ", 4);
        *(unsigned long *)(wav_hdr + 16)  = 16UL;
        *(unsigned short *)(wav_hdr + 20) = 1;
        *(unsigned short *)(wav_hdr + 22) = (unsigned short)dst->out_channels;
        *(unsigned long *)(wav_hdr + 24)  = (unsigned long)dst->sample_rate;
        *(unsigned long *)(wav_hdr + 28)  = (unsigned long)(dst->sample_rate * (long)dst->out_channels);
        *(unsigned short *)(wav_hdr + 32) = (unsigned short)dst->out_channels;
        *(unsigned short *)(wav_hdr + 34) = 8;
        memcpy(wav_hdr + 36, "data", 4);
        *(unsigned long *)(wav_hdr + 40)  = out_data_sz;

        fseek(dst->fp, 0L, SEEK_SET);
        fwrite(wav_hdr, 1, WAV_PCM_HDR_SZ, dst->fp);
        printf("Saved 8-bit %s PCM WAV -> %s (%lu bytes, %ld Hz)\n",
               (dst->out_channels == 2) ? "Stereo" : "Mono",
               dst->cur_path, 44UL + out_data_sz, dst->sample_rate);
        if (g_rpt_fp)
        {
            fprintf(g_rpt_fp, "  [OUT] %-18s | 8-bit %s WAV    | %ld Hz | %lu bytes | %lu frames\n",
                    dst->cur_path, (dst->out_channels == 2) ? "Stereo" : "Mono",
                    dst->sample_rate, 44UL + out_data_sz, dst->total_frames_written);
        }
    }
    else
    {
        dst_flush_pcm_buf(dst);
        fwrite(&voc_eof, 1, 1, dst->fp);
        out_data_sz = dst->total_frames_written * (unsigned long)dst->out_channels;

        memset(voc_hdr, 0, sizeof(voc_hdr));
        memcpy(voc_hdr + 0, "Creative Voice File\x1A", 20);
        *(unsigned short *)(voc_hdr + 20) = 26;

        if (dst->out_channels == 1)
        {
            tc = (int)(256L - (1000000L / dst->sample_rate));
            if (tc < 0)   tc = 0;
            if (tc > 255) tc = 255;

            *(unsigned short *)(voc_hdr + 22) = 0x010A;
            *(unsigned short *)(voc_hdr + 24) = 0x1129;

            voc_blk_len = out_data_sz + 2UL;
            *(voc_hdr + 26) = 0x01;
            *(voc_hdr + 27) = (unsigned char)(voc_blk_len & 0xFF);
            *(voc_hdr + 28) = (unsigned char)((voc_blk_len >> 8) & 0xFF);
            *(voc_hdr + 29) = (unsigned char)((voc_blk_len >> 16) & 0xFF);
            *(voc_hdr + 30) = (unsigned char)tc;
            *(voc_hdr + 31) = 0;

            fseek(dst->fp, 0L, SEEK_SET);
            fwrite(voc_hdr, 1, VOC_HDR_SZ, dst->fp);
            printf("Saved 8-bit Mono PCM VOC -> %s (%lu bytes, %ld Hz)\n",
                   dst->cur_path, 33UL + out_data_sz, dst->sample_rate);
            if (g_rpt_fp)
            {
                fprintf(g_rpt_fp, "  [OUT] %-18s | 8-bit Mono VOC    | %ld Hz | %lu bytes | %lu frames\n",
                        dst->cur_path, dst->sample_rate, 33UL + out_data_sz, dst->total_frames_written);
            }
        }
        else
        {
            *(unsigned short *)(voc_hdr + 22) = 0x0114;
            *(unsigned short *)(voc_hdr + 24) = 0x111F;

            voc_blk_len = out_data_sz + 12UL;
            *(voc_hdr + 26) = 0x09;
            *(voc_hdr + 27) = (unsigned char)(voc_blk_len & 0xFF);
            *(voc_hdr + 28) = (unsigned char)((voc_blk_len >> 8) & 0xFF);
            *(voc_hdr + 29) = (unsigned char)((voc_blk_len >> 16) & 0xFF);
            *(unsigned long *)(voc_hdr + 30)  = (unsigned long)dst->sample_rate;
            *(voc_hdr + 34) = 8;
            *(voc_hdr + 35) = 2;
            *(unsigned short *)(voc_hdr + 36) = 0x0000;

            fseek(dst->fp, 0L, SEEK_SET);
            fwrite(voc_hdr, 1, VOC_STEREO_HDR_SZ, dst->fp);
            printf("Saved 8-bit Stereo PCM VOC -> %s (%lu bytes, %ld Hz)\n",
                   dst->cur_path, 43UL + out_data_sz, dst->sample_rate);
            if (g_rpt_fp)
            {
                fprintf(g_rpt_fp, "  [OUT] %-18s | 8-bit Stereo VOC  | %ld Hz | %lu bytes | %lu frames\n",
                        dst->cur_path, dst->sample_rate, 43UL + out_data_sz, dst->total_frames_written);
            }
        }
    }

    fclose(dst->fp);
    dst->fp = NULL;
    dst->slice_idx++;
}

static int dst_stream_init(audio_dst_stream_t *dst, const char *base_path, int out_fmt,
                           int out_channels, int adpcm_bits, long sample_rate,
                           unsigned long slice_max_bytes, int dos83_mode,
                           const v2w_dsp_opts_t *dsp, int replace_all)
{
    memset(dst, 0, sizeof(audio_dst_stream_t));
    strncpy(dst->base_path, base_path, PATH_BUF_SIZE - 1);
    dst->base_path[PATH_BUF_SIZE - 1] = '\0';
    dst->out_fmt         = out_fmt;
    dst->out_channels    = (out_channels == 2) ? 2 : 1;
    dst->adpcm_bits      = (adpcm_bits >= 2 && adpcm_bits <= 5) ? adpcm_bits : 4;
    dst->sample_rate     = (sample_rate > 0) ? sample_rate : 11025L;
    dst->slice_max_bytes = slice_max_bytes;
    dst->dos83_mode      = dos83_mode;
    dst->replace_all     = replace_all;

    if (dsp) dst->dsp = *dsp;
    else     dst->dsp.mono_inv_ch = -1;

    if      (dst->sample_rate < 22050L) dst->block_align = 256  * dst->out_channels;
    else if (dst->sample_rate < 44100L) dst->block_align = 512  * dst->out_channels;
    else                                dst->block_align = 1024 * dst->out_channels;

    if (dst->block_align > MAX_ADPCM_BLK_SZ) dst->block_align = MAX_ADPCM_BLK_SZ;

    return dst_open_next_file(dst);
}

static int dst_write_frame16(audio_dst_stream_t *dst, int src_ch, int in_l, int in_r)
{
    int codes[2]; // the array idx must be 2! [2]
    int out_l, out_r, code, open_rc, ch, half_bytes, dst_off;
    unsigned long smp_per_blk;
    unsigned long overhead, frame_bytes;
    unsigned char pcm8_l, pcm8_r;

    if (!dst->fp) return 0;

    process_dsp_frame(src_ch, in_l, in_r, &dst->dsp, dst->out_channels, &out_l, &out_r);

    if (dst->out_fmt == OUT_FMT_ADPCM)
    {
        if (dst->blk_need_hdr)
        {
            if (dst->slice_max_bytes > 0 && dst->total_blocks_written > 0 &&
                (dst->cur_file_bytes + (unsigned long)dst->block_align) > dst->slice_max_bytes)
            {
                dst_close_current_file(dst);
                open_rc = dst_open_next_file(dst);
                if (open_rc <= 0) return open_rc;
            }

            memset(dst->adpcm_blk, 0, (size_t)dst->block_align);
            *(dst->enc_predictor + 0)  = out_l;
            *(dst->adpcm_blk + 0)      = (unsigned char)((*(dst->enc_predictor + 0)) & 0xFF);
            *(dst->adpcm_blk + 1)      = (unsigned char)(((*(dst->enc_predictor + 0)) >> 8) & 0xFF);
            *(dst->adpcm_blk + 2)      = (unsigned char)((*(dst->enc_step_index + 0)) & 0xFF);
            *(dst->adpcm_blk + 3)      = 0;

            if (dst->out_channels == 2)
            {
                *(dst->enc_predictor + 1)  = out_r;
                *(dst->adpcm_blk + 4)      = (unsigned char)((*(dst->enc_predictor + 1)) & 0xFF);
                *(dst->adpcm_blk + 5)      = (unsigned char)(((*(dst->enc_predictor + 1)) >> 8) & 0xFF);
                *(dst->adpcm_blk + 6)      = (unsigned char)((*(dst->enc_step_index + 1)) & 0xFF);
                *(dst->adpcm_blk + 7)      = 0;
                dst->blk_byte_pos          = 8;
            }
            else
            {
                dst->blk_byte_pos          = 4;
            }

            dst->blk_need_hdr       = 0;
            *(dst->enc_bit_buf + 0) = 0;
            *(dst->enc_bit_buf + 1) = 0;
            *(dst->enc_bit_cnt + 0) = 0;
            *(dst->enc_bit_cnt + 1) = 0;
            *(dst->enc_ch_byte + 0) = 0;
            *(dst->enc_ch_byte + 1) = 0;
            dst->total_frames_written++;
            return 1;
        }

        smp_per_blk = 1UL + (unsigned long)(((dst->block_align - (4 * dst->out_channels)) * 8) /
                                            (dst->adpcm_bits * dst->out_channels));

        if (dst->out_channels == 1)
        {
            code = Encode_ADPCM_DVI_smp(out_l, dst->adpcm_bits,
                                        dst->enc_predictor + 0, dst->enc_step_index + 0);
            *(dst->enc_bit_buf + 0) |= ((unsigned long)code) << (*(dst->enc_bit_cnt + 0));
            *(dst->enc_bit_cnt + 0) += dst->adpcm_bits;
            dst->total_frames_written++;

            while (*(dst->enc_bit_cnt + 0) >= 8 && dst->blk_byte_pos < dst->block_align)
            {
                *(dst->adpcm_blk + dst->blk_byte_pos) = (unsigned char)((*(dst->enc_bit_buf + 0)) & 0xFF);
                dst->blk_byte_pos++;
                *(dst->enc_bit_buf + 0) >>= 8;
                *(dst->enc_bit_cnt + 0) -= 8;
            }

            if ((dst->total_frames_written % smp_per_blk) == 0)
            {
                dst_flush_adpcm_block(dst, 0);
                return 1;
            }
        }
        else
        {
            codes[0] = Encode_ADPCM_DVI_smp(out_l, dst->adpcm_bits,
                                            dst->enc_predictor + 0, dst->enc_step_index + 0);
            codes[1] = Encode_ADPCM_DVI_smp(out_r, dst->adpcm_bits,
                                            dst->enc_predictor + 1, dst->enc_step_index + 1);
            half_bytes = (dst->block_align - 8) / 2;
            dst->total_frames_written++;

            // Pack each channel continuously and place bytes directly into interleaved 4-byte DWORD slots
            for (ch = 0; ch < 2; ch++)
            {
                *(dst->enc_bit_buf + ch) |= ((unsigned long)codes[ch]) << (*(dst->enc_bit_cnt + ch));
                *(dst->enc_bit_cnt + ch) += dst->adpcm_bits;

                while (*(dst->enc_bit_cnt + ch) >= 8 && *(dst->enc_ch_byte + ch) < half_bytes)
                {
                    dst_off = 8 + ((*(dst->enc_ch_byte + ch) >> 2) * 8) + (ch * 4) + (*(dst->enc_ch_byte + ch) & 3);
                    *(dst->adpcm_blk + dst_off) = (unsigned char)((*(dst->enc_bit_buf + ch)) & 0xFF);
                    (*(dst->enc_ch_byte + ch))++;
                    *(dst->enc_bit_buf + ch) >>= 8;
                    *(dst->enc_bit_cnt + ch) -= 8;
                }
            }

            if ((dst->total_frames_written % smp_per_blk) == 0)
            {
                dst_flush_adpcm_block(dst, 0);
                return 1;
            }
        }

        if (dst->blk_byte_pos >= dst->block_align)
        {
            dst_flush_adpcm_block(dst, 0);
        }
        return 1;
    }
    else
    {
        overhead = (dst->out_fmt == OUT_FMT_VOC) ? 1UL : 0UL;
        frame_bytes = (unsigned long)dst->out_channels;

        if (dst->slice_max_bytes > 0 && dst->total_frames_written > 0 &&
            (dst->cur_file_bytes + frame_bytes + overhead) > dst->slice_max_bytes)
        {
            dst_close_current_file(dst);
            open_rc = dst_open_next_file(dst);
            if (open_rc <= 0) return open_rc;
        }

        if (out_l > 32512) out_l = 32512;
        pcm8_l = (unsigned char)(((out_l + 128) >> 8) + 128);
        *(dst->out_buf + dst->out_buf_pos) = pcm8_l;
        dst->out_buf_pos++;
        dst->cur_file_bytes++;

        if (dst->out_channels == 2)
        {
            if (out_r > 32512) out_r = 32512;
            pcm8_r = (unsigned char)(((out_r + 128) >> 8) + 128);
            *(dst->out_buf + dst->out_buf_pos) = pcm8_r;
            dst->out_buf_pos++;
            dst->cur_file_bytes++;
        }

        dst->total_frames_written++;
        if (dst->out_buf_pos >= (IO_STREAM_BUFSZ - 4))
        {
            dst_flush_pcm_buf(dst);
        }
        return 1;
    }
}

static int resolve_target_channels(int src_channels, const v2w_dsp_opts_t *dsp)
{
    if (!dsp) return src_channels;
    if (dsp->ch_mode == CH_MODE_TO_MONO)   return 1;
    if (dsp->ch_mode == CH_MODE_TO_STEREO) return 2;
    return src_channels;
}

static int resolve_output_format_and_path(const char *in_path, const char *out_path,
                                          int req_fmt, int in_kind,
                                          char *final_out, size_t final_sz)
{
    int fmt = req_fmt;
    const char *ext;

    if (fmt == OUT_FMT_AUTO)
    {
        if (out_path)
        {
            const char *dot = strrchr(out_path, '.');
            if (dot && _stricmp(dot, ".voc") == 0)
                fmt = OUT_FMT_VOC;
            else
                fmt = (in_kind == 3) ? OUT_FMT_PCMWAV : OUT_FMT_ADPCM;
        }
        else
        {
            fmt = (in_kind == 3) ? OUT_FMT_VOC : OUT_FMT_ADPCM;
        }
    }

    if (out_path)
    {
        strncpy(final_out, out_path, final_sz - 1);
        final_out[final_sz - 1] = '\0';
    }
    else
    {
        ext = (fmt == OUT_FMT_VOC) ? ".voc" : ".wav";
        build_out_path(in_path, ext, final_out, final_sz);
    }
    return fmt;
}

static void enforce_dos83_filename(char *path, size_t buf_sz)
{
    unsigned char ch;
    const char *slash1 = strrchr(path, '\\');
    const char *slash2 = strrchr(path, '/');
    const char *last_slash = (slash1 > slash2) ? slash1 : slash2;
    char *name_start = last_slash ? (char *)(last_slash + 1) : path;
    char *dot = strrchr(name_start, '.');
    char orig_name[PATH_BUF_SIZE];
    char clean_base[16];
    char clean_ext[8];
    size_t i, b_cnt = 0, e_cnt = 0;

    strncpy(orig_name, name_start, sizeof(orig_name) - 1);
    orig_name[sizeof(orig_name) - 1] = '\0';

    for (i = 0; name_start[i] != '\0' && (!dot || (name_start + i) < dot) && b_cnt < 8; i++)
    {
        ch = (unsigned char)name_start[i];
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');
        if (ch > 0x20 && ch < 0x7F && ch != '.' &&
            strchr("\\/:*?\"<>|+,;=[]", (int)ch) == NULL)
        {
            clean_base[b_cnt++] = (char)ch;
        }
    }
    clean_base[b_cnt] = '\0';

    if (dot)
    {
        clean_ext[e_cnt++] = '.';
        for (i = 1; dot[i] != '\0' && e_cnt < 4; i++)
        {
            ch = (unsigned char)dot[i];
            if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');
            if (ch > 0x20 && ch < 0x7F && ch != '.' &&
                strchr("\\/:*?\"<>|+,;=[]", (int)ch) == NULL)
            {
                clean_ext[e_cnt++] = (char)ch;
            }
        }
    }
    clean_ext[e_cnt] = '\0';

    if ((size_t)(name_start - path) + b_cnt + e_cnt + 1 <= buf_sz)
    {
        strcpy(name_start, clean_base);
        strcat(name_start, clean_ext);
    }

    if (g_rpt_fp && _stricmp(orig_name, name_start) != 0)
    {
        fprintf(g_rpt_fp, "  [8.3] Renamed '%s' -> '%s'\n", orig_name, name_start);
    }
}


int v2w_convert_single(const char *in_path, const char *out_path, int out_fmt,
                       int adpcm_bits, unsigned long slice_max_bytes,
                       int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all)
{
    int first_l, first_r, resolved_fmt, target_ch, rc, l_smp, r_smp;
    char final_out[PATH_BUF_SIZE];
    audio_src_stream_t src;
    audio_dst_stream_t dst;


    if (!src_stream_open(&src, in_path))
    {
        if (g_rpt_fp) fprintf(g_rpt_fp, "[ERR] Failed to open '%s'\n", in_path);
        return -1;
    }

    if (!src_next_frame16(&src, &first_l, &first_r))
    {
        fprintf(stderr, "Error: No audio samples found in '%s'\n", in_path);
        if (g_rpt_fp) fprintf(g_rpt_fp, "[ERR] Empty audio stream in '%s'\n", in_path);
        src_stream_close(&src);
        return -1;
    }

    resolved_fmt = resolve_output_format_and_path(in_path, out_path, out_fmt,
                                                  src.in_kind, final_out, sizeof(final_out));
    target_ch = resolve_target_channels(src.src_channels, dsp);

    if (dos83_mode && slice_max_bytes == 0)
    {
        enforce_dos83_filename(final_out, sizeof(final_out));
    }

    if (g_rpt_fp)
    {
        fprintf(g_rpt_fp, "[CONVERT] '%s' (%ld Hz, %d-ch, %d-bit) -> '%s' (%d-ch)%s\n",
                in_path, src.sample_rate, src.src_channels, src.src_bits,
                final_out, target_ch, (slice_max_bytes > 0) ? " [SLICED]" : "");
    }

    rc = dst_stream_init(&dst, final_out, resolved_fmt, target_ch, adpcm_bits,
                         src.sample_rate, slice_max_bytes, dos83_mode, dsp,
                         replace_all ? *replace_all : 0);
    if (rc <= 0)
    {
        if (g_rpt_fp && rc == 0) fprintf(g_rpt_fp, "  [SKIP] Overwrite declined for '%s'\n", final_out);
        src_stream_close(&src);
        return (rc == 0) ? 0 : -1;
    }

    if (dst_write_frame16(&dst, src.src_channels, first_l, first_r) > 0)
    {
        while (src_next_frame16(&src, &l_smp, &r_smp))
        {
            if (dst_write_frame16(&dst, src.src_channels, l_smp, r_smp) <= 0) break;
        }
    }

    if (replace_all) *replace_all = dst.replace_all;
    dst_close_current_file(&dst);
    src_stream_close(&src);
    return 0;
}

//==============================================================================
// 6. Streaming Merge & Batch Engines (-merge, -mergename, -convallfiles)
//==============================================================================
static int comp_filenames(const void *pa, const void *pb)
{
    const char *sa = *(const char * const *)pa;
    const char *sb = *(const char * const *)pb;
    return _stricmp(sa, sb);
}

static int extract_slice_root(const char *filename, char *root_out, size_t root_sz,
                              char *ext_out, size_t ext_sz)
{
    int all_digits;
    const char *dot = strrchr(filename, '.');
    const char *underscore = NULL;
    const char *p;
    size_t name_len, root_len, k;

    if (!dot) return 0;
    if (_stricmp(dot, ".voc") != 0 && _stricmp(dot, ".wav") != 0) return 0;
    if (strstr(filename, "_merged.") != NULL || strstr(filename, "_MERGED.") != NULL) return 0;

    strncpy(ext_out, dot, ext_sz - 1);
    ext_out[ext_sz - 1] = '\0';

    name_len = (size_t)(dot - filename);
    for (k = 0; k < name_len; k++)
    {
        if (filename[k] == '_') underscore = filename + k;
    }

    if (underscore && underscore > filename)
    {
        p = underscore + 1;
        if (p < dot)
        {
            all_digits = 1;
            while (p < dot)
            {
                if (*p < '0' || *p > '9') { all_digits = 0; break; }
                p++;
            }
            if (all_digits)
            {
                root_len = (size_t)(underscore - filename);
                if (root_len >= root_sz) root_len = root_sz - 1;
                memcpy(root_out, filename, root_len);
                root_out[root_len] = '\0';
                return 1;
            }
        }
    }

    if (name_len >= 3 &&
        filename[name_len - 2] >= '0' && filename[name_len - 2] <= '9' &&
        filename[name_len - 1] >= '0' && filename[name_len - 1] <= '9')
    {
        root_len = name_len - 2;
        if (root_len >= root_sz) root_len = root_sz - 1;
        memcpy(root_out, filename, root_len);
        root_out[root_len] = '\0';
        return 1;
    }

    return 0;
}

static int matches_explicit_root(const char *filename, const char *root_prefix,
                                 char *ext_out, size_t ext_sz)
{
    const char *dot = strrchr(filename, '.');
    size_t prefix_len = strlen(root_prefix);

    if (!dot) return 0;
    if (_stricmp(dot, ".voc") != 0 && _stricmp(dot, ".wav") != 0) return 0;
    if (_strnicmp(filename, root_prefix, prefix_len) != 0) return 0;
    if ((size_t)(dot - filename) == prefix_len) return 0;
    if (strstr(filename, "_merged.") != NULL || strstr(filename, "_MERGED.") != NULL) return 0;

    strncpy(ext_out, dot, ext_sz - 1);
    ext_out[ext_sz - 1] = '\0';
    return 1;
}

int v2w_merge_list(const char **file_list, int file_count, const char *out_path,
                   int out_fmt, int adpcm_bits, unsigned long slice_max_bytes,
                   int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all)
{
    int i, first_l, first_r, resolved_fmt;
    int target_ch, dst_opened = 0, rc, l_smp, r_smp;
    char default_out[PATH_BUF_SIZE];
    char final_out[PATH_BUF_SIZE];
    char root[PATH_BUF_SIZE];
    char ext_tmp[SUFFIX_BUF_SIZE];
    const char *base_ref;
    const char *target_ext;

    audio_src_stream_t src;
    audio_dst_stream_t dst;

    if (file_count < 2)
    {
        fprintf(stderr, "Error: Need at least 2 files to merge\n");
        return -1;
    }

    printf("Merging %d audio files (streaming)...\n", file_count);
    if (g_rpt_fp) fprintf(g_rpt_fp, "[MERGE] Starting batch of %d files:\n", file_count);

    for (i = 0; i < file_count; i++)
    {
        if (!src_stream_open(&src, file_list[i]))
        {
            fprintf(stderr, "Skipping unreadable file: %s\n", file_list[i]);
            if (g_rpt_fp) fprintf(g_rpt_fp, "  [SKIP] Unreadable: '%s'\n", file_list[i]);
            continue;
        }
        if (!src_next_frame16(&src, &first_l, &first_r))
        {
            fprintf(stderr, "Skipping empty file: %s\n", file_list[i]);
            if (g_rpt_fp) fprintf(g_rpt_fp, "  [SKIP] Empty: '%s'\n", file_list[i]);
            src_stream_close(&src);
            continue;
        }

        if (!dst_opened)
        {
            base_ref = out_path;
            if (!base_ref)
            {
                if (extract_slice_root(file_list[0], root, sizeof(root), ext_tmp, sizeof(ext_tmp)))
                {
                    if (dos83_mode)
                        sprintf(default_out, "%.6sMR%s", root, ext_tmp);
                    else
                        sprintf(default_out, "%s_merged%s", root, ext_tmp);
                }
                else
                {
                    build_out_path(file_list[0], dos83_mode ? "_MRG.WAV" : "_merged.wav",
                                   default_out, sizeof(default_out));
                }
                base_ref = default_out;
            }

            resolved_fmt = resolve_output_format_and_path(file_list[0], base_ref, out_fmt,
                                                          src.in_kind, final_out, sizeof(final_out));
            if (!out_path)
            {
                target_ext = (resolved_fmt == OUT_FMT_VOC) ? ".voc" : ".wav";
                build_out_path(final_out, target_ext, final_out, sizeof(final_out));
            }
            if (dos83_mode && slice_max_bytes == 0)
            {
                enforce_dos83_filename(final_out, sizeof(final_out));
            }

            target_ch = resolve_target_channels(src.src_channels, dsp);
            rc = dst_stream_init(&dst, final_out, resolved_fmt, target_ch, adpcm_bits,
                                 src.sample_rate, slice_max_bytes, dos83_mode, dsp,
                                 replace_all ? *replace_all : 0);
            if (rc <= 0)
            {
                if (g_rpt_fp && rc == 0) fprintf(g_rpt_fp, "  [SKIP] Overwrite declined for '%s'\n", final_out);
                src_stream_close(&src);
                return (rc == 0) ? 0 : -1;
            }
            dst_opened = 1;
        }

        printf("  [%d/%d] %s (%ld Hz, %d-ch)\n", i + 1, file_count, file_list[i],
               src.sample_rate, src.src_channels);
        if (g_rpt_fp)
        {
            fprintf(g_rpt_fp, "  [IN ] #%02d '%s' (%ld Hz, %d-ch, %d-bit)\n",
                    i + 1, file_list[i], src.sample_rate, src.src_channels, src.src_bits);
        }

        if (dst_write_frame16(&dst, src.src_channels, first_l, first_r) <= 0)
        {
            src_stream_close(&src);
            break;
        }
        while (src_next_frame16(&src, &l_smp, &r_smp))
        {
            if (dst_write_frame16(&dst, src.src_channels, l_smp, r_smp) <= 0) break;
        }
        src_stream_close(&src);
    }

    if (!dst_opened)
    {
        fprintf(stderr, "Error: No valid audio files found to merge\n");
        return -1;
    }

    if (replace_all) *replace_all = dst.replace_all;
    dst_close_current_file(&dst);
    return 0;
}

int v2w_merge_directory(const char *root_prefix, const char *out_path,
                        int out_fmt, int adpcm_bits, unsigned long slice_max_bytes,
                        int dos83_mode, const v2w_dsp_opts_t *dsp, int *replace_all)
{
    int used[MAX_MERGE_FILES];
    int total_found = 0, i, j, matched, batch_cnt;
    char *all_files[MAX_MERGE_FILES];
    char r_buf[PATH_BUF_SIZE], e_buf[SUFFIX_BUF_SIZE];
    char root_a[PATH_BUF_SIZE], ext_a[SUFFIX_BUF_SIZE];
    char root_b[PATH_BUF_SIZE], ext_b[SUFFIX_BUF_SIZE];
    char auto_out[PATH_BUF_SIZE];
    const char *batch[MAX_MERGE_FILES];
    const char *group_out;
    const char *out_ext;

#ifdef __WATCOMC__
    struct find_t fd;
    unsigned rc;
#elif defined(_WIN32)
    struct _finddata_t fd;
    intptr_t hFind;
#else
    DIR *dir;
    struct dirent *ent;
#endif

    memset(used, 0, sizeof(used));

#ifdef __WATCOMC__
    rc = _dos_findfirst("*.*", _A_NORMAL | _A_ARCH | _A_RDONLY, &fd);
    while (rc == 0 && total_found < MAX_MERGE_FILES)
    {
        matched = root_prefix
            ? matches_explicit_root(fd.name, root_prefix, e_buf, sizeof(e_buf))
            : extract_slice_root(fd.name, r_buf, sizeof(r_buf), e_buf, sizeof(e_buf));
        if (matched) all_files[total_found++] = _strdup(fd.name);
        rc = _dos_findnext(&fd);
    }
    _dos_findclose(&fd);
#elif defined(_WIN32)
    hFind = _findfirst("*.*", &fd);
    if (hFind != -1)
    {
        do
        {
            if (!(fd.attrib & _A_SUBDIR) && total_found < MAX_MERGE_FILES)
            {
                matched = root_prefix
                    ? matches_explicit_root(fd.name, root_prefix, e_buf, sizeof(e_buf))
                    : extract_slice_root(fd.name, r_buf, sizeof(r_buf), e_buf, sizeof(e_buf));
                if (matched) all_files[total_found++] = _strdup(fd.name);
            }
        } while (_findnext(hFind, &fd) == 0);
        _findclose(hFind);
    }
#else
    dir = opendir(".");
    if (dir)
    {
        while ((ent = readdir(dir)) != NULL && total_found < MAX_MERGE_FILES)
        {
            matched = root_prefix
                ? matches_explicit_root(ent->d_name, root_prefix, e_buf, sizeof(e_buf))
                : extract_slice_root(ent->d_name, r_buf, sizeof(r_buf), e_buf, sizeof(e_buf));
            if (matched) all_files[total_found++] = _strdup(ent->d_name);
        }
        closedir(dir);
    }
#endif

    if (total_found == 0)
    {
        fprintf(stderr, "No matching slice files (*_00.voc / *00.wav) found in current folder.\n");
        if (g_rpt_fp) fprintf(g_rpt_fp, "[MERGE-DIR] No matching slice files found.\n");
        return -1;
    }

    qsort(all_files, (size_t)total_found, sizeof(char *), comp_filenames);

    for (i = 0; i < total_found; i++)
    {
        if (used[i]) continue;

        if (root_prefix)
        {
            strcpy(root_a, root_prefix);
            matches_explicit_root(all_files[i], root_prefix, ext_a, sizeof(ext_a));
        }
        else
        {
            extract_slice_root(all_files[i], root_a, sizeof(root_a), ext_a, sizeof(ext_a));
        }

        batch_cnt = 0;
        batch[batch_cnt++] = all_files[i];
        used[i] = 1;

        for (j = i + 1; j < total_found; j++)
        {
            if (!used[j])
            {
                if (root_prefix)
                {
                    strcpy(root_b, root_prefix);
                    matches_explicit_root(all_files[j], root_prefix, ext_b, sizeof(ext_b));
                }
                else
                {
                    extract_slice_root(all_files[j], root_b, sizeof(root_b), ext_b, sizeof(ext_b));
                }
                if (_stricmp(root_a, root_b) == 0 && _stricmp(ext_a, ext_b) == 0)
                {
                    batch[batch_cnt++] = all_files[j];
                    used[j] = 1;
                }
            }
        }

        if (batch_cnt >= 2)
        {
            group_out = out_path;
            if (!group_out)
            {
                out_ext = (out_fmt == OUT_FMT_VOC) ? ".voc"
                        : (out_fmt == OUT_FMT_PCMWAV || out_fmt == OUT_FMT_ADPCM) ? ".wav"
                        : ext_a;
                if (dos83_mode)
                    sprintf(auto_out, "%.6sMR%s", root_a, out_ext);
                else
                    sprintf(auto_out, "%s_merged%s", root_a, out_ext);
                group_out = auto_out;
            }
            printf("\nFound group '%s*%s' (%d files):\n", root_a, ext_a, batch_cnt);
            v2w_merge_list(batch, batch_cnt, group_out, out_fmt, adpcm_bits,
                           slice_max_bytes, dos83_mode, dsp, replace_all);
        }
        else
        {
            printf("Skipping single file '%s' (need at least 2 files to merge)\n", all_files[i]);
        }
    }

    for (i = 0; i < total_found; i++) free(all_files[i]);
    return 0;
}

static void ensure_output_dir(const char *dir_path)
{
    if (!dir_path || !*dir_path) return;
#if defined(__WATCOMC__) || defined(_WIN32)
    _mkdir(dir_path);
#else
    mkdir(dir_path, 0755);
#endif
}

static void join_dir_and_file(const char *dir_path, const char *filename,
                              char *out_buf, size_t buf_sz)
{
    const char *slash1 = strrchr(filename, '\\');
    const char *slash2 = strrchr(filename, '/');
    const char *last_slash = (slash1 > slash2) ? slash1 : slash2;
    const char *base_name = last_slash ? (last_slash + 1) : filename;
    size_t dlen;

    if (!dir_path || !*dir_path)
    {
        strncpy(out_buf, base_name, buf_sz - 1);
        out_buf[buf_sz - 1] = '\0';
        return;
    }

    dlen = strlen(dir_path);
    if (dir_path[dlen - 1] == '\\' || dir_path[dlen - 1] == '/')
        sprintf(out_buf, "%s%s", dir_path, base_name);
    else
        sprintf(out_buf, "%s\\%s", dir_path, base_name);
}

int v2w_convert_all_files(const char *out_dir, int out_fmt, int adpcm_bits,
                          unsigned long slice_max_bytes, int dos83_mode,
                          const v2w_dsp_opts_t *dsp, int *replace_all)
{
    int i, rc;
    int total_found = 0, ok_cnt = 0, err_cnt = 0;
    char *all_files[MAX_MERGE_FILES];
    char target_dir[PATH_BUF_SIZE];
    char dst_template[PATH_BUF_SIZE];
    char auto_name[PATH_BUF_SIZE];
    const char *dot;
    const char *out_ext;


#ifdef __WATCOMC__
    struct find_t fd;
    unsigned frc;
#elif defined(_WIN32)
    struct _finddata_t fd;
    intptr_t hFind;
#else
    DIR *dir;
    struct dirent *ent;
#endif

    if (out_dir && *out_dir)
    {
        strncpy(target_dir, out_dir, sizeof(target_dir) - 1);
        target_dir[sizeof(target_dir) - 1] = '\0';
    }
    else
    {
        strcpy(target_dir, DEFAULT_CONV_DIR);
    }

    if (dos83_mode)
    {
        enforce_dos83_filename(target_dir, sizeof(target_dir));
    }

    ensure_output_dir(target_dir);

#ifdef __WATCOMC__
    frc = _dos_findfirst("*.*", _A_NORMAL | _A_ARCH | _A_RDONLY, &fd);
    while (frc == 0 && total_found < MAX_MERGE_FILES)
    {
        dot = strrchr(fd.name, '.');
        if (dot && (_stricmp(dot, ".voc") == 0 || _stricmp(dot, ".wav") == 0))
        {
            all_files[total_found++] = _strdup(fd.name);
        }
        frc = _dos_findnext(&fd);
    }
    _dos_findclose(&fd);
#elif defined(_WIN32)
    hFind = _findfirst("*.*", &fd);
    if (hFind != -1)
    {
        do
        {
            if (!(fd.attrib & _A_SUBDIR) && total_found < MAX_MERGE_FILES)
            {
                dot = strrchr(fd.name, '.');
                if (dot && (_stricmp(dot, ".voc") == 0 || _stricmp(dot, ".wav") == 0))
                {
                    all_files[total_found++] = _strdup(fd.name);
                }
            }
        } while (_findnext(hFind, &fd) == 0);
        _findclose(hFind);
    }
#else
    dir = opendir(".");
    if (dir)
    {
        while ((ent = readdir(dir)) != NULL && total_found < MAX_MERGE_FILES)
        {
            dot = strrchr(ent->d_name, '.');
            if (dot && (_stricmp(dot, ".voc") == 0 || _stricmp(dot, ".wav") == 0))
            {
                all_files[total_found++] = _strdup(ent->d_name);
            }
        }
        closedir(dir);
    }
#endif

    if (total_found == 0)
    {
        fprintf(stderr, "No .VOC or .WAV files found in current directory.\n");
        if (g_rpt_fp) fprintf(g_rpt_fp, "[CONVALL] No .VOC or .WAV files found.\n");
        return -1;
    }

    qsort(all_files, (size_t)total_found, sizeof(char *), comp_filenames);

    printf("Batch converting %d files -> %s\\ ...\n", total_found, target_dir);
    if (g_rpt_fp)
    {
        fprintf(g_rpt_fp, "[CONVALL] Found %d audio files -> output folder '%s\\'\n\n",
                total_found, target_dir);
    }

    for (i = 0; i < total_found; i++)
    {
        join_dir_and_file(target_dir, all_files[i], dst_template, sizeof(dst_template));

        if (out_fmt != OUT_FMT_AUTO)
        {
            out_ext = (out_fmt == OUT_FMT_VOC) ? ".voc" : ".wav";
            build_out_path(dst_template, out_ext, dst_template, sizeof(dst_template));
            rc = v2w_convert_single(all_files[i], dst_template, out_fmt, adpcm_bits,
                                    slice_max_bytes, dos83_mode, dsp, replace_all);
        }
        else
        {
            dot = strrchr(all_files[i], '.');
            out_ext = (dot && _stricmp(dot, ".voc") == 0) ? ".wav" : ".voc";
            build_out_path(dst_template, out_ext, auto_name, sizeof(auto_name));
            rc = v2w_convert_single(all_files[i], auto_name, out_fmt, adpcm_bits,
                                    slice_max_bytes, dos83_mode, dsp, replace_all);
        }

        if (rc == 0) ok_cnt++;
        else         err_cnt++;
    }

    printf("\n[CONVALL] Finished! Processed: %d, Errors: %d | Output folder: %s\\\n",
           ok_cnt, err_cnt, target_dir);
    if (g_rpt_fp)
    {
        fprintf(g_rpt_fp, "\n[CONVALL] Summary: Processed = %d, Errors = %d | Folder: %s\\\n",
                ok_cnt, err_cnt, target_dir);
    }

    for (i = 0; i < total_found; i++) free(all_files[i]);
    return (err_cnt > 0 && ok_cnt == 0) ? -1 : 0;
}

//==============================================================================
// 7. Screen Printing & Readme Export
//==============================================================================
#if defined(__WATCOMC__)
#include <i86.h>
#include <conio.h>
#elif defined(_WIN32)
#include <windows.h>
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#endif

static const char * const v2w_help_lines[] =
{
    "VOC2WAV Utility by Darkcrafter07",
    "Streaming VOC <-> PCM WAV <-> 2/3/4/5-Bit DVI IMA ADPCM Converter & Slicer",
    "",
    "Usage:",
    "  VOC2WAV <in> [out] [-outadpcmwav [2..5] | -outpcmvoc | -outpcmwav]",
    "          [-conv2stereo <0..8> | -conv2mono <0..8>] [-conv2monoinv <0|1>]",
    "          [-invertsound] [-slice <bytes>] [-dos83 | -lfn] [-convtofolder [d]]",
    "  VOC2WAV -convallfiles [-out...] [-convtofolder [dir]] [-slice <N>] [-replace]",
    "  VOC2WAV -merge [root] [out] [-out...] [-slice <N>] [-dos83] [-replace]",
    "  VOC2WAV -mergename <f1> <f2> ... [out] [-out...] [-replace]",
    "  VOC2WAV -dumpreadme [-replace]",
    "",
    "Output Format Options:",
    "  -outadpcmwav [2..5] : Encode to DVI/IMA ADPCM WAV (2/3/4/5-bit; default 4)",
    "  -outpcmvoc          : Decode/save as Creative .VOC (8-bit Mono/Stereo PCM)",
    "  -outpcmwav          : Decode/save as RIFF .WAV (8-bit Mono/Stereo PCM)",
    "",
    "DSP, Stereo & Mono Channel Options:",
    "  -invertsound        : Invert phase of final output audio",
    "  -conv2stereo <0..8> : Convert Mono/Stereo to Stereo with L/R balance:",
    "                        0=100/100, 1=L-25%, 2=L-50%, 3=L-75%, 4=L-mute,",
    "                        5=R-25%, 6=R-50%, 7=R-75%, 8=R-mute",
    "  -conv2mono <0..8>   : Mix Stereo to Mono with same L/R presets (0..8)",
    "  -conv2monoinv <0|1> : Invert Left (0) or Right (1) ch. before mono mix",
    "",
    "Batch, Slicing, Naming, Merging & File Options:",
    "  -lfn                : Long slice names with '_' (track_00.wav, Win/Unix)",
    "  -dos83              : Strict 8.3 slice names without '_' (TRACK00.WAV, DOS)",
    "  -convallfiles       : Batch-convert all .VOC/.WAV files in current folder",
    "  -convtofolder [dir] : Output directory for batch/single (default: V2WCONV)",
    "  -slice <bytes>      : Split output into valid files <= <bytes>",
    "  -replace            : Overwrite existing output files without prompting",
    "  -merge [root]       : Auto-merge *_00.* or *00.* slice groups in folder",
    "  -mergename ...      : Merge listed files (comma or space separated)",
    "  -dumpreadme         : Save this documentation to V2WREAD.TXT",
    "",
    "Supported Input Containers (Auto-Detected):",
    "  - Creative Voice (.VOC): 8/16-bit Mono/Stereo PCM, loops (0x06/0x07), v1.20",
    "  - Microsoft RIFF (.WAV): 8/16-bit Mono/Stereo PCM & 2/3/4/5-bit IMA ADPCM",
    "",
    "Examples:",
    "  VOC2WAV ground.voc -outadpcmwav ground.wav",
    "  VOC2WAV mono.voc stereo.wav -outpcmwav -conv2stereo 2",
    "  VOC2WAV stereo.wav vocalcut.wav -outpcmwav -conv2mono 0 -conv2monoinv 1",
    "  VOC2WAV -convallfiles -outadpcmwav 3 -replace",
    "  VOC2WAV bigtrack.voc part.wav -outadpcmwav 4 -slice 65536 -dos83",
    "  VOC2WAV -dumpreadme"
};

static int dump_readme_file(int *replace_all)
{
    int i, total_lines;
    FILE *fp;

    if (!confirm_overwrite_file(README_FILENAME, replace_all))
        return 0;

    fp = fopen(README_FILENAME, "wt");
    if (!fp)
    {
        fprintf(stderr, "Error: Cannot create '%s': %s\n", README_FILENAME, strerror(errno));
        return -1;
    }

    total_lines = (int)(sizeof(v2w_help_lines) / sizeof(v2w_help_lines[0]));
    for (i = 0; i < total_lines; i++)
    {
        fprintf(fp, "%s\n", v2w_help_lines[i]);
    }

    fclose(fp);
    printf("Documentation saved -> %s\n", README_FILENAME);
    return 0;
}

static int print_usage(const char *prog)
{
    int c1, c2, ch, h, r, ext;
    int total_lines, page_rows, max_top;
    int top = 0, left = 0, max_left = 0, max_line_len = 0, redraw = 1;
    int scr_cols = 80, run_prompt = 0, len, vis_len;
    const char *line_str;
    const char *sub_str;
#if defined(__WATCOMC__)
    union REGS regs;
#if defined(__386__)
    unsigned short *vram;
#else
    unsigned short far *vram;
#endif
    int scr_rows, c;
    char status_bar[128];
    unsigned short attr;
    unsigned char ch_out;
#elif defined(_WIN32)
    HANDLE hOut;
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    COORD origin;
    DWORD written, cell_cnt;
    WORD base_attr;
    char status_bar[128];
#else
    struct termios oldt, newt;
    struct winsize ws;
    char status_bar[128];
#endif
    total_lines = (int)(sizeof(v2w_help_lines) / sizeof(v2w_help_lines[0]));
    page_rows = 22;

    for (r = 0; r < total_lines; r++)
    {
        len = (int)strlen(v2w_help_lines[r]);
        if (len > max_line_len)
        {
            max_line_len = len;
        }
    }

    (void)prog;
    (void)c1;
    (void)c2;
    (void)h;
    (void)vis_len;
    (void)sub_str;

#if defined(__WATCOMC__)
    {
        unsigned short vseg;
        int vid_mode;

        // Query active video mode and columns via BIOS INT 10h AH=0Fh
        memset(&regs, 0, sizeof(regs));
        regs.h.ah = 0x0F;
        int386(0x10, &regs, &regs);
        vid_mode = (int)(regs.h.al & 0x7F);
        scr_cols = (regs.h.ah >= 40 && regs.h.ah <= 132) ? (int)regs.h.ah : 80;

        // Query screen rows via BIOS INT 10h AX=1130h (EGA/VGA font info)
        memset(&regs, 0, sizeof(regs));
        regs.w.ax = 0x1130;
        regs.h.bh = 0x00;
        int386(0x10, &regs, &regs);
        scr_rows = (regs.h.dl >= 10 && regs.h.dl <= 60) ? ((int)regs.h.dl + 1) : 25;

        // Select monochrome (0xB000) or color (0xB800) text VRAM base
        vseg = (vid_mode == 0x07) ? 0xB000U : 0xB800U;
#if defined(__386__)
        vram = (unsigned short *)((unsigned long)vseg << 4);
#else
        vram = (unsigned short far *)MK_FP(vseg, 0x0000);
#endif

        page_rows = scr_rows - 2;
        max_top   = (total_lines > page_rows) ? (total_lines - page_rows) : 0;
        max_left  = (max_line_len > scr_cols) ? (max_line_len - scr_cols) : 0;

        while (1)
        {
            if (redraw)
            {
                sprintf(status_bar, " VOC2WAV Utility by Darkcrafter07  |  Help & CLI Reference");
                len = (int)strlen(status_bar);
                for (c = 0; c < scr_cols; c++)
                {
                    ch_out = (c < len) ? (unsigned char)status_bar[c] : ' ';
                    vram[c] = (unsigned short)(0x1F00U | ch_out);
                }
                for (r = 0; r < page_rows; r++)
                {
                    line_str = ((top + r) < total_lines) ? (const char *)v2w_help_lines[top + r] : "";
                    len = (int)strlen(line_str);
                    attr = 0x0700U;
                    if (len > 0 && line_str[len - 1] == ':')
                    {
                        attr = 0x0E00U;
                    }
                    sub_str = (left < len) ? (line_str + left) : "";
                    vis_len = (int)strlen(sub_str);
                    for (c = 0; c < scr_cols; c++)
                    {
                        ch_out = (c < vis_len) ? (unsigned char)sub_str[c] : ' ';
                        vram[(r + 1) * scr_cols + c] = (unsigned short)(attr | ch_out);
                    }
                }
                sprintf(status_bar, " [Arrows/PgUp/PgDn/Home/End] L:%d-%d/%d C:%d | [Enter] Cmd | [Esc/Q] Exit",
                        top + 1, (top + page_rows < total_lines) ? (top + page_rows) : total_lines,
                        total_lines, left + 1);
                len = (int)strlen(status_bar);
                for (c = 0; c < scr_cols; c++)
                {
                    ch_out = (c < len) ? (unsigned char)status_bar[c] : ' ';
                    vram[(scr_rows - 1) * scr_cols + c] = (unsigned short)(0x7000U | ch_out);
                }
                redraw = 0;
            }
            ch = getch();
            // ---=== SCROLL BLOCK 1 - START
            if (ch == 0 || ch == 0xE0)
            {
                ext = getch();
                if (ext == 72 && top > 0)
                {
                    top--;
                    redraw = 1;
                }
                else if (ext == 80 && top < max_top)
                {
                    top++;
                    redraw = 1;
                }
                else if (ext == 75 && left > 0)
                {
                    left -= 4;
                    if (left < 0)
                    {
                        left = 0;
                    }
                    redraw = 1;
                }
                else if (ext == 77 && left < max_left)
                {
                    left += 4;
                    if (left > max_left)
                    {
                        left = max_left;
                    }
                    redraw = 1;
                }
                else if (ext == 73 && top > 0)
                {
                    top -= page_rows;
                    if (top < 0)
                    {
                        top = 0;
                    }
                    redraw = 1;
                }
                else if (ext == 81 && top < max_top)
                {
                    top += page_rows;
                    if (top > max_top)
                    {
                        top = max_top;
                    }
                    redraw = 1;
                }
                else if (ext == 71 && (top > 0 || left > 0))
                {
                    top = 0;
                    left = 0;
                    redraw = 1;
                }
                else if (ext == 79 && top < max_top)
                {
                    top = max_top;
                    redraw = 1;
                }
            }
            // ---=== SCROLL BLOCK 1 - FINISH
            else if (ch == 13 || ch == 10)
            {
                run_prompt = 1;
                break;
            }
            else if (ch == 27 || ch == 'q' || ch == 'Q')
            {
                break;
            }
        }
        memset(&regs, 0, sizeof(regs));
        regs.w.ax = 0x0600;
        regs.h.bh = 0x07;
        regs.w.cx = 0x0000;
        regs.h.dh = (unsigned char)(scr_rows - 1);
        regs.h.dl = (unsigned char)(scr_cols - 1);
        int386(0x10, &regs, &regs);

        memset(&regs, 0, sizeof(regs));
        regs.h.ah = 0x02;
        regs.h.bh = 0x00;
        regs.w.dx = 0x0000;
        int386(0x10, &regs, &regs);
    }
#elif defined(_WIN32)
    {
        hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        origin.X = 0;
        origin.Y = 0;
        base_attr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;

        if (GetConsoleScreenBufferInfo(hOut, &csbi))
        {
            base_attr = csbi.wAttributes;
            h = (int)(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
            if (h >= 8)
            {
                page_rows = h - 2;
            }
            if (csbi.dwSize.X >= 40)
            {
                scr_cols = (int)csbi.dwSize.X - 1;
            }
        }
        max_top  = (total_lines > page_rows) ? (total_lines - page_rows) : 0;
        max_left = (max_line_len > scr_cols) ? (max_line_len - scr_cols) : 0;

        while (1)
        {
            if (redraw)
            {
                if (GetConsoleScreenBufferInfo(hOut, &csbi))
                {
                    cell_cnt = (DWORD)csbi.dwSize.X * (DWORD)(page_rows + 2);
                    FillConsoleOutputCharacterA(hOut, ' ', cell_cnt, origin, &written);
                    FillConsoleOutputAttribute(hOut, base_attr, cell_cnt, origin, &written);
                    SetConsoleCursorPosition(hOut, origin);
                }

                SetConsoleTextAttribute(hOut, BACKGROUND_BLUE | FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
                printf("%-*.*s\n", scr_cols, scr_cols, " VOC2WAV Utility by Darkcrafter07  |  Help & CLI Reference");

                for (r = 0; r < page_rows; r++)
                {
                    line_str = ((top + r) < total_lines) ? (const char *)v2w_help_lines[top + r] : "";
                    len = (int)strlen(line_str);

                    if (len > 0 && line_str[len - 1] == ':')
                    {
                        SetConsoleTextAttribute(hOut, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
                    }
                    else
                    {
                        SetConsoleTextAttribute(hOut, base_attr);
                    }

                    sub_str = (left < len) ? (line_str + left) : "";
                    printf("%.*s\n", scr_cols, sub_str);
                }

                sprintf(status_bar, " [Arrows/PgUp/PgDn/Home/End] L:%d-%d/%d C:%d | [Enter] Cmd | [Esc/Q] Exit",
                        top + 1, (top + page_rows < total_lines) ? (top + page_rows) : total_lines,
                        total_lines, left + 1);
                SetConsoleTextAttribute(hOut, BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE);
                printf("%-*.*s", scr_cols, scr_cols, status_bar);
                SetConsoleTextAttribute(hOut, base_attr);

                redraw = 0;
            }

            ch = _getch();
            // ---=== SCROLL BLOCK 2 - START
            if (ch == 0 || ch == 0xE0)
            {
                ext = _getch();
                if (ext == 72 && top > 0)
                {
                    top--;
                    redraw = 1;
                }
                else if (ext == 80 && top < max_top)
                {
                    top++;
                    redraw = 1;
                }
                else if (ext == 75 && left > 0)
                {
                    left -= 4;
                    if (left < 0)
                    {
                        left = 0;
                    }
                    redraw = 1;
                }
                else if (ext == 77 && left < max_left)
                {
                    left += 4;
                    if (left > max_left)
                    {
                        left = max_left;
                    }
                    redraw = 1;
                }
                else if (ext == 73 && top > 0)
                {
                    top -= page_rows;
                    if (top < 0)
                    {
                        top = 0;
                    }
                    redraw = 1;
                }
                else if (ext == 81 && top < max_top)
                {
                    top += page_rows;
                    if (top > max_top)
                    {
                        top = max_top;
                    }
                    redraw = 1;
                }
                else if (ext == 71 && (top > 0 || left > 0))
                {
                    top = 0;
                    left = 0;
                    redraw = 1;
                }
                else if (ext == 79 && top < max_top)
                {
                    top = max_top;
                    redraw = 1;
                }
            }
            // ---=== SCROLL BLOCK 2 - FINISH
            else if (ch == 13 || ch == 10)
            {
                run_prompt = 1;
                break;
            }
            else if (ch == 27 || ch == 'q' || ch == 'Q')
            {
                break;
            }
        }

        if (GetConsoleScreenBufferInfo(hOut, &csbi))
        {
            cell_cnt = (DWORD)csbi.dwSize.X * (DWORD)(page_rows + 2);
            FillConsoleOutputCharacterA(hOut, ' ', cell_cnt, origin, &written);
            FillConsoleOutputAttribute(hOut, base_attr, cell_cnt, origin, &written);
            SetConsoleCursorPosition(hOut, origin);
        }
    }
#else
    {
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0)
        {
            if (ws.ws_row >= 8)
            {
                page_rows = (int)ws.ws_row - 2;
            }
            if (ws.ws_col >= 40)
            {
                scr_cols = (int)ws.ws_col - 1;
            }
        }
        max_top  = (total_lines > page_rows) ? (total_lines - page_rows) : 0;
        max_left = (max_line_len > scr_cols) ? (max_line_len - scr_cols) : 0;

        tcgetattr(STDIN_FILENO, &oldt);
        newt = oldt;
        newt.c_lflag &= ~(ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);

        while (1)
        {
            if (redraw)
            {
                printf("\033[2J\033[H");
                printf("\033[7m%-*.*s\033[0m\n", scr_cols, scr_cols,
                       " VOC2WAV Utility by Darkcrafter07  |  Help & CLI Reference");

                for (r = 0; r < page_rows; r++)
                {
                    line_str = ((top + r) < total_lines) ? (const char *)v2w_help_lines[top + r] : "";
                    len = (int)strlen(line_str);
                    sub_str = (left < len) ? (line_str + left) : "";

                    if (len > 0 && line_str[len - 1] == ':')
                    {
                        printf("\033[1;33m%.*s\033[0m\n", scr_cols, sub_str);
                    }
                    else
                    {
                        printf("%.*s\n", scr_cols, sub_str);
                    }
                }

                sprintf(status_bar, " [Arrows/PgUp/PgDn/Home/End] L:%d-%d/%d C:%d | [Enter] Cmd | [Esc/Q] Exit",
                        top + 1, (top + page_rows < total_lines) ? (top + page_rows) : total_lines,
                        total_lines, left + 1);
                printf("\033[7m%-*.*s\033[0m", scr_cols, scr_cols, status_bar);
                fflush(stdout);
                redraw = 0;
            }

            ch = getchar();
            if (ch == 27)
            {
                c1 = getchar();
                // ---=== SCROLL BLOCK 4 - START
                if (c1 == '[')
                {
                    c2 = getchar();
                    if (c2 == 'A' && top > 0)
                    {
                        top--;
                        redraw = 1;
                    }
                    else if (c2 == 'B' && top < max_top)
                    {
                        top++;
                        redraw = 1;
                    }
                    else if (c2 == 'D' && left > 0)
                    {
                        left -= 4;
                        if (left < 0)
                        {
                            left = 0;
                        }
                        redraw = 1;
                    }
                    else if (c2 == 'C' && left < max_left)
                    {
                        left += 4;
                        if (left > max_left)
                        {
                            left = max_left;
                        }
                        redraw = 1;
                    }
                    else if (c2 == '5')
                    {
                        getchar();
                        if (top > 0)
                        {
                            top -= page_rows;
                            if (top < 0)
                            {
                                top = 0;
                            }
                            redraw = 1;
                        }
                    }
                    else if (c2 == '6')
                    {
                        getchar();
                        if (top < max_top)
                        {
                            top += page_rows;
                            if (top > max_top)
                            {
                                top = max_top;
                            }
                            redraw = 1;
                        }
                    }
                    else if (c2 == 'H' && (top > 0 || left > 0))
                    {
                        top = 0;
                        left = 0;
                        redraw = 1;
                    }
                    else if (c2 == 'F' && top < max_top)
                    {
                        top = max_top;
                        redraw = 1;
                    }
                }
                // ---=== SCROLL BLOCK 4 - FINISH
                else
                {
                    break;
                }
            }
            else if (ch == 13 || ch == 10)
            {
                run_prompt = 1;
                break;
            }
            else if (ch == 'q' || ch == 'Q')
            {
                break;
            }
        }

        tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
        printf("\033[2J\033[H");
    }
#endif

    return run_prompt;
}

//==============================================================================
// 8. The main program entry point
//==============================================================================
static int run_cli(int argc, char **argv)
{
    int i, rc, val;
    int out_fmt = OUT_FMT_AUTO;
    int adpcm_bits = 4;
    int replace_all = 0;
    int merge_mode = 0;
    int mergename_mode = 0;
    int merge_list_cnt = 0;
    int conv_all_mode = 0;
    int dump_readme = 0;
#ifdef __WATCOMC__
    int dos83_mode = 1; // Default ON in DOS so sliced files never collide
#else
    int dos83_mode = 0; // Default OFF (LFN) on Win32 / POSIX
#endif
    char bch;
    char *in_file = NULL;
    char *out_file = NULL;
    char *merge_root = NULL;
    char *conv_to_folder = NULL;
    char *merge_list[MAX_MERGE_FILES];
    char *arg, *nxt, *item, *explicit_out;
    char single_in_dir[PATH_BUF_SIZE];
    char target_dir[PATH_BUF_SIZE];
    const char *ext_auto;
    const char *dot_in;
    unsigned long slice_max_bytes = 0;
    size_t len;
    v2w_dsp_opts_t dsp;

    memset(&dsp, 0, sizeof(dsp));
    dsp.ch_mode        = CH_MODE_KEEP;
    dsp.balance_preset = 0;
    dsp.mono_inv_ch    = -1;
    dsp.invert_final   = 0;

    for (i = 1; i < argc; i++)
    {
        arg = argv[i];
        if (_stricmp(arg, "-replace") == 0 || _stricmp(arg, "/replace") == 0)
        {
            replace_all = 1;
        }
        else if (_stricmp(arg, "-dos83") == 0 || _stricmp(arg, "/dos83") == 0)
        {
            dos83_mode = 1;
        }
        else if (_stricmp(arg, "-lfn") == 0 || _stricmp(arg, "/lfn") == 0)
        {
            dos83_mode = 0;
        }
        else if (_stricmp(arg, "-invertsound") == 0 || _stricmp(arg, "/invertsound") == 0)
        {
            dsp.invert_final = 1;
        }
        else if (_strnicmp(arg, "-conv2stereo", 12) == 0 || _strnicmp(arg, "/conv2stereo", 12) == 0)
        {
            bch = *(arg + 12);
            dsp.ch_mode = CH_MODE_TO_STEREO;
            dsp.balance_preset = 0;
            if (bch == '\0' && (i + 1) < argc)
            {
                nxt = argv[i + 1];
                if (strlen(nxt) == 1 && *nxt >= '0' && *nxt <= '8')
                {
                    bch = *nxt;
                    i++;
                }
            }
            if (bch >= '0' && bch <= '8') dsp.balance_preset = bch - '0';
        }
        else if (_strnicmp(arg, "-conv2monoinv", 13) == 0 || _strnicmp(arg, "/conv2monoinv", 13) == 0 ||
                 _strnicmp(arg, "-covn2monoinv", 13) == 0 || _strnicmp(arg, "/covn2monoinv", 13) == 0)
        {
            bch = *(arg + 13);
            if (dsp.ch_mode == CH_MODE_KEEP) dsp.ch_mode = CH_MODE_TO_MONO;
            dsp.mono_inv_ch = 0;
            if (bch == '\0' && (i + 1) < argc)
            {
                nxt = argv[i + 1];
                if (strlen(nxt) == 1 && (*nxt == '0' || *nxt == '1'))
                {
                    bch = *nxt;
                    i++;
                }
            }
            if (bch == '0' || bch == '1') dsp.mono_inv_ch = bch - '0';
        }
        else if (_strnicmp(arg, "-conv2mono", 10) == 0 || _strnicmp(arg, "/conv2mono", 10) == 0)
        {
            bch = *(arg + 10);
            dsp.ch_mode = CH_MODE_TO_MONO;
            dsp.balance_preset = 0;
            if (bch == '\0' && (i + 1) < argc)
            {
                nxt = argv[i + 1];
                if (strlen(nxt) == 1 && *nxt >= '0' && *nxt <= '8')
                {
                    bch = *nxt;
                    i++;
                }
            }
            if (bch >= '0' && bch <= '8') dsp.balance_preset = bch - '0';
        }
        else if (_stricmp(arg, "-convallfiles") == 0 || _stricmp(arg, "/convallfiles") == 0)
        {
            conv_all_mode = 1;
        }
        else if (_stricmp(arg, "-dumpreadme") == 0 || _stricmp(arg, "/dumpreadme") == 0)
        {
            dump_readme = 1;
        }
        else if (_strnicmp(arg, "-convtofolder:", 14) == 0 || _strnicmp(arg, "/convtofolder:", 14) == 0)
        {
            conv_to_folder = arg + 14;
        }
        else if (_stricmp(arg, "-convtofolder") == 0 || _stricmp(arg, "/convtofolder") == 0)
        {
            if ((i + 1) < argc && *argv[i + 1] != '-' && *argv[i + 1] != '/')
            {
                conv_to_folder = argv[++i];
            }
            else
            {
                conv_to_folder = DEFAULT_CONV_DIR;
            }
        }
        else if (_strnicmp(arg, "-outadpcmwav", 12) == 0 || _strnicmp(arg, "/outadpcmwav", 12) == 0 ||
                 _strnicmp(arg, "-resultadpcm", 12) == 0 || _strnicmp(arg, "/resultadpcm", 12) == 0)
        {
            bch = *(arg + 12);
            out_fmt = OUT_FMT_ADPCM;
            if (bch == '\0' && (i + 1) < argc)
            {
                nxt = argv[i + 1];
                if (strlen(nxt) == 1 && *nxt >= '2' && *nxt <= '5')
                {
                    bch = *nxt;
                    i++;
                }
            }
            if (bch >= '2' && bch <= '5') adpcm_bits = bch - '0';
            else                          adpcm_bits = 4;
        }
        else if (_stricmp(arg, "-outpcmwav") == 0 || _stricmp(arg, "/outpcmwav") == 0 ||
                 _stricmp(arg, "-resultpcmwav") == 0 || _stricmp(arg, "/resultpcmwav") == 0)
        {
            out_fmt = OUT_FMT_PCMWAV;
        }
        else if (_stricmp(arg, "-outpcmvoc") == 0 || _stricmp(arg, "/outpcmvoc") == 0 ||
                 _stricmp(arg, "-resultpcm") == 0 || _stricmp(arg, "/resultpcm") == 0)
        {
            out_fmt = OUT_FMT_VOC;
        }
        else if (_strnicmp(arg, "-slice:", 7) == 0 || _strnicmp(arg, "/slice:", 7) == 0)
        {
            slice_max_bytes = strtoul(arg + 7, NULL, 10);
        }
        else if (_stricmp(arg, "-slice") == 0 || _stricmp(arg, "/slice") == 0)
        {
            if ((i + 1) < argc)
            {
                slice_max_bytes = strtoul(argv[++i], NULL, 10);
            }
            else
            {
                fprintf(stderr, "Error: -slice requires a byte size argument\n");
                return -1;
            }
        }
        else if (_stricmp(arg, "-merge") == 0 || _stricmp(arg, "/merge") == 0)
        {
            merge_mode = 1;
            if ((i + 1) < argc && *argv[i + 1] != '-' && *argv[i + 1] != '/')
            {
                merge_root = argv[++i];
            }
        }
        else if (_stricmp(arg, "-mergename") == 0 || _stricmp(arg, "/mergename") == 0)
        {
            mergename_mode = 1;
            while ((i + 1) < argc && *argv[i + 1] != '-' && *argv[i + 1] != '/')
            {
                item = _strdup(argv[++i]);
                len = strlen(item);
                while (len > 0 && item[len - 1] == ',') item[--len] = '\0';
                if (len > 0 && merge_list_cnt < MAX_MERGE_FILES)
                {
                    merge_list[merge_list_cnt++] = item;
                }
                else
                {
                    free(item);
                }
            }
        }
        else if (!in_file && *arg != '-' && *arg != '/')
        {
            in_file = arg;
        }
        else if (!out_file && *arg != '-' && *arg != '/')
        {
            out_file = arg;
        }
        else
        {
            fprintf(stderr, "Error: Unexpected argument '%s'\n", arg);
            return -1;
        }
    }

    (void)val;

    if (slice_max_bytes > 0 && slice_max_bytes < MIN_SLICE_BYTES)
    {
        fprintf(stderr, "Error: -slice size too small (minimum %d bytes)\n", MIN_SLICE_BYTES);
        return -1;
    }

    if (dump_readme)
    {
        return dump_readme_file(&replace_all);
    }

    if (mergename_mode)
    {
        explicit_out = out_file;
        if (!explicit_out && merge_list_cnt >= 3 &&
            !file_exists_on_disk(merge_list[merge_list_cnt - 1]))
        {
            explicit_out = merge_list[--merge_list_cnt];
        }
        rpt_open();
        rc = v2w_merge_list((const char **)merge_list, merge_list_cnt, explicit_out,
                            out_fmt, adpcm_bits, slice_max_bytes, dos83_mode, &dsp, &replace_all);
        rpt_close();
        for (i = 0; i < merge_list_cnt; i++) free(merge_list[i]);
        return rc;
    }

    if (merge_mode)
    {
        rpt_open();
        rc = v2w_merge_directory(merge_root, out_file, out_fmt, adpcm_bits,
                                 slice_max_bytes, dos83_mode, &dsp, &replace_all);
        rpt_close();
        return rc;
    }

    if (conv_all_mode)
    {
        rpt_open();
        rc = v2w_convert_all_files(conv_to_folder, out_fmt, adpcm_bits,
                                   slice_max_bytes, dos83_mode, &dsp, &replace_all);
        rpt_close();
        return rc;
    }

    if (!in_file)
    {
        print_usage(*argv);
        return -1;
    }

    if (conv_to_folder && !out_file)
    {
        strncpy(target_dir, conv_to_folder, sizeof(target_dir) - 1);
        target_dir[sizeof(target_dir) - 1] = '\0';
        if (dos83_mode) enforce_dos83_filename(target_dir, sizeof(target_dir));
        ensure_output_dir(target_dir);

        join_dir_and_file(target_dir, in_file, single_in_dir, sizeof(single_in_dir));
        dot_in = strrchr(in_file, '.');
        if (out_fmt == OUT_FMT_VOC)
            ext_auto = ".voc";
        else if (out_fmt == OUT_FMT_PCMWAV || out_fmt == OUT_FMT_ADPCM)
            ext_auto = ".wav";
        else
            ext_auto = (dot_in && _stricmp(dot_in, ".voc") == 0) ? ".wav" : ".voc";

        build_out_path(single_in_dir, ext_auto, single_in_dir, sizeof(single_in_dir));
        out_file = single_in_dir;
    }

    rpt_open();
    rc = v2w_convert_single(in_file, out_file, out_fmt, adpcm_bits,
                            slice_max_bytes, dos83_mode, &dsp, &replace_all);
    rpt_close();
    return rc;
}

static int parse_interactive_line(char *line, char *argv[], int max_args)
{
    int argc = 1;
    char *p = line;
    const char *base_tok;
    const char *s1;
    const char *s2;

    argv[0] = "voc2wav";
    while (*p && argc < max_args)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        {
            p++;
        }
        if (!*p) break;

        if (*p == '"')
        {
            p++;
            argv[argc++] = p;
            while (*p && *p != '"') p++;
            if (*p == '"') *p++ = '\0';
        }
        else
        {
            argv[argc++] = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
            if (*p) *p++ = '\0';
        }

        if (argc == 2)
        {
            s1 = strrchr(argv[1], '\\');
            s2 = strrchr(argv[1], '/');
            base_tok = (s1 > s2) ? (s1 + 1) : (s2 ? (s2 + 1) : argv[1]);

            if (_stricmp(base_tok, "voc2wav") == 0 ||
                _stricmp(base_tok, "voc2wav.exe") == 0 ||
                _stricmp(base_tok, "voc2wavxp") == 0 ||
                _stricmp(base_tok, "voc2wavxp.exe") == 0)
            {
                argc = 1;
            }
        }
    }
    return argc;
}

int main(int argc, char *argv[])
{
    int i_argc;
    char cmd_line[512];
    char *i_argv[64];

    if (argc < 2)
    {
        if (print_usage(argv[0]) == 1)
        {
            printf("VOC2WAV Utility - Quick Reference (tip: run 'voc2wav -dumpreadme' for %s):\n", README_FILENAME);
            printf("  voc2wav <in> [out] [-outadpcmwav [2..5] | -outpcmvoc | -outpcmwav]\n");
            printf("  DSP/Ch : -conv2stereo <0..8>  -conv2mono <0..8>  -conv2monoinv <0|1>  -invertsound\n");
            printf("  Batch  : -slice <bytes>  -dos83 | -lfn  -convallfiles  -convtofolder [dir]  -replace\n");
            printf("  Merge  : -merge [root] [out] | -mergename <f1> <f2> ... [out]\n\n");
            printf("Enter command (or empty line to exit):\n");
            printf("voc2wav> ");
            fflush(stdout);

            if (fgets(cmd_line, sizeof(cmd_line), stdin) != NULL)
            {
                i_argc = parse_interactive_line(cmd_line, i_argv, 64);
                if (i_argc > 1)
                {
                    return run_cli(i_argc, i_argv);
                }
            }
        }
        else
        {
            printf("Tip: run 'voc2wav -dumpreadme' to dump full documentation to %s.\n", README_FILENAME);
        }
        return 0;
    }
    return run_cli(argc, argv);
}


