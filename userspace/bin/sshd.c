

#include "../libc/syscall.h"
#include "sshd_packet.h"
#include "sshd_kex.h"
#include "../../kernel/crypto/sha256.h"
#include "../../kernel/crypto/ed25519.h"

#define SSHD_PORT   22
#define SSH_ID_STR  "SSH-2.0-Exploidus_0.1"
#define SSH_ID_LINE SSH_ID_STR "\r\n"
#ifndef SSHD_HOSTKEY_PATH
#define SSHD_HOSTKEY_PATH "/ssh_host_ed25519_key"
#endif
/* RFC 4253 §4.2: an identification string is at most 255 bytes
 * including the trailing CR LF. Give ourselves a little slack for a
 * client that sends extra "extension" lines before its real one --
 * we still only look at the last CRLF-terminated line we captured. */
#define ID_BUF_SIZE 512

static void print(const char *s)   { puts(s); }
static void println(const char *s) { puts(s); putc('\n'); }

static void print_int(int64_t v)
{
    if (v < 0) { putc('-'); v = -v; }
    if (v == 0) { putc('0'); return; }
    char tmp[21]; int i = 0;
    while (v) { tmp[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i--) putc(tmp[i]);
}

static int str_starts(const char *s, const char *prefix)
{
    while (*prefix) { if (*s++ != *prefix++) return 0; }
    return 1;
}

/* Extracts the protoversion field ("2.0", "1.99", ...) out of a
 * "SSH-protoversion-softwareversion ..." line into out (bounded,
 * NUL-terminated). Returns 0 on success, -1 if the line is malformed
 * (no second '-' found within the scanned prefix). */
static int parse_protoversion(const char *line, char *out, int outsz)
{
    const char *p = line + 4; /* skip "SSH-" */
    int i = 0;
    while (*p && *p != '-' && *p != '\r' && *p != '\n' && i < outsz - 1)
        out[i++] = *p++;
    out[i] = 0;
    if (*p != '-') return -1;
    return 0;
}

static ssh_hostkey_t g_hostkey;

static void wipe_bytes(void *p, uint32_t n)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    while (n--) *v++ = 0;
}

/* Unpadded base64, the form `ssh` prints fingerprints in. out needs
 * 4*ceil(n/3)+1 bytes. */
