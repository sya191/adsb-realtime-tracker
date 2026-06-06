/* antenna_dump1090.c -- Stripped-down dump1090 for RTL-SDR ADS-B raw output.
 *
 * Based on dump1090 by Salvatore Sanfilippo <antirez@gmail.com>
 * Original: Copyright (C) 2012 by Salvatore Sanfilippo <antirez@gmail.com>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *  *  Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *
 *  *  Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * Stripped down to: RTL-SDR input + raw hex output on TCP port 30002.
 * Removed: HTTP server, SBS output, raw TCP input, interactive mode,
 *          aircraft tracking, CPR decoding, file/stdin input.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <math.h>
#include <sys/time.h>
#include <signal.h>
#include <fcntl.h>
#include <ctype.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <rtl-sdr.h>
#include "anet.h"

#define MODES_DEFAULT_RATE         2000000
#define MODES_DEFAULT_FREQ         1090000000
#define MODES_ASYNC_BUF_NUMBER     12
#define MODES_DATA_LEN             (16*16384)   /* 256k */
#define MODES_AUTO_GAIN            -100         /* Use automatic gain. */
#define MODES_MAX_GAIN             999999       /* Use max available gain. */

#define MODES_PREAMBLE_US 8       /* microseconds */
#define MODES_LONG_MSG_BITS 112
#define MODES_SHORT_MSG_BITS 56
#define MODES_FULL_LEN (MODES_PREAMBLE_US+MODES_LONG_MSG_BITS)
#define MODES_LONG_MSG_BYTES (112/8)
#define MODES_SHORT_MSG_BYTES (56/8)

#define MODES_ICAO_CACHE_LEN 1024 /* Power of two required. */
#define MODES_ICAO_CACHE_TTL 60   /* Time to live of cached addresses. */
#define MODES_UNIT_FEET 0
#define MODES_UNIT_METERS 1

#define MODES_MAX_BITERRORS 2     /* Maximum correctable bit errors. */
/* Number of entries in error syndrome table:
 * Single bit errors: 107 (bits 5-111)
 * Two-bit errors: 107*106/2 = 5671
 * Total: 5778 */
#define NERRORINFO 5778

#define MODES_DEBUG_DEMOD (1<<0)
#define MODES_DEBUG_DEMODERR (1<<1)
#define MODES_DEBUG_BADCRC (1<<2)
#define MODES_DEBUG_GOODCRC (1<<3)
#define MODES_DEBUG_NOPREAMBLE (1<<4)
#define MODES_DEBUG_NET (1<<5)
#define MODES_DEBUG_JS (1<<6)

#define MODES_DEBUG_NOPREAMBLE_LEVEL 25

#define MODES_NET_MAX_FD 1024
#define MODES_NET_OUTPUT_RAW_PORT 30002
#define MODES_CLIENT_BUF_SIZE 1024
#define MODES_NET_SNDBUF_SIZE (1024*64)

#define MODES_NOTUSED(V) ((void) V)

/* Structure used to describe a networking client. */
struct client {
    int fd;
    int service;
    char buf[MODES_CLIENT_BUF_SIZE+1];
    int buflen;
};

/* The struct we use to store information about a decoded message. */
struct modesMessage {
    unsigned char msg[MODES_LONG_MSG_BYTES];
    int msgbits;
    int msgtype;
    int crcok;
    uint32_t crc;
    int errorbit;
    int aa1, aa2, aa3;
    int phase_corrected;

    /* DF 11 */
    int ca;
    int iid;

    /* DF 17, 18 */
    int metype;
    int mesub;
    int heading_is_valid;
    int heading;
    int aircraft_type;
    int fflag;
    int tflag;
    int raw_latitude;
    int raw_longitude;
    char flight[9];
    int ew_dir;
    int ew_velocity;
    int ns_dir;
    int ns_velocity;
    int vert_rate_source;
    int vert_rate_sign;
    int vert_rate;
    int velocity;

    /* DF 17, 18: Surface position. */
    int movement;
    int movement_valid;
    int ground_track;
    int ground_track_valid;

    /* DF4, DF5, DF20, DF21 */
    int fs;
    int dr;
    int um;
    int identity;

    int altitude, unit;
};

/* Structure for error syndrome lookup table entries. */
struct errorinfo {
    uint32_t syndrome;
    int bits;
    int pos[MODES_MAX_BITERRORS];
};

/* Error syndrome lookup table, sorted by syndrome for binary search. */
struct errorinfo bitErrorTable[NERRORINFO];

/* Program global state. */
struct {
    /* Internal state */
    pthread_t reader_thread;
    pthread_mutex_t data_mutex;
    pthread_cond_t data_cond;
    unsigned char *data;
    uint16_t *magnitude;
    uint32_t data_len;
    int fd;
    int data_ready;
    uint32_t *icao_cache;
    uint16_t *maglut;
    int exit;

    /* RTLSDR */
    int dev_index;
    int gain;
    int enable_agc;
    rtlsdr_dev_t *dev;
    int freq;
    int ppm_error;

    /* Networking */
    char aneterr[ANET_ERR_LEN];
    struct client *clients[MODES_NET_MAX_FD];
    int maxfd;
    int ros;   /* Raw output listening socket. */
    int ris;   /* Raw input (unused, kept for struct compat). */
    int https; /* HTTP (unused). */
    int sbsos; /* SBS (unused). */

    /* Configuration */
    int fix_errors;
    int check_crc;
    int debug;
    int net;
    int aggressive;

    /* Statistics */
    long long stat_valid_preamble;
    long long stat_demodulated;
    long long stat_goodcrc;
    long long stat_badcrc;
    long long stat_fixed;
    long long stat_single_bit_fix;
    long long stat_two_bits_fix;
    long long stat_out_of_phase;
} Modes;

