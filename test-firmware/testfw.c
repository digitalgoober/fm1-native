/* A tiny stand-in firmware for testing FM-1 Native without a real one: it implements fw.h with an
 * 8-voice saw synth (keys and MIDI), lights the buttons it is pressed with, and draws the held keys,
 * the encoder positions and a scope on the 240x240 screen. */
#include <math.h>
#include <string.h>
#include "fw.h"

const char *fw_name = "testfw";
static uint16_t scr[240 * 240];
static float ph[8], fr[8], env[8];
static int note[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
static uint32_t keys, btn, writes;
static int enc[FWE_N];
static uint8_t save[64];
static float vol = 0.7f, scope[240];
static int sp;

uint32_t fw_rate(void) { return 44100; }
uint32_t fw_save_size(void) { return sizeof save; }
void fw_save_get(uint8_t *b) { memcpy(save, enc, sizeof enc); memcpy(b, save, sizeof save); }
void fw_save_put(const uint8_t *b) { if (b) { memcpy(save, b, sizeof save); memcpy(enc, save, sizeof enc); } }
uint32_t fw_save_writes(void) { return writes; }
void fw_boot(void) {}

static void on(int n)
{
    int v, best = 0;
    for (v = 0; v < 8; v++) if (note[v] < 0) { best = v; break; }
    note[best] = n; fr[best] = 440.0f * powf(2.0f, (n - 69) / 12.0f) / 44100.0f; env[best] = 0.0001f;
}
static void off(int n) { int v; for (v = 0; v < 8; v++) if (note[v] == n) note[v] = -1; }

void fw_render(uint32_t n, float *l, float *r)
{
    uint32_t i; int v;
    float cut = 0.05f + 0.9f * (float)((enc[FWE_K1] % 64 + 64) % 64) / 63.0f;
    static float lp;
    for (i = 0; i < n; i++) {
        float s = 0;
        for (v = 0; v < 8; v++) {
            float t = note[v] >= 0 ? 1.0f : 0.0f;
            env[v] += (t - env[v]) * (t > env[v] ? 0.01f : 0.0005f);
            if (env[v] < 0.0001f) continue;
            ph[v] += fr[v]; if (ph[v] >= 1) ph[v] -= 1;
            s += (ph[v] * 2 - 1) * env[v];
        }
        lp += (s - lp) * cut;
        l[i] = r[i] = lp * 0.2f * vol;
        if ((i & 7) == 0) { scope[sp] = lp * 0.2f; sp = (sp + 1) % 240; }
    }
}

static void rect(int x, int y, int w, int h, uint16_t c)
{
    int i, j; c = (uint16_t)(c >> 8 | c << 8);
    for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) if (i >= 0 && i < 240 && j >= 0 && j < 240) scr[j * 240 + i] = c;
}

const uint16_t *fw_screen(void)
{
    int k, x;
    rect(0, 0, 240, 240, 0x0000);
    rect(8, 8, 224, 20, 0xFAA0);                                   /* orange title bar */
    for (k = 0; k < FWE_N; k++) rect(8 + k * 32, 36, 28, 6 + ((enc[k] % 40 + 40) % 40), 0x07FF);
    for (x = 0; x < 240; x++) { int y = 150 - (int)(scope[(sp + x) % 240] * 300); rect(x, y, 1, 2, 0xFFFF); }
    for (k = 0; k < 27; k++) rect(6 + k * 8 + 1, 200, 6, 30, ((keys >> k) & 1) ? 0xFFFF : 0x4208);
    for (k = 0; k < FWB_N; k++) rect(6 + k * 16, 186, 12, 8, ((btn >> k) & 1) ? 0xFAA0 : 0x2104);
    return scr;
}

void fw_buttons(uint32_t m) { btn = m; }
void fw_keys(uint32_t m)
{
    uint32_t k, ch = m ^ keys;
    for (k = 0; k < 27; k++) if ((ch >> k) & 1) { if ((m >> k) & 1) on(53 + (int)k); else off(53 + (int)k); }
    keys = m;
}
void fw_enc(int role, int steps) { if (role >= 0 && role < FWE_N) { enc[role] += steps; writes++; } }
void fw_master(uint32_t v) { vol = (float)v / 1023.0f; }
void fw_midi(uint8_t s, uint8_t a, uint8_t b)
{
    if ((s & 0xF0) == 0x90 && b) on(a);
    else if ((s & 0xF0) == 0x80 || ((s & 0xF0) == 0x90 && !b)) off(a);
}
uint32_t fw_lit(void) { return btn; }
int fw_test_heavy(void) { return 0; }
