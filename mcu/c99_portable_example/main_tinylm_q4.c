/*
 * Akal-MCU-Tiny-1M Q4_0 — Portable Pure ISO C99 Runtime
 * Fitur Optimasi MCU General (Non-ESP & ESP):
 *   - Bobot Q4_0 Block-32 + FP16 scale (~480 KB Flash, turun ~45% dari INT8)
 *   - KV-Cache terkuantisasi INT8 (~132 KB SRAM, turun 3.9x dari 512 KB FP32!)
 *   - 100% Pure ISO C99 (zero POSIX, zero external libs)
 *   - Target MCU: RP2040 (264KB SRAM), nRF52840 (256KB SRAM), STM32F4/H7,
 *                 ESP32 (tanpa PSRAM), ESP32-S3, Teensy 4.0, Linux/RISC-V.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define AKAL_Q4_MAGIC 0x414B5134
#define TOK_PAD       0
#define TOK_BOS       1
#define TOK_SEP       2
#define TOK_EOS       3

typedef struct {
    int32_t magic;
    int32_t dim;
    int32_t hidden_dim;
    int32_t n_layers;
    int32_t n_heads;
    int32_t vocab_size;
    int32_t max_seq_len;
    int32_t block_size;
} AkalQ4Config;

typedef struct {
    const uint8_t* blocks; /* Setiap blok 32 bobot = 2B fp16 scale + 16B packed nibbles = 18 bytes */
    int rows;
    int cols;
    int blocks_per_row;
} Q4Matrix;

typedef struct {
    AkalQ4Config cfg;
    uint8_t* raw_buf;
    size_t raw_size;

    const float* rms_att_weight;
    const float* rms_ffn_weight;
    const float* rms_final_weight;

    Q4Matrix tok_emb;
    Q4Matrix* wq;
    Q4Matrix* wk;
    Q4Matrix* wv;
    Q4Matrix* wo;
    Q4Matrix* w1;
    Q4Matrix* w2;
    Q4Matrix* w3;

    /* Scratch buffers */
    float* x;
    float* xb;
    float* xb2;
    float* hb;
    float* hb2;
    float* q;
    float* k;
    float* v;
    float* att;
    float* logits;

    /* INT8 Quantized KV-Cache (132 KB total vs 512 KB FP32!) */
    int8_t* key_cache_q;
    float*  key_cache_s;
    int8_t* val_cache_q;
    float*  val_cache_s;
} AkalTinyQ4Model;

/* Portable IEEE-754 float16 -> float32 (zero hardware F16 dependency) */
static inline float fp16_to_fp32(uint16_t h) {
    uint32_t sign = ((uint32_t)(h & 0x8000u)) << 16;
    uint32_t exp  = (h >> 10) & 0x1Fu;
    uint32_t frac = h & 0x03FFu;
    uint32_t f;
    if (exp == 0) {
        if (frac == 0) {
            f = sign;
        } else {
            exp = 1;
            while ((frac & 0x0400u) == 0) {
                frac <<= 1;
                exp--;
            }
            frac &= 0x03FFu;
            f = sign | ((exp + (127 - 15)) << 23) | (frac << 13);
        }
    } else if (exp == 31) {
        f = sign | 0x7F800000u | (frac << 13);
    } else {
        f = sign | ((exp + (127 - 15)) << 23) | (frac << 13);
    }
    float out;
    memcpy(&out, &f, sizeof(out));
    return out;
}

static const uint8_t* read_q4mat(const uint8_t* ptr, Q4Matrix* m, int rows, int cols, int bsz) {
    m->rows = rows;
    m->cols = cols;
    m->blocks_per_row = cols / bsz;
    m->blocks = ptr;
    size_t block_bytes = 2u + (size_t)(bsz / 2);
    return ptr + (size_t)rows * (size_t)m->blocks_per_row * block_bytes;
}