/* Forward declarations */
void modesSendRawOutput(struct modesMessage *mm);
void useModesMessage(struct modesMessage *mm);
int fixBitErrors(unsigned char *msg, int bits, int maxfix, int *fixedbits);
void modesInitErrorInfo(void);
int modesMessageLenByType(int type);

/* ============================= Utility functions ========================== */

static long long mstime(void) {
    struct timeval tv;
    long long mst;

    gettimeofday(&tv, NULL);
    mst = ((long long)tv.tv_sec)*1000;
    mst += tv.tv_usec/1000;
    return mst;
}

/* =============================== Initialization =========================== */

void modesInitConfig(void) {
    Modes.gain = MODES_MAX_GAIN;
    Modes.dev_index = 0;
    Modes.enable_agc = 0;
    Modes.freq = MODES_DEFAULT_FREQ;
    Modes.fix_errors = 1;
    Modes.check_crc = 1;
    Modes.debug = 0;
    Modes.net = 0;
    Modes.aggressive = 0;
    Modes.ppm_error = 0;
}

void modesInit(void) {
    int i, q;

    pthread_mutex_init(&Modes.data_mutex, NULL);
    pthread_cond_init(&Modes.data_cond, NULL);
    Modes.data_len = MODES_DATA_LEN + (MODES_FULL_LEN-1)*4;
    Modes.data_ready = 0;
    Modes.icao_cache = malloc(sizeof(uint32_t)*MODES_ICAO_CACHE_LEN*2);
    memset(Modes.icao_cache, 0, sizeof(uint32_t)*MODES_ICAO_CACHE_LEN*2);
    if ((Modes.data = malloc(Modes.data_len)) == NULL ||
        (Modes.magnitude = malloc(Modes.data_len*2)) == NULL) {
        fprintf(stderr, "Out of memory allocating data buffer.\n");
        exit(1);
    }
    memset(Modes.data, 127, Modes.data_len);

    Modes.maglut = malloc(129*129*2);
    for (i = 0; i <= 128; i++) {
        for (q = 0; q <= 128; q++) {
            Modes.maglut[i*129+q] = round(sqrt(i*i+q*q)*360);
        }
    }

    /* Statistics */
    Modes.stat_valid_preamble = 0;
    Modes.stat_demodulated = 0;
    Modes.stat_goodcrc = 0;
    Modes.stat_badcrc = 0;
    Modes.stat_fixed = 0;
    Modes.stat_single_bit_fix = 0;
    Modes.stat_two_bits_fix = 0;
    Modes.stat_out_of_phase = 0;
    Modes.exit = 0;

    modesInitErrorInfo();
}

/* =============================== RTLSDR handling ========================== */

void modesInitRTLSDR(void) {
    int j;
    int device_count;
    char vendor[256], product[256], serial[256];

    device_count = rtlsdr_get_device_count();
    if (!device_count) {
        fprintf(stderr, "No supported RTLSDR devices found.\n");
        exit(1);
    }

    fprintf(stderr, "Found %d device(s):\n", device_count);
    for (j = 0; j < device_count; j++) {
        rtlsdr_get_device_usb_strings(j, vendor, product, serial);
        fprintf(stderr, "%d: %s, %s, SN: %s %s\n", j, vendor, product, serial,
            (j == Modes.dev_index) ? "(currently selected)" : "");
    }

    if (rtlsdr_open(&Modes.dev, Modes.dev_index) < 0) {
        fprintf(stderr, "Error opening the RTLSDR device: %s\n",
            strerror(errno));
        exit(1);
    }

    rtlsdr_set_tuner_gain_mode(Modes.dev,
        (Modes.gain == MODES_AUTO_GAIN) ? 0 : 1);
    if (Modes.gain != MODES_AUTO_GAIN) {
        if (Modes.gain == MODES_MAX_GAIN) {
            int numgains;
            int gains[100];

            numgains = rtlsdr_get_tuner_gains(Modes.dev, gains);
            Modes.gain = gains[numgains-1];
            fprintf(stderr, "Max available gain is: %.2f\n", Modes.gain/10.0);
        }
        rtlsdr_set_tuner_gain(Modes.dev, Modes.gain);
        fprintf(stderr, "Setting gain to: %.2f\n", Modes.gain/10.0);
    } else {
        fprintf(stderr, "Using automatic gain control.\n");
    }
    rtlsdr_set_freq_correction(Modes.dev, Modes.ppm_error);
    if (Modes.enable_agc) rtlsdr_set_agc_mode(Modes.dev, 1);
    rtlsdr_set_center_freq(Modes.dev, Modes.freq);
    rtlsdr_set_sample_rate(Modes.dev, MODES_DEFAULT_RATE);
    rtlsdr_reset_buffer(Modes.dev);
    fprintf(stderr, "Gain reported by device: %.2f\n",
        rtlsdr_get_tuner_gain(Modes.dev)/10.0);
}

void rtlsdrCallback(unsigned char *buf, uint32_t len, void *ctx) {
    MODES_NOTUSED(ctx);

    pthread_mutex_lock(&Modes.data_mutex);
    if (len > MODES_DATA_LEN) len = MODES_DATA_LEN;
    memcpy(Modes.data, Modes.data+MODES_DATA_LEN, (MODES_FULL_LEN-1)*4);
    memcpy(Modes.data+(MODES_FULL_LEN-1)*4, buf, len);
    Modes.data_ready = 1;
    pthread_cond_signal(&Modes.data_cond);
    pthread_mutex_unlock(&Modes.data_mutex);
}

void *readerThreadEntryPoint(void *arg) {
    MODES_NOTUSED(arg);
    rtlsdr_read_async(Modes.dev, rtlsdrCallback, NULL,
                      MODES_ASYNC_BUF_NUMBER, MODES_DATA_LEN);
    return NULL;
}

/* ============================== Debugging ================================= */

