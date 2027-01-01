#include "thread_comm.h"
#include "calibration.h"
#include "moisture.h"
#include "moisture_capture.h"

#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <openthread.h>
#include <openthread/ip6.h>
#include <openthread/link.h>
#include <openthread/srp_client.h>
#include <openthread/thread.h>
#include <openthread/udp.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#define COMM_PORT 4242
#define PAYLOAD_SIZE 256
BUILD_ASSERT(MOISTURE_SAMPLE_COUNT == 10, "Raw DATA format requires ten samples");
/* Sensor-owned interval, announced to the collector in OPEN_ACK. */
#define SAMPLE_INTERVAL_MS 1200000U
#define SESSION_TIMEOUT_MS (SAMPLE_INTERVAL_MS + 300000U)
#define RETRY_MS 5000
#define MAX_ATTEMPTS 3

struct received_message {
    otSockAddr peer;
    char text[PAYLOAD_SIZE];
};

struct sample_result {
    uint32_t session;
    struct moisture_samples samples;
    int error;
};

K_MSGQ_DEFINE(receive_queue, sizeof(struct received_message), 8, 4);
K_MSGQ_DEFINE(sample_requests, sizeof(uint32_t), 1, 4);
K_MSGQ_DEFINE(sample_results, sizeof(struct sample_result), 1, 4);

static otInstance *instance;
static otUdpSocket socket;
static char node_id[17];
static char host_name[24];
static const otDnsTxtEntry service_txt[] = {
    { .mKey = "version", .mValue = (const uint8_t *)"2", .mValueLength = 1 },
};
static otSrpClientService service = {
    .mName = "_moisture._udp",
    .mInstanceName = host_name,
    .mPort = COMM_PORT,
    .mTxtEntries = service_txt,
    .mNumTxtEntries = 1,
};
static atomic_t dropped_count;
/* Session state belongs exclusively to the caller of thread_comm_poll(). */
static bool active;
static otSockAddr peer;
static uint32_t request_id;
static uint32_t session_id;
static uint32_t sequence;
static int64_t last_contact;
static int64_t next_sample;
static uint32_t cal_sent, cal_acked;
static int64_t cal_retry;
static unsigned cal_delay;
static bool sampling;
static bool pending;
static char pending_payload[PAYLOAD_SIZE];
static unsigned int attempts;
static int64_t next_retry;
static int64_t next_status;
static bool terminal_was_open;

static void sensor_worker(void *a, void *b, void *c)
{
    struct sample_result result;

    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);
    for (;;) {
        k_msgq_get(&sample_requests, &result.session, K_FOREVER);
        result.error = ping_moisture_sensor(&result.samples);
        k_msgq_put(&sample_results, &result, K_FOREVER);
    }
}

K_THREAD_DEFINE(sensor_thread, 2048, sensor_worker, NULL, NULL, NULL, 7, 0, 0);

/* Only copy packets here. Parsing, sampling and printing stay outside OT context. */
static void receive_message(void *context, otMessage *message, const otMessageInfo *info)
{
    struct received_message received = {
        .peer = { .mAddress = info->mPeerAddr, .mPort = info->mPeerPort },
    };
    uint16_t offset = otMessageGetOffset(message);
    uint16_t length = otMessageGetLength(message) - offset;

    ARG_UNUSED(context);
    if (length == 0 || length >= sizeof(received.text) ||
        otMessageRead(message, offset, received.text, length) != length ||
        memchr(received.text, '\0', length) != NULL) {
        atomic_inc(&dropped_count);
        return;
    }
    if (k_msgq_put(&receive_queue, &received, K_NO_WAIT) != 0) {
        atomic_inc(&dropped_count);
    }
}

/* Caller holds OpenThread's mutex; queued does not mean acknowledged. */
static otError send_text(const otSockAddr *destination, const char *text)
{
    otMessageInfo info = {
        .mPeerAddr = destination->mAddress,
        .mPeerPort = destination->mPort,
        .mHopLimit = 64,
    };
    otMessage *message = otUdpNewMessage(instance, NULL);
    otError error;

    if (message == NULL) {
        return OT_ERROR_NO_BUFS;
    }
    error = otMessageAppend(message, text, (uint16_t)strlen(text));
    if (error == OT_ERROR_NONE) {
        error = otUdpSend(instance, &socket, message, &info);
    }
    if (error != OT_ERROR_NONE) {
        otMessageFree(message);
    }
    return error;
}