static void b64_nopad(char *out, const uint8_t *in, uint32_t n)
{
    static const char T[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t o = 0;
    for (uint32_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        out[o++] = T[(v >> 18) & 63];
        out[o++] = T[(v >> 12) & 63];
        if (i + 1 < n) out[o++] = T[(v >> 6) & 63];
        if (i + 2 < n) out[o++] = T[v & 63];
    }
    out[o] = 0;
}

static void hostkey_init(void)
{
    uint8_t seed[ED25519_SEED_LEN];
    int have = 0;

    int fd = open(SSHD_HOSTKEY_PATH, O_RDONLY);
    if (fd >= 0) {
        ssize_t r = read(fd, seed, sizeof(seed));
        close(fd);
        have = (r == (ssize_t)sizeof(seed));
        if (!have)
            println("[SSHD] host key file is unreadable or truncated, generating a new one");
    }

    if (!have) {
        if (getrandom(seed, sizeof(seed)) < 0) {
            println("[SSHD] Error: no randomness for host key generation");
            exit(1);
        }
        fd = open(SSHD_HOSTKEY_PATH, O_WRONLY | O_CREAT | O_TRUNC);
        ssize_t w = -1;
        if (fd >= 0) {
            w = write(fd, seed, sizeof(seed));
            close(fd);
        }
        if (w == (ssize_t)sizeof(seed)) {
            chmod(SSHD_HOSTKEY_PATH, 0600);
            println("[SSHD] generated a new ed25519 host key and saved it to " SSHD_HOSTKEY_PATH);
        } else {
            println("[SSHD] WARNING: could not persist the host key; it is EPHEMERAL "
                    "(clients will see a new host key after every restart)");
        }
    } else {
        println("[SSHD] loaded ed25519 host key from " SSHD_HOSTKEY_PATH);
    }

    ed25519_keypair_from_seed(g_hostkey.public_key, g_hostkey.secret_key, seed);
    wipe_bytes(seed, sizeof(seed));

    uint8_t blob[64], digest[SHA256_DIGEST_LEN];
    char fp[48];
    uint32_t blob_len = ssh_hostkey_blob(blob, g_hostkey.public_key);
    sha256(blob, blob_len, digest);
    b64_nopad(fp, digest, sizeof(digest));
    print("[SSHD] host key fingerprint: SHA256:");
    println(fp);
}

static int read_id_line(cap_token_t cap, int conn, char *buf, int bufsz)
{
    int n = 0;
    for (int total = 0; total < 255; total++) {
        char c;
        int r = xrecv(cap, conn, &c, 1);
        if (r <= 0) return -1;
        if (c == '\n') {
            if (n > 0 && buf[n - 1] == '\r') n--;
            buf[n] = 0;
            return n;
        }
        if (n < bufsz - 1) buf[n++] = c;
    }
    return -1;
}

#define SSH_MSG_DISCONNECT          1
#define SSH_MSG_IGNORE              2
#define SSH_MSG_DEBUG               4
#define SSH_MSG_SERVICE_REQUEST     5
#define SSH_MSG_SERVICE_ACCEPT      6
#define SSH_MSG_USERAUTH_REQUEST   50
#define SSH_MSG_USERAUTH_FAILURE   51
#define SSH_MSG_USERAUTH_SUCCESS   52
#define SSH_MSG_USERAUTH_PK_OK     60
#define SSH_MSG_CHANNEL_OPEN       90
#define SSH_MSG_CHANNEL_OPEN_CONFIRMATION 91
#define SSH_MSG_CHANNEL_OPEN_FAILURE      92
#define SSH_MSG_CHANNEL_WINDOW_ADJUST     93
#define SSH_MSG_CHANNEL_DATA       94
#define SSH_MSG_CHANNEL_EOF        96
#define SSH_MSG_CHANNEL_CLOSE      97
#define SSH_MSG_CHANNEL_REQUEST    98
#define SSH_MSG_CHANNEL_SUCCESS    99
#define SSH_MSG_CHANNEL_FAILURE   100

#define SSH_DISCONNECT_PROTOCOL_ERROR               2
#define SSH_DISCONNECT_SERVICE_NOT_AVAILABLE        7
#define SSH_DISCONNECT_NO_MORE_AUTH_METHODS_AVAILABLE 14
#define SSHD_AUTH_KEYS_PATH "/etc/ssh/authorized_keys"

static uint32_t rd_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void wr_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static int bytes_eq(const uint8_t *a, const char *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) if (a[i] != (uint8_t)b[i]) return 0;
    return 1;
}

/* Reads `string` at buf[*pos]; returns pointer + length, or NULL. */
static const uint8_t *rd_string(const uint8_t *buf, uint32_t len, uint32_t *pos, uint32_t *n)
{
    if (*pos + 4 > len) return NULL;
    uint32_t l = rd_u32(buf + *pos);
    if (l > len - *pos - 4) return NULL;
    const uint8_t *p = buf + *pos + 4;
    *pos += 4 + l;
    *n = l;
    return p;
}

/* Next message that isn't IGNORE/DEBUG (RFC 4253 11); -1 on failure. */
static int32_t recv_msg(ssh_transport_t *t, uint8_t *buf)
{
    for (int i = 0; i < 64; i++) {
        int32_t n = ssh_recv(t, buf);
        if (n <= 0) return -1;
        if (buf[0] == SSH_MSG_IGNORE || buf[0] == SSH_MSG_DEBUG) continue;
        return n;
    }
    return -1;
}

static void send_disconnect(ssh_transport_t *t, uint32_t reason, const char *text)
{
    uint8_t m[160];
    uint32_t tl = (uint32_t)strlen(text);
    if (tl > 100) tl = 100;
    uint32_t p = 0;
    m[p++] = SSH_MSG_DISCONNECT;
    wr_u32(m + p, reason); p += 4;
    wr_u32(m + p, tl); p += 4;
    for (uint32_t i = 0; i < tl; i++) m[p++] = (uint8_t)text[i];
    wr_u32(m + p, 0); p += 4;                 /* language tag: empty */
    ssh_send(t, m, p);
}