void dumpMagnitudeBar(int index, int magnitude) {
    char *set = " .-o";
    char buf[256];
    int div = magnitude / 256 / 4;
    int rem = magnitude / 256 % 4;

    memset(buf, 'O', div);
    buf[div] = set[rem];
    buf[div+1] = '\0';

    if (index >= 0) {
        int markchar = ']';
        if (index == 0 || index == 2 || index == 7 || index == 9)
            markchar = '>';
        if (index >= 16) markchar = ((index-16)/2 & 1) ? '|' : ')';
        printf("[%.3d%c |%-66s %d\n", index, markchar, buf, magnitude);
    } else {
        printf("[%.2d] |%-66s %d\n", index, buf, magnitude);
    }
}

void dumpMagnitudeVector(uint16_t *m, uint32_t offset) {
    uint32_t padding = 5;
    uint32_t start = (offset < padding) ? 0 : offset-padding;
    uint32_t end = offset + (MODES_PREAMBLE_US*2)+(MODES_SHORT_MSG_BITS*2) - 1;
    uint32_t j;

    for (j = start; j <= end; j++) {
        dumpMagnitudeBar(j-offset, m[j]);
    }
}

void dumpRawMessageJS(char *descr, unsigned char *msg,
                      uint16_t *m, uint32_t offset, int fixable)
{
    int padding = 5;
    int start = offset - padding;
    int end = offset + (MODES_PREAMBLE_US*2)+(MODES_LONG_MSG_BITS*2) - 1;
    FILE *fp;
    int j, fix1 = -1, fix2 = -1;

    if (fixable != -1) {
        fix1 = fixable & 0xff;
        if (fixable > 255) fix2 = fixable >> 8;
    }

    if ((fp = fopen("frames.js","a")) == NULL) {
        fprintf(stderr, "Error opening frames.js: %s\n", strerror(errno));
        exit(1);
    }

    fprintf(fp,"frames.push({\"descr\": \"%s\", \"mag\": [", descr);
    for (j = start; j <= end; j++) {
        fprintf(fp,"%d", j < 0 ? 0 : m[j]);
        if (j != end) fprintf(fp,",");
    }
    fprintf(fp,"], \"fix1\": %d, \"fix2\": %d, \"bits\": %d, \"hex\": \"",
        fix1, fix2, modesMessageLenByType(msg[0]>>3));
    for (j = 0; j < MODES_LONG_MSG_BYTES; j++)
        fprintf(fp,"\\x%02x",msg[j]);
    fprintf(fp,"\"});\n");
    fclose(fp);
}

void dumpRawMessage(char *descr, unsigned char *msg,
                    uint16_t *m, uint32_t offset)
{
    int j;
    int msgtype = msg[0]>>3;
    int fixable = -1;

    if (msgtype == 11 || msgtype == 17 || msgtype == 18) {
        int msgbits = (msgtype == 11) ? MODES_SHORT_MSG_BITS : MODES_LONG_MSG_BITS;
        unsigned char aux[MODES_LONG_MSG_BYTES];
        memcpy(aux, msg, msgbits/8);
        fixable = fixBitErrors(aux, msgbits, MODES_MAX_BITERRORS, NULL);
    }

    if (Modes.debug & MODES_DEBUG_JS) {
        dumpRawMessageJS(descr, msg, m, offset, fixable);
        return;
    }

    printf("\n--- %s\n    ", descr);
    for (j = 0; j < MODES_LONG_MSG_BYTES; j++) {
        printf("%02x",msg[j]);
        if (j == MODES_SHORT_MSG_BYTES-1) printf(" ... ");
    }
    printf(" (DF %d, Fixable: %d)\n", msgtype, fixable);
    dumpMagnitudeVector(m, offset);
    printf("---\n\n");
}

/* ===================== Mode S detection and decoding  ===================== */

uint32_t modes_checksum_table[112] = {
0x3935ea, 0x1c9af5, 0xf1b77e, 0x78dbbf, 0xc397db, 0x9e31e9, 0xb0e2f0, 0x587178,
0x2c38bc, 0x161c5e, 0x0b0e2f, 0xfa7d13, 0x82c48d, 0xbe9842, 0x5f4c21, 0xd05c14,
0x682e0a, 0x341705, 0xe5f186, 0x72f8c3, 0xc68665, 0x9cb936, 0x4e5c9b, 0xd8d449,
0x939020, 0x49c810, 0x24e408, 0x127204, 0x093902, 0x049c81, 0xfdb444, 0x7eda22,
0x3f6d11, 0xe04c8c, 0x702646, 0x381323, 0xe3f395, 0x8e03ce, 0x4701e7, 0xdc7af7,
0x91c77f, 0xb719bb, 0xa476d9, 0xadc168, 0x56e0b4, 0x2b705a, 0x15b82d, 0xf52612,
0x7a9309, 0xc2b380, 0x6159c0, 0x30ace0, 0x185670, 0x0c2b38, 0x06159c, 0x030ace,
0x018567, 0xff38b7, 0x80665f, 0xbfc92b, 0xa01e91, 0xaff54c, 0x57faa6, 0x2bfd53,
0xea04ad, 0x8af852, 0x457c29, 0xdd4410, 0x6ea208, 0x375104, 0x1ba882, 0x0dd441,
0xf91024, 0x7c8812, 0x3e4409, 0xe0d800, 0x706c00, 0x383600, 0x1c1b00, 0x0e0d80,
0x0706c0, 0x038360, 0x01c1b0, 0x00e0d8, 0x00706c, 0x003836, 0x001c1b, 0xfff409,
0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000,
0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000,
0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000
};

uint32_t modesComputeCRC(unsigned char *msg, int bits) {
    uint32_t crc = 0;
    int offset = (bits == 112) ? 0 : (112-56);
    int j;

    for(j = 0; j < bits - 24; j++) {
        int byte = j/8;
        int bit = j%8;
        int bitmask = 1 << (7-bit);

        if (msg[byte] & bitmask)
            crc ^= modes_checksum_table[j+offset];
    }
    return crc & 0x00FFFFFF;
}

