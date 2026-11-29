#include <math.h>
#include <stdio.h>

#include "game.h"

static unsigned s_rng = 0x12345678u;

void SeedRand(unsigned s) {
    s_rng = s ? s : 0x9e3779b9u;
}

unsigned RandU(void) {
    /* xorshift32 */
    unsigned x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng = x;
    return x;
}

float RandF(void) {
    return (RandU() & 0xFFFFFF) / (float)0x1000000;
}

float RandRange(float a, float b) {
    return a + (b - a) * RandF();
}

int RandInt(int a, int b) {
    if (b <= a) {
        return a;
    }

    return a + (int)(RandU() % (unsigned)(b - a + 1));
}

float Approach(float v, float target, float delta) {
    if (v < target) {
        return (v + delta > target) ? target : v + delta;
    }

    return (v - delta < target) ? target : v - delta;
}

float Clamp01(float v) {
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}

float AngleLerp(float a, float b, float t) {
    float d = fmodf(b - a + 540.0f, 360.0f) - 180.0f;
    return a + d * t;
}

const char* FmtMoney(float v) {
    static char buf[4][32];
    static int idx = 0;
    idx = (idx + 1) % 4;
    float a = fabsf(v);
    const char* sign = v < 0 ? "-" : "";

    if (a >= 1000000.0f) {
        snprintf(buf[idx], 32, "%s$%.2fM", sign, a / 1000000.0f);
    } else if (a >= 10000.0f) {
        snprintf(buf[idx], 32, "%s$%.1fk", sign, a / 1000.0f);
    } else {
        snprintf(buf[idx], 32, "%s$%d", sign, (int)roundf(a));
    }

    return buf[idx];
}