static int akal_q4_load(AkalTinyQ4Model* m, const char* path) {
    memset(m, 0, sizeof(*m));
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= (long)sizeof(AkalQ4Config)) { fclose(f); return -2; }

    m->raw_buf = (uint8_t*)malloc((size_t)sz);
    if (!m->raw_buf) { fclose(f); return -3; }
    if (fread(m->raw_buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(m->raw_buf); fclose(f); return -4;
    }
    fclose(f);
    m->raw_size = (size_t)sz;

    memcpy(&m->cfg, m->raw_buf, sizeof(AkalQ4Config));
    if (m->cfg.magic != AKAL_Q4_MAGIC || m->cfg.block_size != 32) {
        free(m->raw_buf); return -5;
    }

    int D = m->cfg.dim;
    int H = m->cfg.hidden_dim;
    int L = m->cfg.n_layers;
    int V = m->cfg.vocab_size;
    int S = m->cfg.max_seq_len;
    int B = m->cfg.block_size;

    const uint8_t* ptr = m->raw_buf + sizeof(AkalQ4Config);
    m->rms_att_weight   = (const float*)ptr; ptr += (size_t)L * D * sizeof(float);
    m->rms_ffn_weight   = (const float*)ptr; ptr += (size_t)L * D * sizeof(float);
    m->rms_final_weight = (const float*)ptr; ptr += (size_t)D * sizeof(float);

    m->wq = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->wk = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->wv = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->wo = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->w1 = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->w2 = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));
    m->w3 = (Q4Matrix*)calloc((size_t)L, sizeof(Q4Matrix));

    ptr = read_q4mat(ptr, &m->tok_emb, V, D, B);
    for (int l = 0; l < L; l++) {
        ptr = read_q4mat(ptr, &m->wq[l], D, D, B);
        ptr = read_q4mat(ptr, &m->wk[l], D, D, B);
        ptr = read_q4mat(ptr, &m->wv[l], D, D, B);
        ptr = read_q4mat(ptr, &m->wo[l], D, D, B);
        ptr = read_q4mat(ptr, &m->w1[l], H, D, B);
        ptr = read_q4mat(ptr, &m->w2[l], D, H, B);
        ptr = read_q4mat(ptr, &m->w3[l], H, D, B);
    }

    m->x      = (float*)calloc((size_t)D, sizeof(float));
    m->xb     = (float*)calloc((size_t)D, sizeof(float));
    m->xb2    = (float*)calloc((size_t)D, sizeof(float));
    m->hb     = (float*)calloc((size_t)H, sizeof(float));
    m->hb2    = (float*)calloc((size_t)H, sizeof(float));
    m->q      = (float*)calloc((size_t)D, sizeof(float));
    m->k      = (float*)calloc((size_t)D, sizeof(float));
    m->v      = (float*)calloc((size_t)D, sizeof(float));
    m->att    = (float*)calloc((size_t)m->cfg.n_heads * S, sizeof(float));
    m->logits = (float*)calloc((size_t)V, sizeof(float));

    m->key_cache_q = (int8_t*)calloc((size_t)L * S * D, sizeof(int8_t));
    m->key_cache_s = (float*)calloc((size_t)L * S, sizeof(float));
    m->val_cache_q = (int8_t*)calloc((size_t)L * S * D, sizeof(int8_t));
    m->val_cache_s = (float*)calloc((size_t)L * S, sizeof(float));
    return 0;
}

static void akal_q4_free(AkalTinyQ4Model* m) {
    free(m->raw_buf);
    free(m->wq); free(m->wk); free(m->wv); free(m->wo);
    free(m->w1); free(m->w2); free(m->w3);
    free(m->x); free(m->xb); free(m->xb2);
    free(m->hb); free(m->hb2);
    free(m->q); free(m->k); free(m->v);
    free(m->att); free(m->logits);
    free(m->key_cache_q); free(m->key_cache_s);
    free(m->val_cache_q); free(m->val_cache_s);
}

static void rmsnorm_q4(float* o, const float* x, const float* w, int size) {
    float ss = 0.0f;
    for (int i = 0; i < size; i++) ss += x[i] * x[i];
    ss = 1.0f / sqrtf(ss / (float)size + 1e-5f);
    for (int i = 0; i < size; i++) o[i] = w[i] * (ss * x[i]);
}

static void q4_dequant_row(float* out, const Q4Matrix* w, int row) {
    const size_t stride = (size_t)w->blocks_per_row * 18u;
    const uint8_t* bp = w->blocks + (size_t)row * stride;
    for (int b = 0; b < w->blocks_per_row; b++) {
        uint16_t s_h;
        memcpy(&s_h, bp, 2);
        float scale = fp16_to_fp32(s_h);
        const uint8_t* q = bp + 2;
        float* dst = out + b * 32;
        for (int j = 0; j < 16; j++) {
            uint8_t byte = q[j];
            dst[j * 2]     = (float)((int)(byte & 0x0F) - 8) * scale;
            dst[j * 2 + 1] = (float)((int)(byte >> 4) - 8) * scale;
        }
        bp += 18;
    }
}