uint32_t modesChecksum(unsigned char *msg, int bits) {
    uint32_t crc = modesComputeCRC(msg, bits);
    uint32_t rem;

    rem = ((uint32_t)msg[(bits/8)-3] << 16) |
          ((uint32_t)msg[(bits/8)-2] << 8) |
           (uint32_t)msg[(bits/8)-1];
    return (crc ^ rem) & 0x00FFFFFF;
}

int modesMessageLenByType(int type) {
    if (type == 16 || type == 17 ||
        type == 18 || type == 19 ||
        type == 20 || type == 21)
        return MODES_LONG_MSG_BITS;
    else
        return MODES_SHORT_MSG_BITS;
}

int cmpErrorInfo(const void *a, const void *b) {
    const struct errorinfo *ea = (const struct errorinfo *)a;
    const struct errorinfo *eb = (const struct errorinfo *)b;
    if (ea->syndrome < eb->syndrome) return -1;
    if (ea->syndrome > eb->syndrome) return 1;
    return 0;
}

void modesInitErrorInfo(void) {
    unsigned char msg[MODES_LONG_MSG_BYTES];
    int i, j, n;
    uint32_t crc;

    n = 0;
    memset(bitErrorTable, 0, sizeof(bitErrorTable));
    memset(msg, 0, MODES_LONG_MSG_BYTES);

    for (i = 5; i < MODES_LONG_MSG_BITS; i++) {
        int bytepos0 = (i >> 3);
        int mask0 = 1 << (7 - (i & 7));
        msg[bytepos0] ^= mask0;
        crc = modesChecksum(msg, MODES_LONG_MSG_BITS);

        bitErrorTable[n].syndrome = crc;
        bitErrorTable[n].bits = 1;
        bitErrorTable[n].pos[0] = i;
        bitErrorTable[n].pos[1] = -1;
        n++;

        for (j = i + 1; j < MODES_LONG_MSG_BITS; j++) {
            int bytepos1 = (j >> 3);
            int mask1 = 1 << (7 - (j & 7));
            msg[bytepos1] ^= mask1;
            crc = modesChecksum(msg, MODES_LONG_MSG_BITS);

            if (n >= NERRORINFO) break;

            bitErrorTable[n].syndrome = crc;
            bitErrorTable[n].bits = 2;
            bitErrorTable[n].pos[0] = i;
            bitErrorTable[n].pos[1] = j;
            n++;

            msg[bytepos1] ^= mask1;
        }
        msg[bytepos0] ^= mask0;
    }

    qsort(bitErrorTable, NERRORINFO, sizeof(struct errorinfo), cmpErrorInfo);
}

int fixBitErrors(unsigned char *msg, int bits, int maxfix, int *fixedbits) {
    struct errorinfo *pei;
    struct errorinfo ei;
    int bitpos, offset, i, res;

    memset(&ei, 0, sizeof(struct errorinfo));
    ei.syndrome = modesChecksum(msg, bits);

    pei = bsearch(&ei, bitErrorTable, NERRORINFO,
                  sizeof(struct errorinfo), cmpErrorInfo);
    if (pei == NULL) return 0;

    if (pei->bits > maxfix) return 0;

    offset = MODES_LONG_MSG_BITS - bits;
    for (i = 0; i < pei->bits; i++) {
        bitpos = pei->pos[i] - offset;
        if ((bitpos < 0) || (bitpos >= bits)) return 0;
    }

    res = 0;
    for (i = 0; i < pei->bits; i++) {
        bitpos = pei->pos[i] - offset;
        msg[bitpos >> 3] ^= (1 << (7 - (bitpos & 7)));
        if (fixedbits) {
            fixedbits[res++] = bitpos;
        } else {
            res++;
        }
    }
    return res;
}

uint32_t ICAOCacheHashAddress(uint32_t a) {
    a = ((a >> 16) ^ a) * 0x45d9f3b;
    a = ((a >> 16) ^ a) * 0x45d9f3b;
    a = ((a >> 16) ^ a);
    return a & (MODES_ICAO_CACHE_LEN-1);
}

void addRecentlySeenICAOAddr(uint32_t addr) {
    uint32_t h = ICAOCacheHashAddress(addr);
    Modes.icao_cache[h*2] = addr;
    Modes.icao_cache[h*2+1] = (uint32_t) time(NULL);
}

int ICAOAddressWasRecentlySeen(uint32_t addr) {
    uint32_t h = ICAOCacheHashAddress(addr);
    uint32_t a = Modes.icao_cache[h*2];
    uint32_t t = Modes.icao_cache[h*2+1];

    return a && a == addr && time(NULL)-t <= MODES_ICAO_CACHE_TTL;
}

int bruteForceAP(unsigned char *msg, struct modesMessage *mm) {
    unsigned char aux[MODES_LONG_MSG_BYTES];
    int msgtype = mm->msgtype;
    int msgbits = mm->msgbits;

    if (msgtype == 0 || msgtype == 4 || msgtype == 5 || msgtype == 16 ||
        msgtype == 20 || msgtype == 21 || msgtype == 24)
    {
        uint32_t addr;
        uint32_t crc;
        int lastbyte = (msgbits/8)-1;

        memcpy(aux, msg, msgbits/8);

        crc = modesComputeCRC(aux, msgbits);
        aux[lastbyte] ^= crc & 0xff;
        aux[lastbyte-1] ^= (crc >> 8) & 0xff;
        aux[lastbyte-2] ^= (crc >> 16) & 0xff;

        addr = aux[lastbyte] | (aux[lastbyte-1] << 8) | (aux[lastbyte-2] << 16);
        if (ICAOAddressWasRecentlySeen(addr)) {
            mm->aa1 = aux[lastbyte-2];
            mm->aa2 = aux[lastbyte-1];
            mm->aa3 = aux[lastbyte];
            return 1;
        }
    }
    return 0;
}

