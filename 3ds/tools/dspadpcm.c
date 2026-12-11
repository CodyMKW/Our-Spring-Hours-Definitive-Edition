/* DSP-ADPCM encoder (fixed predictor set). usage: dspadpcm in.s16 out.adpcm out.hist [coefs.bin: 16 int16 predictor coefficients]
 * in.s16   raw mono signed 16-bit little-endian samples
 * out.adpcm 8-byte frames (14 samples each); out.hist = int16 pairs (yn1,yn2) at the start of every 0x3800-sample block */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static int C[8][2] = {{0,0},{2048,0},{2867,-1434},{3072,-1229},{3686,-1741},{1024,0},{2458,-819},{3277,-1024}};
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f) / 2; fseek(f, 0, SEEK_SET);
    int16_t *x = calloc(n + 14, 2); fread(x, 2, n, f); fclose(f);
    if (argc > 4) { FILE *cf = fopen(argv[4], "rb"); int16_t t[16]; if (cf && fread(t, 2, 16, cf) == 16) for (int i = 0; i < 8; i++) { C[i][0] = t[2 * i]; C[i][1] = t[2 * i + 1]; } if (cf) fclose(cf); }
    FILE *o = fopen(argv[2], "wb"), *hf = fopen(argv[3], "wb");
    int h1 = 0, h2 = 0; long frames = (n + 13) / 14;
    for (long fr = 0; fr < frames; fr++) {
        if ((fr * 14) % 0x3800 == 0) { int16_t hh[2] = { (int16_t)h1, (int16_t)h2 }; fwrite(hh, 2, 2, hf); }
        long bestE = -1; uint8_t bestB[8]; int bh1 = 0, bh2 = 0;
        for (int p = 0; p < 8; p++) for (int s = 0; s < 14; s++) {
            int a = h1, b = h2; long err = 0; uint8_t out[8] = { (uint8_t)((p << 4) | s) }; int ok = 1;
            for (int i = 0; i < 14; i++) {
                int pred = C[p][0] * a + C[p][1] * b, xs = x[fr * 14 + i];
                int d = xs - ((pred + 1024) >> 11), nib = (int)((d >= 0 ? d + ((1 << s) >> 1) : d - ((1 << s) >> 1)) / (1 << s));
                if (nib > 7) nib = 7; if (nib < -8) nib = -8;
                int v = (((nib * (1 << s)) << 11) + 1024 + pred) >> 11; if (v > 32767) v = 32767; if (v < -32768) v = -32768;
                err += (long)(xs - v) * (xs - v); b = a; a = v;
                if (i & 1) out[1 + i / 2] |= nib & 15; else out[1 + i / 2] = (nib & 15) << 4;
            }
            (void)ok;
            if (bestE < 0 || err < bestE) { bestE = err; memcpy(bestB, out, 8); bh1 = a; bh2 = b; }
        }
        fwrite(bestB, 1, 8, o); h1 = bh1; h2 = bh2;
    }
    fclose(o); fclose(hf); printf("%ld samples, %ld frames\n", n, frames); return 0;
}