/* Strict decimal parser: rejects overflow, signs and trailing garbage. */
static bool read_number(const char **cursor, const char *prefix, uint32_t *value)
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

static bool same_peer(const otSockAddr *other)
{
    return peer.mPort == other->mPort &&
           otIp6IsAddressEqual(&peer.mAddress, &other->mAddress);
}

/* Caller holds OpenThread's mutex. */
static void handle_message(const struct received_message *received, int64_t now)
{
    const char *cursor = received->text;
    uint32_t request;
    uint32_t session;
    uint32_t ack_sequence;

    if (read_number(&cursor, "OPEN version=2 request=", &request) && *cursor == '\0') {
        char reply[PAYLOAD_SIZE];

        /* An active receiver owns the session until expiry. */
        if (active && !same_peer(&received->peer)) {
            (void)send_text(&received->peer, "ERROR busy");
            return;
        }
        if (!active || request != request_id) {
            uint32_t previous = session_id;
            do {
                session_id = sys_rand32_get();
            } while (session_id == 0 || session_id == previous);
            peer = received->peer;
            request_id = request;
            sequence = 0;
            cal_retry = 0;
            pending = false;
            next_sample = now;
            active = true;
        }
        last_contact = now;
        int length = snprintk(reply, sizeof(reply),
                 "OPEN_ACK version=2 request=%" PRIu32 " session=%" PRIu32
                 " interval_ms=%u node=%s",
                 request_id, session_id, SAMPLE_INTERVAL_MS, node_id);
        if (length < 0 || (size_t)length >= sizeof(reply)) {
            return;
        }
        int32_t dry, wet;
        if (calibration_get_limits(&dry, &wet)) {
            size_t remaining = sizeof(reply) - (size_t)length;
            int written = snprintk(reply + length, remaining,
                                   " dry_1e4_us=%" PRId32 " wet_1e4_us=%" PRId32,
                                   dry, wet);
            if (written < 0 || (size_t)written >= remaining) {
                reply[length] = '\0';
            }
        }
        (void)send_text(&peer, reply);
        return;
    }

    cursor = received->text;
    if (active && same_peer(&received->peer) &&
        read_number(&cursor, "CAL_ACK session=", &session) &&
        read_number(&cursor, " seq=", &ack_sequence) && *cursor == '\0' &&
        session == session_id && ack_sequence == cal_sent) {
        cal_acked = ack_sequence;
        return;
    }
    cursor = received->text;
    if (active && same_peer(&received->peer) &&
        read_number(&cursor, "DATA_ACK session=", &session) &&
        read_number(&cursor, " seq=", &ack_sequence) && *cursor == '\0' &&
        session == session_id && pending && ack_sequence == sequence) {
        pending = false;
        last_contact = now;
    }
}

int thread_comm_init(void)
{
    otSockAddr local = { .mPort = COMM_PORT };
    otError error;

    instance = openthread_get_default_instance();
    if (instance == NULL) {
        return -ENODEV;
    }
    openthread_mutex_lock();
    const otExtAddress *address = otLinkGetExtendedAddress(instance);
    for (size_t i = 0; i < sizeof(address->m8); ++i) {
        snprintk(&node_id[i * 2], 3, "%02x", address->m8[i]);
    }
    snprintk(host_name, sizeof(host_name), "moist-%s", node_id);
    error = otUdpOpen(instance, &socket, receive_message, NULL);
    if (error == OT_ERROR_NONE) {
        error = otUdpBind(instance, &socket, &local, OT_NETIF_THREAD_INTERNAL);
        if (error == OT_ERROR_NONE) {
            error = otSrpClientSetHostName(instance, host_name);
        }
        if (error == OT_ERROR_NONE) {
            error = otSrpClientEnableAutoHostAddress(instance);
        }
        if (error == OT_ERROR_NONE) {
            error = otSrpClientAddService(instance, &service);
        }
        if (error == OT_ERROR_NONE) {
            otSrpClientEnableAutoStartMode(instance, NULL, NULL);
        } else {
            (void)otUdpClose(instance, &socket);
        }
    }
    openthread_mutex_unlock();
    return error == OT_ERROR_NONE ? 0 : -EIO;
}

