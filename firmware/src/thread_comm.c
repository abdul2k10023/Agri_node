#include "thread_comm.h"
#include "moisture.h"

#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <openthread.h>
#include <openthread/error.h>
#include <openthread/ip6.h>
#include <openthread/link.h>
#include <openthread/message.h>
#include <openthread/srp_client.h>
#include <openthread/thread.h>
#include <openthread/udp.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#define COMM_PORT 4242
#define PAYLOAD_SIZE 256
#define SAMPLE_INTERVAL_MS 300000U
#define SESSION_TIMEOUT_MS 900000
#define RETRY_MS 5000
#define MAX_ATTEMPTS 3

struct received_message {
    otSockAddr peer;
    char text[PAYLOAD_SIZE];
};

struct sample_result {
    uint32_t session;
    int64_t average_us;
    int moisture_pct;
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
    { .mKey = "version", .mValue = (const uint8_t *)"1", .mValueLength = 1 },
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
static bool sampling;
static bool pending;
static char pending_payload[PAYLOAD_SIZE];
static unsigned int attempts;
static int64_t next_retry;
static int64_t next_status;
static bool terminal_was_open;

/* Updated in OT context, copied under its mutex, printed outside its mutex. */
static uint32_t srp_callback_count;
static uint32_t srp_error_count;
static otError srp_last_result;
static otError srp_last_error;
static int64_t srp_last_error_ms;

struct srp_diagnostics {
    otSockAddr server;
    otSrpClientItemState host_state;
    bool running;
    bool auto_start;
    bool auto_address;
    unsigned int preferred_addresses;
    unsigned int preferred_nonlocal_addresses;
    uint16_t buffers_free;
    uint16_t buffers_total;
    uint16_t buffers_peak;
    uint32_t callbacks;
    uint32_t errors;
    otError last_result;
    otError last_error;
    int64_t last_error_ms;
};

static void srp_update(otError error, const otSrpClientHostInfo *host,
                       const otSrpClientService *services,
                       const otSrpClientService *removed_services, void *context)
{
    ARG_UNUSED(host);
    ARG_UNUSED(services);
    ARG_UNUSED(removed_services);
    ARG_UNUSED(context);

    ++srp_callback_count;
    srp_last_result = error;
    if (error != OT_ERROR_NONE) {
        ++srp_error_count;
        srp_last_error = error;
        srp_last_error_ms = k_uptime_get();
    }
}

/* Caller holds the OT mutex. These queries do not change registration state. */
static struct srp_diagnostics read_srp_diagnostics(void)
{
    const otSrpClientHostInfo *host = otSrpClientGetHostInfo(instance);
    otBufferInfo buffers;
    struct srp_diagnostics diag = {
        .server = *otSrpClientGetServerAddress(instance),
        .host_state = host->mState,
        .running = otSrpClientIsRunning(instance),
        .auto_start = otSrpClientIsAutoStartModeEnabled(instance),
        .auto_address = host->mAutoAddress,
        .callbacks = srp_callback_count,
        .errors = srp_error_count,
        .last_result = srp_last_result,
        .last_error = srp_last_error,
        .last_error_ms = srp_last_error_ms,
    };