int decodeAC13Field(unsigned char *msg, int *unit) {
    int m_bit = msg[3] & (1<<6);
    int q_bit = msg[3] & (1<<4);

    if (!m_bit) {
        *unit = MODES_UNIT_FEET;
        if (q_bit) {
            int n = ((msg[2]&31)<<6) |
                    ((msg[3]&0x80)>>2) |
                    ((msg[3]&0x20)>>1) |
                     (msg[3]&15);
            return n*25-1000;
        }
    } else {
        *unit = MODES_UNIT_METERS;
    }
    return 0;
}

int decodeAC12Field(unsigned char *msg, int *unit) {
    int q_bit = msg[5] & 1;

    if (q_bit) {
        *unit = MODES_UNIT_FEET;
        int n = ((msg[5]>>1)<<4) | ((msg[6]&0xF0) >> 4);
        return n*25-1000;
    } else {
        return 0;
    }
}

void decodeModesMessage(struct modesMessage *mm, unsigned char *msg) {
    char *ais_charset = "?ABCDEFGHIJKLMNOPQRSTUVWXYZ????? ???????????????0123456789??????";

    memcpy(mm->msg, msg, MODES_LONG_MSG_BYTES);
    msg = mm->msg;

    mm->msgtype = msg[0]>>3;
    mm->msgbits = modesMessageLenByType(mm->msgtype);

    mm->crc = modesChecksum(msg, mm->msgbits);

    mm->errorbit = -1;
    mm->iid = 0;
    mm->crcok = (mm->crc == 0);

    if (!mm->crcok && Modes.fix_errors &&
        (mm->msgtype == 11 || mm->msgtype == 17 || mm->msgtype == 18))
    {
        int maxfix = Modes.aggressive ? MODES_MAX_BITERRORS : 1;
        int fixedbits[MODES_MAX_BITERRORS];
        int nfixed = fixBitErrors(msg, mm->msgbits, maxfix, fixedbits);
        if (nfixed > 0) {
            mm->crc = modesChecksum(msg, mm->msgbits);
            mm->crcok = (mm->crc == 0);
            mm->errorbit = fixedbits[0];
            if (nfixed == 1) {
                Modes.stat_single_bit_fix++;
            } else {
                Modes.stat_two_bits_fix++;
            }
        }
    }

    mm->ca = msg[0] & 7;
    mm->aa1 = msg[1];
    mm->aa2 = msg[2];
    mm->aa3 = msg[3];
    mm->metype = msg[4] >> 3;
    mm->mesub = msg[4] & 7;
    mm->fs = msg[0] & 7;
    mm->dr = msg[1] >> 3 & 31;
    mm->um = ((msg[1] & 7)<<3) | msg[2]>>5;

    {
        int a,b,c,d;
        a = ((msg[3] & 0x80) >> 5) | ((msg[2] & 0x02) >> 0) | ((msg[2] & 0x08) >> 3);
        b = ((msg[3] & 0x02) << 1) | ((msg[3] & 0x08) >> 2) | ((msg[3] & 0x20) >> 5);
        c = ((msg[2] & 0x01) << 2) | ((msg[2] & 0x04) >> 1) | ((msg[2] & 0x10) >> 4);
        d = ((msg[3] & 0x01) << 2) | ((msg[3] & 0x04) >> 1) | ((msg[3] & 0x10) >> 4);
        mm->identity = a*1000 + b*100 + c*10 + d;
    }

    if (mm->msgtype != 11 && mm->msgtype != 17 && mm->msgtype != 18) {
        if (bruteForceAP(msg, mm)) {
            mm->crcok = 1;
        } else {
            mm->crcok = 0;
        }
    } else {
        uint32_t addr = (mm->aa1 << 16) | (mm->aa2 << 8) | mm->aa3;
        if (mm->crcok && mm->errorbit == -1) {
            addRecentlySeenICAOAddr(addr);
        }
        if (mm->msgtype == 11 && !mm->crcok && mm->crc < 80) {
            if (ICAOAddressWasRecentlySeen(addr)) {
                mm->iid = mm->crc;
                mm->crcok = 1;
            }
        }
    }

    if (mm->msgtype == 0 || mm->msgtype == 4 ||
        mm->msgtype == 16 || mm->msgtype == 20) {
        mm->altitude = decodeAC13Field(msg, &mm->unit);
    }

    if (mm->msgtype == 17 || mm->msgtype == 18) {
        if (mm->metype >= 1 && mm->metype <= 4) {
            mm->aircraft_type = mm->metype-1;
            mm->flight[0] = ais_charset[msg[5]>>2];
            mm->flight[1] = ais_charset[((msg[5]&3)<<4)|(msg[6]>>4)];
            mm->flight[2] = ais_charset[((msg[6]&15)<<2)|(msg[7]>>6)];
            mm->flight[3] = ais_charset[msg[7]&63];
            mm->flight[4] = ais_charset[msg[8]>>2];
            mm->flight[5] = ais_charset[((msg[8]&3)<<4)|(msg[9]>>4)];
            mm->flight[6] = ais_charset[((msg[9]&15)<<2)|(msg[10]>>6)];
            mm->flight[7] = ais_charset[msg[10]&63];
            mm->flight[8] = '\0';
        } else if (mm->metype >= 5 && mm->metype <= 8) {
            mm->movement = ((msg[4] & 0x07) << 4) | (msg[5] >> 4);
            mm->movement_valid = (mm->movement != 0);
            mm->ground_track_valid = (msg[5] >> 3) & 1;
            mm->ground_track = ((msg[5] & 0x07) << 4) | (msg[6] >> 4);
            mm->ground_track = mm->ground_track * 360 / 128;
            mm->fflag = (msg[6] >> 2) & 1;
            mm->tflag = (msg[6] >> 3) & 1;
            mm->raw_latitude = ((msg[6] & 3) << 15) | (msg[7] << 7) | (msg[8] >> 1);
            mm->raw_longitude = ((msg[8] & 1) << 16) | (msg[9] << 8) | msg[10];
        } else if (mm->metype >= 9 && mm->metype <= 18) {
            mm->fflag = msg[6] & (1<<2);
            mm->tflag = msg[6] & (1<<3);
            mm->altitude = decodeAC12Field(msg, &mm->unit);
            mm->raw_latitude = ((msg[6] & 3) << 15) | (msg[7] << 7) | (msg[8] >> 1);
            mm->raw_longitude = ((msg[8]&1) << 16) | (msg[9] << 8) | msg[10];
        } else if (mm->metype == 19 && mm->mesub >= 1 && mm->mesub <= 4) {
            if (mm->mesub == 1 || mm->mesub == 2) {
                mm->ew_dir = (msg[5]&4) >> 2;
                mm->ew_velocity = ((msg[5]&3) << 8) | msg[6];
                mm->ns_dir = (msg[7]&0x80) >> 7;
                mm->ns_velocity = ((msg[7]&0x7f) << 3) | ((msg[8]&0xe0) >> 5);
                mm->vert_rate_source = (msg[8]&0x10) >> 4;
                mm->vert_rate_sign = (msg[8]&0x8) >> 3;
                mm->vert_rate = ((msg[8]&7) << 6) | ((msg[9]&0xfc) >> 2);
                mm->velocity = sqrt(mm->ns_velocity*mm->ns_velocity+
                                    mm->ew_velocity*mm->ew_velocity);
                if (mm->velocity) {
                    int ewv = mm->ew_velocity;
                    int nsv = mm->ns_velocity;
                    double heading;

                    if (mm->ew_dir) ewv *= -1;
                    if (mm->ns_dir) nsv *= -1;
                    heading = atan2(ewv, nsv);
                    mm->heading = heading * 360 / (M_PI*2);
                    if (mm->heading < 0) mm->heading += 360;
                } else {
                    mm->heading = 0;
                }
            } else if (mm->mesub == 3 || mm->mesub == 4) {
                mm->heading_is_valid = msg[5] & (1<<2);
                mm->heading = (360.0/128) * (((msg[5] & 3) << 5) | (msg[6] >> 3));
            }
        }
    }
    mm->phase_corrected = 0;
}

