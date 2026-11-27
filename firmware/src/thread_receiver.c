#include "thread_comm.h"
#include "thread_protocol.h"

#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <openthread.h>
#include <openthread/ip6.h>
#include <openthread/thread.h>
#include <openthread/udp.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#define COMM_PORT 4242
#define PAYLOAD_SIZE 256
#define MAX_SENDERS 8U
#define ENTRY_TIMEOUT_MS 960000

struct received_message {
    otSockAddr peer;
    char text[PAYLOAD_SIZE];
};

struct sender_entry {
    bool used;
    char node[17];
    otSockAddr peer;
    uint32_t request;
    uint32_t session;
    uint32_t last_sequence;
    int64_t last_seen;
};

K_MSGQ_DEFINE(receive_queue, sizeof(struct received_message), 8, 4);
static otInstance *instance;
static otUdpSocket socket;
static struct sender_entry senders[MAX_SENDERS];
static atomic_t dropped_count;
static int64_t next_status;
static bool terminal_was_open;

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

/* Caller holds OpenThread's mutex. OT takes message ownership on send success. */
static otError send_text(const otSockAddr *destination, const char *text)
{
    otMessageInfo info = {
        .mPeerAddr = destination->mAddress,
        .mPeerPort = destination->mPort,
        .mHopLimit = 64,
    };
    otMessage *message = otUdpNewMessage(instance, NULL);
    if (message == NULL) {
        return OT_ERROR_NO_BUFS;
    }
    otError error = otMessageAppend(message, text, (uint16_t)strlen(text));
    if (error == OT_ERROR_NONE) {
        error = otUdpSend(instance, &socket, message, &info);
    }
    if (error != OT_ERROR_NONE) {
        otMessageFree(message);
    }
    return error;
}

static bool same_peer(const otSockAddr *a, const otSockAddr *b)
{
    return a->mPort == b->mPort && otIp6IsAddressEqual(&a->mAddress, &b->mAddress);
}

static struct sender_entry *find_sender(const otSockAddr *peer, const char *node)
{
    for (unsigned int i = 0; i < MAX_SENDERS; ++i) {
        if (senders[i].used && strcmp(senders[i].node, node) == 0 &&
            same_peer(&senders[i].peer, peer)) {
            return &senders[i];
        }
    }
    return NULL;
}

static void send_open(struct sender_entry *sender)
{
    char text[80];
    snprintk(text, sizeof(text), "OPEN version=1 request=%" PRIu32 " interval_ms=300000",
             sender->request);
    (void)send_text(&sender->peer, text);
}

/* Returns true only for a new accepted DATA; duplicates are acknowledged too. */
static bool handle_message(const struct received_message *received, int64_t now)
{
    const char *cursor = received->text;
    char node[17];
    uint32_t request;
    uint32_t session;
    uint32_t interval;
    struct sender_entry *sender;
    struct sensor_packet packet;

    if (read_node(&cursor, "DISCOVER version=1 node=", node) && *cursor == '\0') {
        sender = find_sender(&received->peer, node);
        if (sender == NULL) {
            /* A reboot may change a sender's address; replace its old entry. */
            for (unsigned int i = 0; i < MAX_SENDERS; ++i) {
                if (senders[i].used && strcmp(senders[i].node, node) == 0) {
                    senders[i].used = false;
                }
            }
            for (unsigned int i = 0; i < MAX_SENDERS; ++i) {
                if (!senders[i].used) {
                    sender = &senders[i];
                    memset(sender, 0, sizeof(*sender));
                    sender->used = true;
                    memcpy(sender->node, node, sizeof(sender->node));
                    sender->peer = received->peer;
                    do {
                        sender->request = sys_rand32_get();
                    } while (sender->request == 0);
                    break;
                }
            }
        }
        if (sender != NULL) {
            sender->last_seen = now;
            send_open(sender);
        }
        return false;
    }

    cursor = received->text;
    if (read_number(&cursor, "OPEN_ACK version=1 request=", &request) &&
        read_number(&cursor, " session=", &session) && session != 0 &&
        read_number(&cursor, " interval_ms=", &interval) && interval == 300000U &&
        read_node(&cursor, " node=", node) && *cursor == '\0') {
        sender = find_sender(&received->peer, node);
        if (sender != NULL && sender->request == request) {
            if (sender->session != session) {
                sender->last_sequence = 0;
            }
            sender->session = session;
            sender->last_seen = now;
        }
        return false;
    }

    if (!read_data(received->text, &packet)) {
        return false;
    }
    sender = find_sender(&received->peer, packet.node);
    if (sender == NULL) {
        return false;
    }
    if (sender->session == 0 || sender->session != packet.session) {
        /* Recover a lost OPEN_ACK by requesting its idempotent retransmission. */
        send_open(sender);
        return false;
    }
    if (packet.sequence == 0) {
        return false;
    }
    char reply[80];
    snprintk(reply, sizeof(reply), "DATA_ACK session=%" PRIu32 " seq=%" PRIu32,
             packet.session, packet.sequence);
    (void)send_text(&sender->peer, reply);
    sender->last_seen = now;
    if (packet.sequence <= sender->last_sequence) {
        return false;
    }
    sender->last_sequence = packet.sequence;
    return true;
}

int thread_comm_init(void)
{
    otSockAddr local = { .mPort = COMM_PORT };
    instance = openthread_get_default_instance();
    if (instance == NULL) {
        return -ENODEV;
    }
    openthread_mutex_lock();
    otError error = otUdpOpen(instance, &socket, receive_message, NULL);
    if (error == OT_ERROR_NONE) {
        error = otUdpBind(instance, &socket, &local, OT_NETIF_THREAD_INTERNAL);
        if (error != OT_ERROR_NONE) {
            (void)otUdpClose(instance, &socket);
        }
    }
    openthread_mutex_unlock();
    return error == OT_ERROR_NONE ? 0 : -EIO;
}

void thread_comm_poll(bool terminal_open)
{
    struct received_message received;
    int64_t now = k_uptime_get();
    unsigned int count = 0;
    openthread_mutex_lock();
    otDeviceRole role = otThreadGetDeviceRole(instance);
    openthread_mutex_unlock();
    bool attached = role == OT_DEVICE_ROLE_CHILD || role == OT_DEVICE_ROLE_ROUTER ||
                    role == OT_DEVICE_ROLE_LEADER;
    for (unsigned int i = 0; i < MAX_SENDERS; ++i) {
        if (senders[i].used && (!attached || now - senders[i].last_seen >= ENTRY_TIMEOUT_MS)) {
            senders[i].used = false;
        }
    }
    while (k_msgq_get(&receive_queue, &received, K_NO_WAIT) == 0) {
        if (!attached) {
            continue;
        }
        openthread_mutex_lock();
        bool fresh = handle_message(&received, now);
        openthread_mutex_unlock();
        /* USB output cannot hold up OT processing while its mutex is held. */
        if (fresh && terminal_open) {
            printk("Thread RX %s\n", received.text);
        }
    }
    if (terminal_open && (!terminal_was_open || now >= next_status)) {
        for (unsigned int i = 0; i < MAX_SENDERS; ++i) {
            count += senders[i].used ? 1U : 0U;
        }
        printk("Thread receiver role=%s senders=%u/%u dropped=%ld\n",
               otThreadDeviceRoleToString(role), count, MAX_SENDERS,
               (long)atomic_get(&dropped_count));
        next_status = now + 10000;
    }
    terminal_was_open = terminal_open;
}