void thread_comm_poll(bool terminal_open)
{
    struct received_message received;
    struct sample_result result;
    int64_t now = k_uptime_get();
    bool attempted_send = false;
    otError send_error = OT_ERROR_NONE;
    otDeviceRole role;
    otSrpClientItemState srp_state;

    openthread_mutex_lock();
    role = otThreadGetDeviceRole(instance);
    srp_state = service.mState;
    bool attached = role == OT_DEVICE_ROLE_CHILD;
    if (!attached || (active && now - last_contact >= SESSION_TIMEOUT_MS)) {
        active = false;
        pending = false;
    }
    while (k_msgq_get(&receive_queue, &received, K_NO_WAIT) == 0) {
        if (attached) {
            handle_message(&received, now);
        }
    }
    if (active) {
        int32_t dry, wet;
        bool wet_changed;
        uint32_t rev = calibration_update(&dry, &wet, &wet_changed);
        if (rev != cal_acked && (rev != cal_sent || now >= cal_retry)) {
            char msg[PAYLOAD_SIZE];
            snprintk(msg, sizeof(msg), "CAL node=%s session=%" PRIu32 " seq=%" PRIu32
                     " changed=%s dry_1e4_us=%d wet_1e4_us=%d", node_id, session_id,
                     rev, wet_changed ? "wet" : "dry", dry, wet);
            (void)send_text(&peer, msg);
            cal_delay = rev != cal_sent ? 5000U : MIN(cal_delay * 2U, 60000U);
            cal_sent = rev;
            cal_retry = now + cal_delay;
        }
    }
    openthread_mutex_unlock();

    /* No OT mutex while the worker performs the sensor's discharge delays. */
    while (k_msgq_get(&sample_results, &result, K_NO_WAIT) == 0) {
        sampling = false;
        if (!active || result.session != session_id) {
            continue;
        }
        int length = snprintk(pending_payload, sizeof(pending_payload),
            "DATA version=2 node=%s session=%" PRIu32 " seq=%" PRIu32 " status=%d us=",
            node_id, session_id, ++sequence, result.error);
        for (int i = 0; i < MOISTURE_SAMPLE_COUNT && length >= 0 &&
             (size_t)length < sizeof(pending_payload); ++i) {
            int64_t ticks = result.samples.elapsed_ticks[i];
            size_t remaining = sizeof(pending_payload) - (size_t)length;
            int written;
            if (ticks < 0) {
                written = snprintk(pending_payload + length, remaining, "%s-1", i ? "," : "");
            } else {
                /* 1/16 us = 0.0625 us, represented exactly without float printf. */
                written = snprintk(pending_payload + length, remaining,
                    "%s%" PRId64 ".%04" PRId64, i ? "," : "",
                    ticks / MOISTURE_TICKS_PER_US,
                    (ticks % MOISTURE_TICKS_PER_US) * (10000 / MOISTURE_TICKS_PER_US));
            }
            if (written < 0) {
                length = -1;
                break;
            }
            length += written;
        }
        if (length < 0 || (size_t)length >= sizeof(pending_payload)) {
            pending = false;
            continue;
        }
        pending = true;
        attempts = 0;
        next_retry = now;
    }
    if (active && !sampling && !pending && now >= next_sample) {
        if (k_msgq_put(&sample_requests, &session_id, K_NO_WAIT) == 0) {
            sampling = true;
            /* Fixed deadlines avoid adding measurement duration to the interval. */
            do {
                next_sample += SAMPLE_INTERVAL_MS;
            } while (next_sample <= now);
        }
    }
    if (active && pending && now >= next_retry) {
        if (attempts >= MAX_ATTEMPTS) {
            pending = false;
            if (terminal_open) {
                printk("Thread DATA seq=%" PRIu32 " not acknowledged; batch dropped\n", sequence);
            }
        } else {
            openthread_mutex_lock();
            send_error = send_text(&peer, pending_payload);
            openthread_mutex_unlock();
            ++attempts;
            next_retry = now + RETRY_MS;
            attempted_send = true;
        }
    }
    if (terminal_open && attempted_send) {
        printk("Thread TX seq=%" PRIu32 " attempt=%u error=%d (awaiting DATA_ACK)\n",
               sequence, attempts, send_error);
    }
    if (terminal_open && (!terminal_was_open || now >= next_status)) {
        printk("Thread node=%s role=%s state=%s SRP=%s host=%s dropped=%ld\n",
               node_id, otThreadDeviceRoleToString(role),
               active ? "SESSION_ACTIVE" : (attached ? "AVAILABLE" : "ATTACHING"),
               otSrpClientItemStateToString(srp_state), host_name,
               (long)atomic_get(&dropped_count));
        next_status = now + 10000;
    }
    terminal_was_open = terminal_open;
}