/* Turn I/Q samples into the magnitude vector. */
void computeMagnitudeVector(void) {
    uint16_t *m = Modes.magnitude;
    unsigned char *p = Modes.data;
    uint32_t j;

    for (j = 0; j < Modes.data_len; j += 2) {
        int i = p[j]-127;
        int q = p[j+1]-127;

        if (i < 0) i = -i;
        if (q < 0) q = -q;
        m[j/2] = Modes.maglut[i*129+q];
    }
}

uint16_t scaleSample(uint16_t v, uint16_t scale) {
    uint32_t result = (uint32_t)v * scale / 16384;
    return (result > 65535) ? 65535 : (uint16_t)result;
}

void applyPhaseCorrection(uint16_t *m) {
    int j;

    uint32_t onTime = m[0] + m[2] + m[7] + m[9];
    uint32_t early = (m[-1] + m[6]) * 2;
    uint32_t late = (m[3] + m[10]) * 2;

    if (early > late) {
        uint16_t scaleUp = 16384 + 16384 * early / (early + onTime);
        uint16_t scaleDown = 16384 - 16384 * early / (early + onTime);

        m[MODES_PREAMBLE_US*2 + MODES_LONG_MSG_BITS*2 - 1] =
            scaleSample(m[MODES_PREAMBLE_US*2 + MODES_LONG_MSG_BITS*2 - 1], scaleUp);

        for (j = MODES_PREAMBLE_US*2 + MODES_LONG_MSG_BITS*2 - 2;
             j > MODES_PREAMBLE_US*2; j -= 2) {
            if (m[j] > m[j+1]) {
                m[j-1] = scaleSample(m[j-1], scaleDown);
            } else {
                m[j-1] = scaleSample(m[j-1], scaleUp);
            }
        }
    } else {
        uint16_t scaleUp = 16384 + 16384 * late / (late + onTime);
        uint16_t scaleDown = 16384 - 16384 * late / (late + onTime);

        m[MODES_PREAMBLE_US*2] = scaleSample(m[MODES_PREAMBLE_US*2], scaleUp);

        for (j = MODES_PREAMBLE_US*2;
             j < MODES_PREAMBLE_US*2 + MODES_LONG_MSG_BITS*2 - 2; j += 2) {
            if (m[j] > m[j+1]) {
                m[j+2] = scaleSample(m[j+2], scaleUp);
            } else {
                m[j+2] = scaleSample(m[j+2], scaleDown);
            }
        }
    }
}

