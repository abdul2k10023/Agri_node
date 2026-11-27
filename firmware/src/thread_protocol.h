#ifndef MOIST_NODE_THREAD_PROTOCOL_H
#define MOIST_NODE_THREAD_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "moisture.h"

/* Bounded decimal parsing shared by sender and receiver. */
static inline bool read_number(const char **cursor, const char *prefix, uint32_t *value)
{
    const char *p = *cursor;
    uint32_t number = 0;
    size_t length = strlen(prefix);
    if (strncmp(p, prefix, length) != 0) {
        return false;
    }
    p += length;
    if (*p < '0' || *p > '9') {
        return false;
    }
    do {
        uint32_t digit = (uint32_t)(*p - '0');
        if (number > (UINT32_MAX - digit) / 10U) {
            return false;
        }
        number = number * 10U + digit;
        ++p;
    } while (*p >= '0' && *p <= '9');
    *cursor = p;
    *value = number;
    return true;
}

static inline bool read_node(const char **cursor, const char *prefix, char node[17])
{
    const char *p = *cursor;
    size_t length = strlen(prefix);
    if (strncmp(p, prefix, length) != 0) {
        return false;
    }
    p += length;
    for (unsigned int i = 0; i < 16; ++i) {
        if (!((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'f'))) {
            return false;
        }
        node[i] = p[i];
    }
    node[16] = '\0';
    *cursor = p + 16;
    return true;
}

static inline bool read_signed(const char **cursor, const char *prefix, int64_t *value)
{
    const char *p = *cursor;
    uint64_t number = 0;
    size_t length = strlen(prefix);
    if (strncmp(p, prefix, length) != 0) {
        return false;
    }
    p += length;
    bool negative = *p == '-';
    if (negative) {
        ++p;
    }
    uint64_t limit = negative ? (uint64_t)INT64_MAX + 1U : (uint64_t)INT64_MAX;
    if (*p < '0' || *p > '9') {
        return false;
    }
    do {
        uint64_t digit = (uint64_t)(*p - '0');
        if (number > (limit - digit) / 10U) {
            return false;
        }
        number = number * 10U + digit;
        ++p;
    } while (*p >= '0' && *p <= '9');
    *value = negative ? (number == (uint64_t)INT64_MAX + 1U ? INT64_MIN : -(int64_t)number)
                      : (int64_t)number;
    *cursor = p;
    return true;
}

struct sensor_packet {
    char node[17];
    uint32_t session;
    uint32_t sequence;
    int64_t status;
    struct moisture_samples samples;
};

static inline bool read_data(const char *text, struct sensor_packet *packet)
{
    const char *p = text;
    if (!read_node(&p, "DATA version=1 node=", packet->node) ||
        !read_number(&p, " session=", &packet->session) ||
        !read_number(&p, " seq=", &packet->sequence) ||
        !read_signed(&p, " status=", &packet->status) ||
        packet->status < INT32_MIN || packet->status > 0) {
        return false;
    }
    for (unsigned int i = 0; i < MOISTURE_SAMPLE_COUNT; ++i) {
        if (!read_signed(&p, i == 0 ? " us=" : ",", &packet->samples.elapsed_us[i]) ||
            packet->samples.elapsed_us[i] < -1) {
            return false;
        }
    }
    return *p == '\0';
}

#endif
