#pragma once
#include <stdint.h>
#include "../libc/syscall.h"
#include "sshd_packet.h"

#define SSH_MSG_NEWKEYS         21
#define SSH_MSG_KEX_ECDH_INIT   30
#define SSH_MSG_KEX_ECDH_REPLY  31

typedef struct {
    uint8_t public_key[32];
    uint8_t secret_key[64];  /* seed(32) || public_key(32), see ed25519.h */
} ssh_hostkey_t;

typedef struct {
    uint8_t session_id[32];     /* = exchange hash H of the first KEX */
    uint8_t key_c2s[64];        /* RFC 4253 7.2 letter 'C' */
    uint8_t key_s2c[64];        /* RFC 4253 7.2 letter 'D' */
} ssh_keys_t;

/* Writes the ssh-ed25519 public key blob (RFC 8709 / RFC 4253 6.6:
 * string "ssh-ed25519", string key[32]) into out (>= 64 bytes).
 * Returns its length (51). The SHA-256 of this blob, base64'd, is the
 * fingerprint `ssh` prints on first connect. */
uint32_t ssh_hostkey_blob(uint8_t *out, const uint8_t public_key[32]);

/*
 * Runs the server side of the handshake above on `fd`, right after
 * both KEXINITs have been exchanged.
 *
 *   v_c / v_s : identification strings, WITHOUT the trailing CR LF
 *   i_c / i_s : the raw KEXINIT payloads (starting at the type byte)
 *
 * Returns 1 on success (both NEWKEYS exchanged, transport encrypted
 * both ways, *out filled in), 0 on any failure (caller must close the
 * connection; *out is zeroed). t->strict must already be set from
 * ssh_kexinit_peer_strict() on the client's KEXINIT.
 */
int ssh_kex_ecdh_server(ssh_transport_t *t,
                        const uint8_t *v_c, uint32_t v_c_len,
                        const uint8_t *v_s, uint32_t v_s_len,
                        const uint8_t *i_c, uint32_t i_c_len,
                        const uint8_t *i_s, uint32_t i_s_len,
                        const ssh_hostkey_t *hk, ssh_keys_t *out);