void detectModeS(uint16_t *m, uint32_t mlen) {
    unsigned char bits[MODES_LONG_MSG_BITS];
    unsigned char msg[MODES_LONG_MSG_BITS/2];
    uint16_t aux[MODES_LONG_MSG_BITS*2];
    uint32_t j;
    int use_correction = 0;

    for (j = 0; j < mlen - MODES_FULL_LEN*2; j++) {
        int low, high, delta, i, errors;
        int good_message = 0;

        if (use_correction) goto good_preamble;

        if (!(m[j] > m[j+1] &&
            m[j+1] < m[j+2] &&
            m[j+2] > m[j+3] &&
            m[j+3] < m[j] &&
            m[j+4] < m[j] &&
            m[j+5] < m[j] &&
            m[j+6] < m[j] &&
            m[j+7] > m[j+8] &&
            m[j+8] < m[j+9] &&
            m[j+9] > m[j+6]))
        {
            if (Modes.debug & MODES_DEBUG_NOPREAMBLE &&
                m[j] > MODES_DEBUG_NOPREAMBLE_LEVEL)
                dumpRawMessage("Unexpected ratio among first 10 samples",
                    msg, m, j);
            continue;
        }

        high = (m[j]+m[j+2]+m[j+7]+m[j+9])/6;
        if (m[j+4] >= high || m[j+5] >= high)
        {
            if (Modes.debug & MODES_DEBUG_NOPREAMBLE &&
                m[j] > MODES_DEBUG_NOPREAMBLE_LEVEL)
                dumpRawMessage("Too high level in samples between 3 and 6",
                    msg, m, j);
            continue;
        }

        if (m[j+11] >= high || m[j+12] >= high ||
            m[j+13] >= high || m[j+14] >= high)
        {
            if (Modes.debug & MODES_DEBUG_NOPREAMBLE &&
                m[j] > MODES_DEBUG_NOPREAMBLE_LEVEL)
                dumpRawMessage("Too high level in samples between 10 and 15",
                    msg, m, j);
            continue;
        }
        Modes.stat_valid_preamble++;

good_preamble:
        if (use_correction) {
            memcpy(aux, m+j+MODES_PREAMBLE_US*2, sizeof(aux));
            if (j) {
                applyPhaseCorrection(m+j);
                Modes.stat_out_of_phase++;
            }
        }

        errors = 0;
        for (i = 0; i < MODES_LONG_MSG_BITS*2; i += 2) {
            low = m[j+i+MODES_PREAMBLE_US*2];
            high = m[j+i+MODES_PREAMBLE_US*2+1];
            delta = low-high;
            if (delta < 0) delta = -delta;

            if (i > 0 && delta < 256) {
                bits[i/2] = bits[i/2-1];
            } else if (low == high) {
                bits[i/2] = 2; /* error */
                if (i < MODES_SHORT_MSG_BITS*2) errors++;
            } else if (low > high) {
                bits[i/2] = 1;
            } else {
                bits[i/2] = 0;
            }
        }

        if (use_correction)
            memcpy(m+j+MODES_PREAMBLE_US*2, aux, sizeof(aux));

        for (i = 0; i < MODES_LONG_MSG_BITS; i += 8) {
            msg[i/8] =
                bits[i]<<7 |
                bits[i+1]<<6 |
                bits[i+2]<<5 |
                bits[i+3]<<4 |
                bits[i+4]<<3 |
                bits[i+5]<<2 |
                bits[i+6]<<1 |
                bits[i+7];
        }

        int msgtype = msg[0]>>3;
        int msglen = modesMessageLenByType(msgtype)/8;

        delta = 0;
        for (i = 0; i < msglen*8*2; i += 2) {
            delta += abs(m[j+i+MODES_PREAMBLE_US*2]-
                         m[j+i+MODES_PREAMBLE_US*2+1]);
        }
        delta /= msglen*4;

        if (delta < 10*255) {
            use_correction = 0;
            continue;
        }

        if (errors == 0 || (Modes.aggressive && errors < 3)) {
            struct modesMessage mm;

            decodeModesMessage(&mm, msg);

            if (mm.crcok || use_correction) {
                if (errors == 0) Modes.stat_demodulated++;
                if (mm.errorbit == -1) {
                    if (mm.crcok)
                        Modes.stat_goodcrc++;
                    else
                        Modes.stat_badcrc++;
                } else {
                    Modes.stat_badcrc++;
                    Modes.stat_fixed++;
                    if (mm.errorbit < MODES_LONG_MSG_BITS)
                        Modes.stat_single_bit_fix++;
                    else
                        Modes.stat_two_bits_fix++;
                }
            }

            if (use_correction == 0) {
                if (Modes.debug & MODES_DEBUG_DEMOD)
                    dumpRawMessage("Demodulated with 0 errors", msg, m, j);
                else if (Modes.debug & MODES_DEBUG_BADCRC &&
                         mm.msgtype == 17 &&
                         (!mm.crcok || mm.errorbit != -1))
                    dumpRawMessage("Decoded with bad CRC", msg, m, j);
                else if (Modes.debug & MODES_DEBUG_GOODCRC && mm.crcok &&
                         mm.errorbit == -1)
                    dumpRawMessage("Decoded with good CRC", msg, m, j);
            }

            if (mm.crcok) {
                j += (MODES_PREAMBLE_US+(msglen*8))*2;
                good_message = 1;
                if (use_correction)
                    mm.phase_corrected = 1;
            }

            useModesMessage(&mm);
        } else {
            if (Modes.debug & MODES_DEBUG_DEMODERR && use_correction) {
                printf("The following message has %d demod errors\n", errors);
                dumpRawMessage("Demodulated with errors", msg, m, j);
            }
        }

        if (!good_message && !use_correction) {
            j--;
            use_correction = 1;
        } else {
            use_correction = 0;
        }
    }
}

void useModesMessage(struct modesMessage *mm) {
    if (Modes.net && (Modes.check_crc == 0 || mm->crcok)) {
        modesSendRawOutput(mm);
    }
}

/* ============================= Networking ================================= */

#define MODES_NET_SERVICES_NUM 1
struct {
    char *descr;
    int *socket;
    int port;
} modesNetServices[MODES_NET_SERVICES_NUM] = {
    {"Raw TCP output", &Modes.ros, MODES_NET_OUTPUT_RAW_PORT}
};

void modesInitNet(void) {
    int j;

    memset(Modes.clients, 0, sizeof(Modes.clients));
    Modes.maxfd = -1;

    for (j = 0; j < MODES_NET_SERVICES_NUM; j++) {
        int s = anetTcpServer(Modes.aneterr, modesNetServices[j].port, NULL);
        if (s == -1) {
            fprintf(stderr, "Error opening the listening port %d (%s): %s\n",
                modesNetServices[j].port,
                modesNetServices[j].descr,
                strerror(errno));
            exit(1);
        }
        anetNonBlock(Modes.aneterr, s);
        *modesNetServices[j].socket = s;
    }

    signal(SIGPIPE, SIG_IGN);
}