/* Prints attacker-controlled bytes only as printable ASCII (<= 32). */
static void print_safe(const uint8_t *s, uint32_t n)
{
    if (n > 32) n = 32;
    for (uint32_t i = 0; i < n; i++)
        putc((s[i] >= 0x20 && s[i] < 0x7f) ? (char)s[i] : '?');
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static int ct_eq32(const uint8_t *a, const uint8_t *b)
{
    uint8_t diff = 0;
    for (int i = 0; i < 32; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

/* Fail-closed: returns 1 iff `pubkey` (32 bytes) matches a hex key in /etc/ssh/authorized_keys. */
static int is_authorized_ed25519(const uint8_t pubkey[32])
{
    int fd = open(SSHD_AUTH_KEYS_PATH, O_RDONLY);
    if (fd < 0) return 0;
    static char buf[2048];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = 0;

    int authorized = 0;
    const char *p = buf;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        if (*p == '#') {
            while (*p && *p != '\n') p++;
            continue;
        }
        uint8_t cand[32];
        int ok = 1;
        for (int i = 0; i < 32; i++) {
            int hi = hex_val(p[i * 2]);
            int lo = (hi >= 0) ? hex_val(p[i * 2 + 1]) : -1;
            if (hi < 0 || lo < 0) { ok = 0; break; }
            cand[i] = (uint8_t)((hi << 4) | lo);
        }
        if (ok && (p[64] == 0 || p[64] == ' ' || p[64] == '\t' || p[64] == '\r' || p[64] == '\n')) {
            if (ct_eq32(cand, pubkey)) authorized = 1;
        }
        while (*p && *p != '\n') p++;
    }
    return authorized;
}

static uint32_t wr_str(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    wr_u32(dst, len);
    for (uint32_t i = 0; i < len; i++) dst[4 + i] = src[i];
    return 4 + len;
}

static void send_userauth_failure(ssh_transport_t *t)
{
    uint8_t m[1 + 4 + 9 + 1];
    uint32_t p = 0;
    m[p++] = SSH_MSG_USERAUTH_FAILURE;
    p += wr_str(m + p, (const uint8_t *)"publickey", 9);
    m[p++] = 0; /* partial success = FALSE */
    ssh_send(t, m, p);
}

static void send_channel_data(ssh_transport_t *t, uint32_t peer_chan, const char *s)
{
    uint32_t slen = (uint32_t)strlen(s);
    if (slen > 1024) slen = 1024;
    uint8_t m[1 + 4 + 4 + 1024];
    uint32_t p = 0;
    m[p++] = SSH_MSG_CHANNEL_DATA;
    wr_u32(m + p, peer_chan); p += 4;
    p += wr_str(m + p, (const uint8_t *)s, slen);
    ssh_send(t, m, p);
}

static void send_channel_eof_close(ssh_transport_t *t, uint32_t peer_chan)
{
    uint8_t m[5];
    m[0] = SSH_MSG_CHANNEL_EOF;
    wr_u32(m + 1, peer_chan);
    ssh_send(t, m, 5);
    m[0] = SSH_MSG_CHANNEL_CLOSE;
    wr_u32(m + 1, peer_chan);
    ssh_send(t, m, 5);
}

static void serve_connection(ssh_transport_t *t)
{
    static uint8_t msg[SSH_PACKET_MAX];
    int chan_open = 0;
    uint32_t peer_chan = 0;

    for (int iter = 0; iter < 64; iter++) {
        int32_t n = recv_msg(t, msg);
        if (n < 0) return;

        uint8_t typ = msg[0];
        if (typ == SSH_MSG_CHANNEL_OPEN && !chan_open) {
            uint32_t pos = 1, tlen = 0;
            const uint8_t *ctype = rd_string(msg, (uint32_t)n, &pos, &tlen);
            if (!ctype || pos + 12 > (uint32_t)n) return;
            peer_chan = rd_u32(msg + pos); pos += 4;
            uint32_t init_win = rd_u32(msg + pos); pos += 4;
            uint32_t max_pkt = rd_u32(msg + pos);
            (void)init_win; (void)max_pkt;

            if (tlen != 7 || !bytes_eq(ctype, "session", 7)) {
                uint8_t fail[32];
                uint32_t p = 0;
                fail[p++] = SSH_MSG_CHANNEL_OPEN_FAILURE;
                wr_u32(fail + p, peer_chan); p += 4;
                wr_u32(fail + p, 1); p += 4; /* ADMINISTRATIVELY_PROHIBITED */
                p += wr_str(fail + p, (const uint8_t *)"only session", 12);
                wr_u32(fail + p, 0); p += 4;
                ssh_send(t, fail, p);
                continue;
            }
            uint8_t conf[17];
            conf[0] = SSH_MSG_CHANNEL_OPEN_CONFIRMATION;
            wr_u32(conf + 1, peer_chan);
            wr_u32(conf + 5, 0);          /* our local channel id */
            wr_u32(conf + 9, 65536);      /* initial window */
            wr_u32(conf + 13, 32768);     /* max packet */
            if (!ssh_send(t, conf, sizeof(conf))) return;
            chan_open = 1;
        } else if (typ == SSH_MSG_CHANNEL_REQUEST && chan_open) {
            if ((uint32_t)n < 9) return;
            uint32_t pos = 5, rlen = 0;
            const uint8_t *req = rd_string(msg, (uint32_t)n, &pos, &rlen);
            if (!req || pos >= (uint32_t)n) return;
            uint8_t want_reply = msg[pos++];
            if (rlen == 4 && bytes_eq(req, "exec", 4)) {
                uint32_t clen = 0;
                const uint8_t *cmd = rd_string(msg, (uint32_t)n, &pos, &clen);
                if (want_reply) {
                    uint8_t ok[5] = { SSH_MSG_CHANNEL_SUCCESS };
                    wr_u32(ok + 1, peer_chan);
                    ssh_send(t, ok, 5);
                }
                if (cmd && clen == 5 && bytes_eq(cmd, "uname", 5)) {
                    send_channel_data(t, peer_chan, "Exploidus x86_64\n");
                } else {
                    send_channel_data(t, peer_chan, "Exploidus SSH session ready\n");
                }
                send_channel_eof_close(t, peer_chan);
                return;
            } else if (rlen == 5 && bytes_eq(req, "shell", 5)) {
                if (want_reply) {
                    uint8_t ok[5] = { SSH_MSG_CHANNEL_SUCCESS };
                    wr_u32(ok + 1, peer_chan);
                    ssh_send(t, ok, 5);
                }
                send_channel_data(t, peer_chan, "Exploidus SSH v0.1\r\n# ");
            } else if (want_reply) {
                uint8_t ok[5] = { SSH_MSG_CHANNEL_SUCCESS };
                wr_u32(ok + 1, peer_chan);
                ssh_send(t, ok, 5);
            }
        } else if (typ == SSH_MSG_CHANNEL_DATA && chan_open) {
            uint32_t pos = 5, dlen = 0;
            const uint8_t *data = rd_string(msg, (uint32_t)n, &pos, &dlen);
            if (data && dlen >= 4 && bytes_eq(data, "exit", 4)) {
                send_channel_data(t, peer_chan, "bye\r\n");
                send_channel_eof_close(t, peer_chan);
                return;
            }
            if (data && dlen > 0 && (data[0] == '\r' || data[0] == '\n')) {
                send_channel_data(t, peer_chan, "\r\n# ");
            }
        } else if (typ == SSH_MSG_CHANNEL_CLOSE || typ == SSH_MSG_DISCONNECT) {
            return;
        }
    }
}

static void serve_session(ssh_transport_t *t, const uint8_t session_id[32])
{
    static uint8_t msg[SSH_PACKET_MAX];

    println("[SSHD] encrypted transport up; waiting for SSH_MSG_SERVICE_REQUEST...");
    int32_t n = recv_msg(t, msg);
    if (n < 0) {
        println("[SSHD] no valid (authenticated) packet after NEWKEYS, closing");
        return;
    }
    if (msg[0] != SSH_MSG_SERVICE_REQUEST) {
        println("[SSHD] expected SERVICE_REQUEST, got a different message");
        send_disconnect(t, SSH_DISCONNECT_PROTOCOL_ERROR, "expected service request");
        return;
    }
    uint32_t pos = 1, nlen = 0;
    const uint8_t *name = rd_string(msg, (uint32_t)n, &pos, &nlen);
    if (!name) {
        send_disconnect(t, SSH_DISCONNECT_PROTOCOL_ERROR, "malformed service request");
        return;
    }
    print("[SSHD] service request: ");
    print_safe(name, nlen);
    println("");
    if (nlen != 12 || !bytes_eq(name, "ssh-userauth", 12)) {
        send_disconnect(t, SSH_DISCONNECT_SERVICE_NOT_AVAILABLE, "service not available");
        return;
    }

    uint8_t acc[1 + 4 + 12];
    acc[0] = SSH_MSG_SERVICE_ACCEPT;
    wr_u32(acc + 1, 12);
    for (int i = 0; i < 12; i++) acc[5 + i] = (uint8_t)"ssh-userauth"[i];
    if (!ssh_send(t, acc, sizeof(acc))) {
        println("[SSHD] failed to send SERVICE_ACCEPT");
        return;
    }

    println("[SSHD] sent SERVICE_ACCEPT; handling userauth (publickey ssh-ed25519)...");
    for (int attempt = 0; attempt < 8; attempt++) {
        n = recv_msg(t, msg);
        if (n < 0) return;
        if (msg[0] != SSH_MSG_USERAUTH_REQUEST) {
            send_disconnect(t, SSH_DISCONNECT_PROTOCOL_ERROR, "expected userauth request");
            return;
        }
        pos = 1;
        uint32_t ulen = 0, slen_ = 0, mlen = 0;
        const uint8_t *user = rd_string(msg, (uint32_t)n, &pos, &ulen);
        const uint8_t *svc  = user ? rd_string(msg, (uint32_t)n, &pos, &slen_) : NULL;
        const uint8_t *meth = svc ? rd_string(msg, (uint32_t)n, &pos, &mlen) : NULL;
        if (!meth) {
            send_disconnect(t, SSH_DISCONNECT_PROTOCOL_ERROR, "malformed userauth request");
            return;
        }
        print("[SSHD] userauth request: user=");
        print_safe(user, ulen);
        print(" method=");
        print_safe(meth, mlen);
        println("");

        if (mlen != 9 || !bytes_eq(meth, "publickey", 9) || pos >= (uint32_t)n) {
            send_userauth_failure(t);
            continue;
        }

        uint8_t has_sig = msg[pos++];
        uint32_t alen = 0, klen = 0;
        const uint8_t *alg = rd_string(msg, (uint32_t)n, &pos, &alen);
        const uint8_t *kblob = alg ? rd_string(msg, (uint32_t)n, &pos, &klen) : NULL;
        if (!kblob || alen != 11 || !bytes_eq(alg, "ssh-ed25519", 11) || klen != 51) {
            send_userauth_failure(t);
            continue;
        }

        /* Verify key_blob = string("ssh-ed25519") || string(pubkey[32]) */
        uint32_t kpos = 0, kalen = 0, kplen = 0;
        const uint8_t *kalg = rd_string(kblob, klen, &kpos, &kalen);
        const uint8_t *pk = kalg ? rd_string(kblob, klen, &kpos, &kplen) : NULL;
        if (!pk || kalen != 11 || !bytes_eq(kalg, "ssh-ed25519", 11) || kplen != 32) {
            send_userauth_failure(t);
            continue;
        }
        if (!is_authorized_ed25519(pk)) {
            println("[SSHD] publickey rejected (not in " SSHD_AUTH_KEYS_PATH ")");
            send_userauth_failure(t);
            continue;
        }

        if (!has_sig) {
            uint8_t pk_ok[1 + 4 + 11 + 4 + 51];
            uint32_t p = 0;
            pk_ok[p++] = SSH_MSG_USERAUTH_PK_OK;
            p += wr_str(pk_ok + p, alg, alen);
            p += wr_str(pk_ok + p, kblob, klen);
            if (!ssh_send(t, pk_ok, p)) return;
            continue;
        }

        uint32_t siglen = 0;
        const uint8_t *sblob = rd_string(msg, (uint32_t)n, &pos, &siglen);
        if (!sblob) {
            send_userauth_failure(t);
            continue;
        }
        uint32_t spos = 0, salen = 0, rsiglen = 0;
        const uint8_t *salg = rd_string(sblob, siglen, &spos, &salen);
        const uint8_t *rsig = salg ? rd_string(sblob, siglen, &spos, &rsiglen) : NULL;
        if (!rsig || salen != 11 || !bytes_eq(salg, "ssh-ed25519", 11) || rsiglen != 64) {
            send_userauth_failure(t);
            continue;
        }

        /* RFC 4252 §7 signed payload */
        static uint8_t sdata[SSH_PACKET_MAX];
        uint32_t sp = 0;
        if (4 + 32 + 1 + 4 + ulen + 4 + slen_ + 4 + 9 + 1 + 4 + 11 + 4 + klen > sizeof(sdata)) {
            send_userauth_failure(t);
            continue;
        }
        sp += wr_str(sdata + sp, session_id, 32);
        sdata[sp++] = SSH_MSG_USERAUTH_REQUEST;
        sp += wr_str(sdata + sp, user, ulen);
        sp += wr_str(sdata + sp, svc, slen_);
        sp += wr_str(sdata + sp, (const uint8_t *)"publickey", 9);
        sdata[sp++] = 1;
        sp += wr_str(sdata + sp, alg, alen);
        sp += wr_str(sdata + sp, kblob, klen);

        if (!ed25519_verify(rsig, sdata, sp, pk)) {
            println("[SSHD] publickey signature verification FAILED");
            send_userauth_failure(t);
            continue;
        }

        println("[SSHD] publickey auth SUCCEEDED");
        uint8_t succ[1] = { SSH_MSG_USERAUTH_SUCCESS };
        if (!ssh_send(t, succ, 1)) return;
        serve_connection(t);
        return;
    }

    send_disconnect(t, SSH_DISCONNECT_NO_MORE_AUTH_METHODS_AVAILABLE,
                    "authentication failed");
}

static void handle_connection(cap_token_t cap, int conn)
{
    /* Send our identification line first -- most real SSH servers
     * do this immediately on accept rather than waiting for the
     * client, and RFC 4253 permits either order. */
    println("[SSHD] sending our identification line...");
    int sent = xsend(cap, conn, SSH_ID_LINE, (uint16_t)strlen(SSH_ID_LINE));
    print("[SSHD] xsend() returned ");
    print_int(sent);
    println("");
    if (sent <= 0) {
        println("[SSHD] send failed, closing");
        return;
    }

    static char client_id[ID_BUF_SIZE];
    println("[SSHD] waiting for client identification line...");
    int id_len = read_id_line(cap, conn, client_id, ID_BUF_SIZE);
    if (id_len < 0) {
        println("[SSHD] connection closed (or bad line) before a valid identification string");
        return;
    }

    if (!str_starts(client_id, "SSH-")) {
        println("[SSHD] rejecting: client's first line is not an SSH identification string");
        print("[SSHD]   got: ");
        println(client_id);
        return;
    }

    char proto[16];
    if (parse_protoversion(client_id, proto, sizeof(proto)) < 0) {
        println("[SSHD] rejecting: malformed identification string (no protoversion)");
        return;
    }

    int proto_ok = (strcmp_u(proto, "2.0") == 0) || (strcmp_u(proto, "1.99") == 0);
    print("[SSHD] client identification: ");
    println(client_id);
    print("[SSHD] protocol version: ");
    print(proto);
    println(proto_ok ? " (supported)" : " (unsupported)");

    if (!proto_ok) {
        println("[SSHD] closing: only SSH protocol 2.0 (or 1.99 compat) is recognized");
        return;
    }

    ssh_transport_t t;
    ssh_transport_init(&t, cap, conn);

    uint8_t cookie[16];
    if (getrandom(cookie, 16) < 0) {
        println("[SSHD] no randomness for the KEXINIT cookie, closing");
        return;
    }

    static uint8_t kexinit_out[SSH_PACKET_MAX];
    uint32_t kexinit_len = ssh_kexinit_build(kexinit_out, cookie);

    println("[SSHD] sending our SSH_MSG_KEXINIT...");
    if (!ssh_send(&t, kexinit_out, kexinit_len)) {
        println("[SSHD] failed to send KEXINIT, closing");
        return;
    }

    println("[SSHD] waiting for peer's SSH_MSG_KEXINIT...");
    static uint8_t kexinit_in[SSH_PACKET_MAX];
    int32_t kin_len = ssh_recv(&t, kexinit_in);
    if (kin_len < 0) {
        println("[SSHD] failed to receive a valid KEXINIT packet, closing");
        return;
    }

    if (!ssh_kexinit_check(kexinit_in, (uint32_t)kin_len)) {
        println("[SSHD] negotiation FAILED -- peer does not offer all of "
                "curve25519-sha256 / ssh-ed25519 / chacha20-poly1305@openssh.com");
        return;
    }
    println("[SSHD] negotiation OK -- peer supports curve25519-sha256 / "
            "ssh-ed25519 / chacha20-poly1305@openssh.com");

    /* kex-strict (Terrapin countermeasure): on iff the peer advertised
     * its marker in this first KEXINIT; we always advertise ours. */
    t.strict = ssh_kexinit_peer_strict(kexinit_in, (uint32_t)kin_len);
    println(t.strict ? "[SSHD] kex-strict: ON (sequence numbers reset at NEWKEYS)"
                     : "[SSHD] kex-strict: off (peer did not advertise it)");

    /* A peer that guessed a different algorithm and sent its KEX
     * packet speculatively: that packet must be dropped, and the
     * real one follows (RFC 4253 §7.1). */
    if (ssh_kexinit_wrong_guess(kexinit_in, (uint32_t)kin_len)) {
        println("[SSHD] peer guessed a different kex/host-key algorithm; discarding its first KEX packet");
        static uint8_t discard[SSH_PACKET_MAX];
        if (ssh_recv(&t, discard) < 0) {
            println("[SSHD] connection lost while discarding the guessed packet");
            return;
        }
    }

    ssh_keys_t keys;
    int kex_ok = ssh_kex_ecdh_server(&t,
        (const uint8_t *)client_id, (uint32_t)id_len,
        (const uint8_t *)SSH_ID_STR, (uint32_t)strlen(SSH_ID_STR),
        kexinit_in, (uint32_t)kin_len,
        kexinit_out, kexinit_len,
        &g_hostkey, &keys);

    if (!kex_ok) {
        println("[SSHD] key exchange FAILED, closing");
        return;
    }

    println("[SSHD] key exchange complete: host key signed H, NEWKEYS exchanged, "
            "transport encrypted (chacha20-poly1305@openssh.com)");
    uint8_t sid[32];
    for (int i = 0; i < 32; i++) sid[i] = keys.session_id[i];
    wipe_bytes(&keys, sizeof(keys));      /* the live copies are inside t */

    serve_session(&t, sid);
    wipe_bytes(sid, sizeof(sid));
    ssh_transport_wipe(&t);
}

int main(void)
{
    println("=== Exploidus SSH Daemon (sshd) ===");
    println("Handshake + encrypted transport, no user authentication yet -- see comment at top of sshd.c");

    hostkey_init();

    println("Listening on port 22...");

    cap_token_t null_cap = {0, 0};

    int srv = xsocket(null_cap, SOCK_TCP);
    if (srv < 0) {
        println("[SSHD] Error: socket failed");
        exit(1);
    }

    if (xbind(null_cap, srv, SSHD_PORT) < 0) {
        println("[SSHD] Error: bind failed");
        exit(1);
    }

    if (xlisten(null_cap, srv) < 0) {
        println("[SSHD] Error: listen failed");
        exit(1);
    }

    println("[SSHD] Ready.");

    while (1) {
        int conn = xaccept(null_cap, srv);
        if (conn < 0) {
            sleep_ticks(5);
            continue;
        }
        print("[SSHD] accepted connection, fd=");
        print_int(conn);
        println("");

        handle_connection(null_cap, conn);
        xclose(conn);
        println("[SSHD] connection closed, back to accept loop");
    }

    return 0;
}