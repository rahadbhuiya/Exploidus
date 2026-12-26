#include "pty.h"
#include "../mm/kmalloc.h"
#include "../proc/scheduler.h"
#include <string.h>

extern int vfs_bind_node_to_fd(vfs_node_t *node);

typedef struct {
    pty_t *pty;
    bool   is_master;
} pty_endpoint_t;

static pty_t g_ptys[PTY_MAX_DEVS];

void pty_init_table(void)
{
    memset(g_ptys, 0, sizeof(g_ptys));
}

static uint64_t ring_push(pty_ring_t *r, const uint8_t *src, uint64_t len)
{
    uint64_t wrote = 0;
    while (wrote < len && r->count < PTY_BUF_SIZE) {
        r->data[r->head] = src[wrote++];
        r->head = (r->head + 1) % PTY_BUF_SIZE;
        r->count++;
    }
    return wrote;
}

static uint64_t ring_pop(pty_ring_t *r, uint8_t *dst, uint64_t len)
{
    uint64_t got = 0;
    while (got < len && r->count > 0) {
        dst[got++] = r->data[r->tail];
        r->tail = (r->tail + 1) % PTY_BUF_SIZE;
        r->count--;
    }
    return got;
}

static int64_t pty_op_read(vfs_node_t *node, uint64_t offset, void *buf, uint64_t len)
{
    (void)offset;
    if (!node || !node->fs_data || !buf || len == 0) return 0;
    pty_endpoint_t *ep = (pty_endpoint_t *)node->fs_data;
    pty_t *p = ep->pty;
    if (!p || !p->in_use) return -1;

    pty_ring_t *rx = ep->is_master ? &p->s2m : &p->m2s;
    bool peer_open = ep->is_master ? p->slave_open : p->master_open;

    while (rx->count == 0) {
        if (!peer_open) return 0;
        sched_yield();
        peer_open = ep->is_master ? p->slave_open : p->master_open;
    }

    return (int64_t)ring_pop(rx, (uint8_t *)buf, len);
}

static int64_t pty_op_write(vfs_node_t *node, uint64_t offset, const void *buf, uint64_t len)
{
    (void)offset;
    if (!node || !node->fs_data || !buf || len == 0) return 0;
    pty_endpoint_t *ep = (pty_endpoint_t *)node->fs_data;
    pty_t *p = ep->pty;
    if (!p || !p->in_use) return -1;

    bool peer_open = ep->is_master ? p->slave_open : p->master_open;
    if (!peer_open) return -1;

    const uint8_t *src = (const uint8_t *)buf;
    pty_ring_t *tx = ep->is_master ? &p->m2s : &p->s2m;
    uint64_t total = 0;

    while (total < len) {
        if (tx->count >= PTY_BUF_SIZE) {
            peer_open = ep->is_master ? p->slave_open : p->master_open;
            if (!peer_open) return (total > 0) ? (int64_t)total : -1;
            sched_yield();
            continue;
        }
        uint64_t chunk = ring_push(tx, src + total, len - total);
        if (ep->is_master && p->echo && chunk > 0) {
            (void)ring_push(&p->s2m, src + total, chunk);
        }
        total += chunk;
    }
    return (int64_t)total;
}

static int pty_op_close(vfs_node_t *node)
{
    if (!node || !node->fs_data) return 0;
    pty_endpoint_t *ep = (pty_endpoint_t *)node->fs_data;
    pty_t *p = ep->pty;
    if (p) {
        if (ep->is_master) p->master_open = false;
        else               p->slave_open = false;
        if (!p->master_open && !p->slave_open) {
            p->in_use = false;
            ep->pty = NULL;
        }
    }
    return 0;
}

static const vfs_ops_t g_pty_ops = {
    .read  = pty_op_read,
    .write = pty_op_write,
    .close = pty_op_close,
};

int pty_set_echo(pty_t *p, bool echo)
{
    if (!p || !p->in_use) return -1;
    p->echo = echo;
    return 0;
}

static vfs_node_t *alloc_pty_node(const char *name, pty_t *p, bool is_master)
{
    vfs_node_t *node = (vfs_node_t *)kmalloc(sizeof(vfs_node_t));
    pty_endpoint_t *ep = (pty_endpoint_t *)kmalloc(sizeof(pty_endpoint_t));
    if (!node || !ep) {
        if (node) kfree(node);
        if (ep) kfree(ep);
        return NULL;
    }
    memset(node, 0, sizeof(vfs_node_t));
    memset(ep, 0, sizeof(pty_endpoint_t));
    ep->pty = p;
    ep->is_master = is_master;

    uint64_t i = 0;
    while (name[i] && i < VFS_NAME_MAX) { node->name[i] = name[i]; i++; }
    node->name[i] = 0;
    node->type = VFS_DEVICE;
    node->ops = &g_pty_ops;
    node->fs_data = ep;
    node->refcount = 1;
    return node;
}

int pty_create(int *master_fd, int *slave_fd, char *slave_name_out, uint64_t name_cap)
{
    if (!master_fd || !slave_fd) return -1;

    pty_t *slot = NULL;
    uint32_t idx = 0;
    for (uint32_t i = 0; i < PTY_MAX_DEVS; i++) {
        if (!g_ptys[i].in_use) {
            slot = &g_ptys[i];
            idx = i;
            break;
        }
    }
    if (!slot) return -1;

    memset(slot, 0, sizeof(pty_t));
    slot->id = idx;
    slot->in_use = true;
    slot->master_open = true;
    slot->slave_open = true;
    slot->echo = true;
    slot->canonical = true;

    char sname[32] = "/dev/pts/0";
    if (idx < 10) {
        sname[9] = (char)('0' + idx);
        sname[10] = 0;
    } else {
        sname[9] = (char)('0' + (idx / 10));
        sname[10] = (char)('0' + (idx % 10));
        sname[11] = 0;
    }

    vfs_node_t *mnode = alloc_pty_node("/dev/ptmx", slot, true);
    vfs_node_t *snode = alloc_pty_node(sname, slot, false);
    if (!mnode || !snode) {
        if (mnode) { kfree(mnode->fs_data); kfree(mnode); }
        if (snode) { kfree(snode->fs_data); kfree(snode); }
        slot->in_use = false;
        return -1;
    }

    int mfd = vfs_bind_node_to_fd(mnode);
    int sfd = vfs_bind_node_to_fd(snode);
    if (mfd < 0 || sfd < 0) {
        slot->in_use = false;
        return -1;
    }

    *master_fd = mfd;
    *slave_fd = sfd;
    if (slave_name_out && name_cap > 0) {
        uint64_t k = 0;
        while (sname[k] && k + 1 < name_cap) {
            slave_name_out[k] = sname[k];
            k++;
        }
        slave_name_out[k] = 0;
    }
    return 0;
}