    for (const otNetifAddress *addr = otIp6GetUnicastAddresses(instance);
         addr != NULL; addr = addr->mNext) {
        if (addr->mValid && addr->mPreferred) {
            ++diag.preferred_addresses;
            if (!otIp6IsLinkLocalUnicast(&addr->mAddress) && !addr->mMeshLocal) {
                ++diag.preferred_nonlocal_addresses;
            }
        }
    }
    otMessageGetBufferInfo(instance, &buffers);
    diag.buffers_free = buffers.mFreeBuffers;
    diag.buffers_total = buffers.mTotalBuffers;
    diag.buffers_peak = buffers.mMaxUsedBuffers;
    return diag;
}

static void sensor_worker(void *a, void *b, void *c)
{
    struct sample_result result;

    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);
    for (;;) {
        struct moisture_samples samples;
        struct moisture_summary summary;

        k_msgq_get(&sample_requests, &result.session, K_FOREVER);
        result.error = ping_moisture_sensor(&samples);
        int filter_error = moisture_filter_average(&samples, &summary);
        result.average_us = summary.average_us;
        result.moisture_pct = -1;
        if (filter_error < 0) {
            result.error = filter_error;
        } else {
            int percent = moisture_percent(summary.average_us);
            if (percent < 0) {
                result.error = percent;
            } else {
                result.moisture_pct = percent;
            }
        }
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
    uint32_t interval;
    uint32_t session;
    uint32_t ack_sequence;

    if (read_number(&cursor, "OPEN version=1 request=", &request) &&
        read_number(&cursor, " interval_ms=", &interval) && *cursor == '\0' &&
        interval == SAMPLE_INTERVAL_MS) {
        char reply[128];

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
            pending = false;
            next_sample = now;
            active = true;
        }
        last_contact = now;
        snprintk(reply, sizeof(reply),
                 "OPEN_ACK version=1 request=%" PRIu32 " session=%" PRIu32
                 " interval_ms=%u node=%s",
                 request_id, session_id, SAMPLE_INTERVAL_MS, node_id);
        (void)send_text(&peer, reply);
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
    otSrpClientSetCallback(instance, srp_update, NULL);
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
    bool report_status = terminal_open && (!terminal_was_open || now >= next_status);
    struct srp_diagnostics diag;

    openthread_mutex_lock();
    role = otThreadGetDeviceRole(instance);
    srp_state = service.mState;
    if (report_status) {
        diag = read_srp_diagnostics();
    }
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
    openthread_mutex_unlock();

    /* No OT mutex while the worker performs the sensor's discharge delays. */
    while (k_msgq_get(&sample_results, &result, K_NO_WAIT) == 0) {
        sampling = false;
        if (!active || result.session != session_id) {
            continue;
        }
        int length = snprintk(pending_payload, sizeof(pending_payload),
            "DATA version=2 node=%s session=%" PRIu32 " seq=%" PRIu32
            " status=%d average_us=%" PRId64 " moisture_pct=%d",
            node_id, session_id, ++sequence, result.error,
            result.average_us, result.moisture_pct);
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
    if (report_status) {
        char server_address[OT_IP6_ADDRESS_STRING_SIZE];

        otIp6AddressToString(&diag.server.mAddress, server_address, sizeof(server_address));
        printk("Thread node=%s role=%s state=%s SRP=%s host=%s dropped=%ld\n",
               node_id, otThreadDeviceRoleToString(role),
               active ? "SESSION_ACTIVE" : (attached ? "AVAILABLE" : "ATTACHING"),
               otSrpClientItemStateToString(srp_state), host_name,
               (long)atomic_get(&dropped_count));
        printk("SRP diag: running=%d auto_start=%d server=[%s]:%u host_state=%s auto_address=%d\n",
               diag.running, diag.auto_start, server_address, (unsigned int)diag.server.mPort,
               otSrpClientItemStateToString(diag.host_state), diag.auto_address);
        printk("SRP diag: preferred_addresses=%u preferred_nonlocal=%u OT_buffers_free=%u/%u peak_used=%u\n",
               diag.preferred_addresses, diag.preferred_nonlocal_addresses,
               (unsigned int)diag.buffers_free, (unsigned int)diag.buffers_total,
               (unsigned int)diag.buffers_peak);
        printk("SRP diag: callbacks=%" PRIu32 " errors=%" PRIu32 " last_result=%s last_error=%s error_uptime_ms=%" PRId64 "\n",
               diag.callbacks, diag.errors,
               diag.callbacks ? otThreadErrorToString(diag.last_result) : "not-yet",
               diag.errors ? otThreadErrorToString(diag.last_error) : "none",
               diag.last_error_ms);
        next_status = now + 10000;
    }
    terminal_was_open = terminal_open;
}