static void q4_matmul(float* out, const float* x, const Q4Matrix* w) {
    const size_t row_bytes = (size_t)w->blocks_per_row * 18u;
    for (int r = 0; r < w->rows; r++) {
        const uint8_t* bp = w->blocks + (size_t)r * row_bytes;
        float sum = 0.0f;
        for (int b = 0; b < w->blocks_per_row; b++) {
            uint16_t s_h;
            memcpy(&s_h, bp, 2);
            float scale = fp16_to_fp32(s_h);
            const uint8_t* q = bp + 2;
            const float* xb = x + b * 32;
            float bsum = 0.0f;
            for (int j = 0; j < 16; j++) {
                uint8_t byte = q[j];
                int q0 = (int)(byte & 0x0F) - 8;
                int q1 = (int)(byte >> 4) - 8;
                bsum += (float)q0 * xb[j * 2] + (float)q1 * xb[j * 2 + 1];
            }
            sum += bsum * scale;
            bp += 18;
        }
        out[r] = sum;
    }
}

static void kv_quantize_store(int8_t* dst_q, float* dst_s, const float* src, int dim) {
    float max_abs = 1e-8f;
    for (int i = 0; i < dim; i++) {
        float a = fabsf(src[i]);
        if (a > max_abs) max_abs = a;
    }
    float scale = max_abs / 127.0f;
    float inv_s = 127.0f / max_abs;
    *dst_s = scale;
    for (int i = 0; i < dim; i++) {
        int q = (int)roundf(src[i] * inv_s);
        if (q > 127) q = 127;
        if (q < -127) q = -127;
        dst_q[i] = (int8_t)q;
    }
}

static void softmax_q4(float* x, int size) {
    float max_val = x[0];
    for (int i = 1; i < size; i++) if (x[i] > max_val) max_val = x[i];
    float sum = 0.0f;
    for (int i = 0; i < size; i++) {
        x[i] = expf(x[i] - max_val);
        sum += x[i];
    }
    for (int i = 0; i < size; i++) x[i] /= sum;
}

static float* akal_q4_forward(AkalTinyQ4Model* m, int token, int pos) {
    int D = m->cfg.dim;
    int H = m->cfg.hidden_dim;
    int L = m->cfg.n_layers;
    int n_heads = m->cfg.n_heads;
    int head_dim = D / n_heads;
    int S = m->cfg.max_seq_len;

    q4_dequant_row(m->x, &m->tok_emb, token);

    for (int l = 0; l < L; l++) {
        rmsnorm_q4(m->xb, m->x, &m->rms_att_weight[(size_t)l * D], D);
        q4_matmul(m->q, m->xb, &m->wq[l]);
        q4_matmul(m->k, m->xb, &m->wk[l]);
        q4_matmul(m->v, m->xb, &m->wv[l]);

        /* RoPE */
        for (int h = 0; h < n_heads; h++) {
            for (int i = 0; i < head_dim; i += 2) {
                float freq = 1.0f / powf(10000.0f, (float)i / (float)head_dim);
                float angle = (float)pos * freq;
                float c = cosf(angle), s = sinf(angle);
                int idx = h * head_dim + i;

                float q0 = m->q[idx], q1 = m->q[idx + 1];
                m->q[idx]     = q0 * c - q1 * s;
                m->q[idx + 1] = q0 * s + q1 * c;

                float k0 = m->k[idx], k1 = m->k[idx + 1];
                m->k[idx]     = k0 * c - k1 * s;
                m->k[idx + 1] = k0 * s + k1 * c;
            }
        }

        /* Save INT8 KV-Cache */
        size_t s_off = (size_t)l * S + (size_t)pos;
        size_t d_off = s_off * (size_t)D;
        kv_quantize_store(&m->key_cache_q[d_off], &m->key_cache_s[s_off], m->k, D);
        kv_quantize_store(&m->val_cache_q[d_off], &m->val_cache_s[s_off], m->v, D);

        /* Multi-head attention reading INT8 KV-Cache */
        float inv_sqrt_d = 1.0f / sqrtf((float)head_dim);
        for (int h = 0; h < n_heads; h++) {
            const float* qh = &m->q[h * head_dim];
            float* atth = &m->att[h * S];
            for (int t = 0; t <= pos; t++) {
                size_t ts_off = (size_t)l * S + (size_t)t;
                const int8_t* kh = &m->key_cache_q[ts_off * D + h * head_dim];
                float ks = m->key_cache_s[ts_off];
                float score = 0.0f;
                for (int i = 0; i < head_dim; i++) score += qh[i] * (float)kh[i];
                atth[t] = (score * ks) * inv_sqrt_d;
            }
            softmax_q4(atth, pos + 1);

            float* xbh = &m->xb[h * head_dim];
            memset(xbh, 0, (size_t)head_dim * sizeof(float));
            for (int t = 0; t <= pos; t++) {
                size_t ts_off = (size_t)l * S + (size_t)t;
                const int8_t* vh = &m->val_cache_q[ts_off * D + h * head_dim];
                float a_scaled = atth[t] * m->val_cache_s[ts_off];
                for (int i = 0; i < head_dim; i++) xbh[i] += a_scaled * (float)vh[i];
            }
        }

        q4_matmul(m->xb2, m->xb, &m->wo[l]);
        for (int i = 0; i < D; i++) m->x[i] += m->xb2[i];

        /* SwiGLU FFN */
        rmsnorm_q4(m->xb, m->x, &m->rms_ffn_weight[(size_t)l * D], D);
        q4_matmul(m->hb, m->xb, &m->w1[l]);
        q4_matmul(m->hb2, m->xb, &m->w3[l]);
        for (int i = 0; i < H; i++) {
            float v = m->hb[i];
            m->hb[i] = (v / (1.0f + expf(-v))) * m->hb2[i];
        }
        q4_matmul(m->xb, m->hb, &m->w2[l]);
        for (int i = 0; i < D; i++) m->x[i] += m->xb[i];
    }

    rmsnorm_q4(m->x, m->x, m->rms_final_weight, D);
    q4_matmul(m->logits, m->x, &m->tok_emb);
    return m->logits;
}