void modesFreeClient(int fd) {
    close(fd);
    free(Modes.clients[fd]);
    Modes.clients[fd] = NULL;

    if (Modes.maxfd == fd) {
        int j;
        Modes.maxfd = -1;
        for (j = fd-1; j >= 0; j--) {
            if (Modes.clients[j]) {
                Modes.maxfd = j;
                break;
            }
        }
    }
}

void modesSendAllClients(int service, void *msg, int len) {
    int j;
    struct client *c;

    for (j = 0; j <= Modes.maxfd; j++) {
        c = Modes.clients[j];
        if (c && c->service == service) {
            int nwritten = write(j, msg, len);
            if (nwritten != len) {
                modesFreeClient(j);
            }
        }
    }
}

void modesSendRawOutput(struct modesMessage *mm) {
    char msg[128], *p = msg;
    int j;

    *p++ = '*';
    for (j = 0; j < mm->msgbits/8; j++) {
        sprintf(p, "%02X", mm->msg[j]);
        p += 2;
    }
    *p++ = ';';
    *p++ = '\n';
    modesSendAllClients(Modes.ros, msg, p-msg);
}

void modesAcceptClients(void) {
    int fd, port;
    unsigned int j;
    struct client *c;

    for (j = 0; j < MODES_NET_SERVICES_NUM; j++) {
        fd = anetTcpAccept(Modes.aneterr, *modesNetServices[j].socket,
                           NULL, &port);
        if (fd == -1) {
            if (Modes.debug & MODES_DEBUG_NET && errno != EAGAIN)
                printf("Accept %d: %s\n", *modesNetServices[j].socket,
                       strerror(errno));
            continue;
        }

        if (fd >= MODES_NET_MAX_FD) {
            close(fd);
            return;
        }

        anetNonBlock(Modes.aneterr, fd);
        c = malloc(sizeof(*c));
        c->service = *modesNetServices[j].socket;
        c->fd = fd;
        c->buflen = 0;
        Modes.clients[fd] = c;
        anetSetSendBuffer(Modes.aneterr, fd, MODES_NET_SNDBUF_SIZE);

        if (Modes.maxfd < fd) Modes.maxfd = fd;

        if (Modes.debug & MODES_DEBUG_NET)
            printf("Created new client %d\n", fd);
    }
}

void backgroundTasks(void) {
    /* If our parent (the adsb tracker that fork()/exec()'d us) has exited, we
     * get reparented to init/launchd (pid 1). Shut down so we release the
     * RTL-SDR device instead of lingering as an orphan that blocks the next
     * run. SIGPIPE is ignored (see modesInitNet), so a broken output socket
     * alone never terminates us -- this is the actual cleanup path. */
    if (getppid() == 1) {
        fprintf(stderr, "Parent process exited; releasing device and shutting down.\n");
        Modes.exit = 1;
        return;
    }
    if (Modes.net) {
        modesAcceptClients();
    }
}

/* ================================ Main ==================================== */

int main(int argc, char **argv) {
    int j;

    modesInitConfig();

    for (j = 1; j < argc; j++) {
        int more = j+1 < argc;

        if (!strcmp(argv[j],"--device-index") && more) {
            Modes.dev_index = atoi(argv[++j]);
        } else if (!strcmp(argv[j],"--gain") && more) {
            Modes.gain = atof(argv[++j])*10;
        } else if (!strcmp(argv[j],"--enable-agc")) {
            Modes.enable_agc++;
        } else if (!strcmp(argv[j],"--freq") && more) {
            Modes.freq = strtoll(argv[++j],NULL,10);
        } else if (!strcmp(argv[j],"--ppm") && more) {
            Modes.ppm_error = atoi(argv[++j]);
        } else if (!strcmp(argv[j],"--net-ro-port") && more) {
            modesNetServices[0].port = atoi(argv[++j]);
        } else if (!strcmp(argv[j],"--no-fix")) {
            Modes.fix_errors = 0;
        } else if (!strcmp(argv[j],"--no-crc-check")) {
            Modes.check_crc = 0;
        } else if (!strcmp(argv[j],"--aggressive")) {
            Modes.aggressive++;
        } else {
            fprintf(stderr,
                "Unknown or not enough arguments for option '%s'.\n\n",
                argv[j]);
            fprintf(stderr,
                "Options:\n"
                "  --device-index <n>   Select RTL device (default: 0)\n"
                "  --gain <db>          Set gain (default: max; use -100 for AGC)\n"
                "  --enable-agc         Enable Automatic Gain Control\n"
                "  --freq <hz>          Set frequency (default: 1090 MHz)\n"
                "  --ppm <error>        Set receiver PPM error (default: 0)\n"
                "  --net-ro-port <port> Raw output port (default: 30002)\n"
                "  --no-fix             Disable single-bit error correction\n"
                "  --no-crc-check       Accept messages with bad CRC\n"
                "  --aggressive         Try harder to decode (may increase errors)\n");
            exit(1);
        }
    }

    Modes.net = 1;

    modesInit();
    modesInitRTLSDR();
    modesInitNet();

    pthread_create(&Modes.reader_thread, NULL, readerThreadEntryPoint, NULL);

    pthread_mutex_lock(&Modes.data_mutex);
    while(1) {
        if (!Modes.data_ready) {
            pthread_cond_wait(&Modes.data_cond, &Modes.data_mutex);
            continue;
        }
        computeMagnitudeVector();

        Modes.data_ready = 0;
        pthread_cond_signal(&Modes.data_cond);

        pthread_mutex_unlock(&Modes.data_mutex);
        detectModeS(Modes.magnitude, Modes.data_len/2);
        backgroundTasks();
        pthread_mutex_lock(&Modes.data_mutex);
        if (Modes.exit) break;
    }

    rtlsdr_close(Modes.dev);
    return 0;
}