static int akal_q4_generate(AkalTinyQ4Model* m, const char* prompt, char* out_buf, int out_cap) {
    int pos = 0;
    float* logits = akal_q4_forward(m, TOK_BOS, pos++);
    for (size_t i = 0; prompt[i] != '\0' && pos < m->cfg.max_seq_len - 2; i++) {
        char c = prompt[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c >= 32 && c <= 126) logits = akal_q4_forward(m, (int)c, pos++);
    }
    logits = akal_q4_forward(m, TOK_SEP, pos++);

    int generated = 0;
    while (pos < m->cfg.max_seq_len && generated < out_cap - 1) {
        int best = 0;
        float best_v = logits[0];
        for (int v = 1; v < m->cfg.vocab_size; v++) {
            if (logits[v] > best_v) { best_v = logits[v]; best = v; }
        }
        if (best == TOK_EOS || best == TOK_PAD) break;
        if (best >= 32 && best <= 126) out_buf[generated++] = (char)best;
        logits = akal_q4_forward(m, best, pos++);
    }
    out_buf[generated] = '\0';
    return generated;
}

#ifndef AKAL_TINYLM_Q4_LIBRARY_ONLY
int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <akal_mcu_tinylm_q4.bin> \"<perintah IoT>\"\n", argv[0]);
        return 1;
    }
    AkalTinyQ4Model m;
    if (akal_q4_load(&m, argv[1]) != 0) {
        fprintf(stderr, "[ERR] Gagal memuat Q4_0 model: %s\n", argv[1]);
        return 2;
    }
    char out[128];
    clock_t t0 = clock();
    int n_tok = akal_q4_generate(&m, argv[2], out, sizeof(out));
    clock_t t1 = clock();
    double ms = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;

    size_t kv_ram = (size_t)m.cfg.n_layers * m.cfg.max_seq_len * (m.cfg.dim * 2 + 8);
    printf("%s\n", out);
    fprintf(stderr, "[Akal-MCU-Tiny-1M Q4_0] %d tok in %.2f ms (%.1f tok/s) | Model=%.2f KB | KV-Cache(INT8)=%.1f KB\n",
            n_tok, ms, n_tok / (ms / 1000.0 + 1e-9), m.raw_size / 1024.0, kv_ram / 1024.0);
    akal_q4_free(&m);
    return 0;
}
#endif
