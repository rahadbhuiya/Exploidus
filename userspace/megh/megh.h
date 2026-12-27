#ifndef MEGH_H
#define MEGH_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 
 *  Core Macros & Scope Guards
 */

#define MEGH_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define MEGH_MIN(a, b) ((a) < (b) ? (a) : (b))
#define MEGH_MAX(a, b) ((a) > (b) ? (a) : (b))
#define MEGH_ALIGN_UP(n, align) (((n) + ((align) - 1)) & ~((align) - 1))

/* 
 *  Arena & Scratch Allocators (Zero-Leak Linear Memory)
 */

typedef struct MeghArenaChunk MeghArenaChunk;

typedef struct MeghArena {
    MeghArenaChunk *head;
    MeghArenaChunk *current;
    size_t default_chunk_size;
    size_t total_allocated;
    size_t total_used;
} MeghArena;

typedef struct MeghTemp {
    MeghArena *arena;
    MeghArenaChunk *saved_chunk;
    size_t saved_pos;
    size_t saved_total_used;
} MeghTemp;

MeghArena *megh_arena_create(size_t initial_capacity);
void megh_arena_destroy(MeghArena *arena);
void megh_arena_reset(MeghArena *arena);
void *megh_arena_alloc_aligned(MeghArena *arena, size_t size, size_t align);
void *megh_arena_alloc(MeghArena *arena, size_t size);
void *megh_arena_alloc_zero(MeghArena *arena, size_t size);

static inline void *megh__push_array_fn(MeghArena *arena, size_t elem_size,
                                        size_t count) {
    if (count == 0 || elem_size == 0 || count > SIZE_MAX / elem_size) {
        return NULL;
    }
    return megh_arena_alloc_zero(arena, elem_size * count);
}

#define megh_push_struct(arena, T)                                              \
    ((T *)megh_arena_alloc_zero((arena), sizeof(T)))
#define megh_push_array(arena, T, count)                                        \
    ((T *)megh__push_array_fn((arena), sizeof(T), (size_t)(count)))

MeghTemp megh_temp_begin(MeghArena *arena);
void megh_temp_end(MeghTemp temp);

#define MEGH_SCRATCH_SCOPE(_megh_a)                                             \
    for (MeghTemp _megh_tmp = megh_temp_begin(_megh_a); _megh_tmp.arena != NULL; \
         megh_temp_end(_megh_tmp), _megh_tmp.arena = NULL)

/* 
 *  Generation-Indexed Handle Pool (Use-After-Free Safe)
 */

typedef struct MeghHandle {
    uint32_t index;
    uint32_t gen;
} MeghHandle;

#define MEGH_HANDLE_INVALID ((MeghHandle){0, 0})

typedef struct MeghPool MeghPool;

MeghPool *megh_pool_create(MeghArena *arena, size_t item_size, uint32_t capacity);
MeghHandle megh_pool_alloc(MeghPool *pool, void **out_ptr);
void *megh_pool_get(const MeghPool *pool, MeghHandle handle);
bool megh_pool_free(MeghPool *pool, MeghHandle handle);
uint32_t megh_pool_alive_count(const MeghPool *pool);

/* 
 * Fat-Pointer String Slices (Bounds-Checked, Non-Null-Terminated Safe)
 */

typedef struct MeghStr8 {
    const uint8_t *data;
    size_t len;
} MeghStr8;

#define MEGH_STR(lit) ((MeghStr8){(const uint8_t *)(lit), sizeof(lit) - 1})

MeghStr8 megh_str8_from_cstr(const char *cstr);
const char *megh_str8_to_cstr(MeghArena *arena, MeghStr8 s);
MeghStr8 megh_str8_dup(MeghArena *arena, MeghStr8 s);
MeghStr8 megh_str8_fmt(MeghArena *arena, const char *fmt, ...);
MeghStr8 megh_str8_slice(MeghStr8 s, size_t start, size_t end);
bool megh_str8_eq(MeghStr8 a, MeghStr8 b);
bool megh_str8_starts_with(MeghStr8 s, MeghStr8 prefix);
bool megh_str8_ends_with(MeghStr8 s, MeghStr8 suffix);
ptrdiff_t megh_str8_find(MeghStr8 haystack, MeghStr8 needle);
MeghStr8 megh_str8_trim(MeghStr8 s);

/* 
 * Type-Safe Dynamic Array (Arena-Backed)
 */

typedef struct MeghVecHeader {
    MeghArena *arena;
    size_t len;
    size_t cap;
    size_t _pad;
} MeghVecHeader;

#define MeghVec(T) T *

void *megh__vec_grow(void *vec, MeghArena *arena, size_t elem_size,
                    size_t add_count);

#define megh_vec_hdr(v) (((MeghVecHeader *)(v)) - 1)
#define megh_vec_len(v) ((v) ? megh_vec_hdr(v)->len : 0)
#define megh_vec_cap(v) ((v) ? megh_vec_hdr(v)->cap : 0)
#ifdef __cplusplus
#define megh__vec_cast(v, expr) static_cast<decltype(+v)>(expr)
#else
#define megh__vec_cast(v, expr) (expr)
#endif
static inline void megh__set_bool(bool *out, bool v) {
    if (out) {
        *out = v;
    }
}
#define megh_vec_try_push(arena, v, val, out_ok)                                \
    do {                                                                       \
        bool _megh_ok = true;                                                  \
        if (!(v) || megh_vec_len(v) >= megh_vec_cap(v)) {                      \
            void *_megh_g = megh__vec_grow((v), (arena), sizeof(*(v)), 1);     \
            if (!_megh_g) {                                                    \
                _megh_ok = false;                                              \
            } else {                                                           \
                (v) = megh__vec_cast(v, _megh_g);                              \
            }                                                                  \
        }                                                                      \
        if (_megh_ok) {                                                        \
            (v)[megh_vec_hdr(v)->len++] = (val);                               \
        }                                                                      \
        megh__set_bool((out_ok), _megh_ok);                                    \
    } while (0)
#define megh_vec_push(arena, v, val)                                            \
    megh_vec_try_push((arena), (v), (val), (bool *)NULL)
#if defined(__GNUC__) || defined(__clang__)
#define megh_vec_pop(v)                                                         \
    __extension__({                                                            \
        __typeof__(v) _megh_v = (v);                                           \
        (_megh_v && megh_vec_hdr(_megh_v)->len > 0)                            \
            ? _megh_v[--megh_vec_hdr(_megh_v)->len]                            \
            : (__typeof__(*_megh_v)){0};                                       \
    })
#else
#define megh_vec_pop(v)                                                         \
    ((v) && megh_vec_hdr(v)->len > 0 ? (v)[--megh_vec_hdr(v)->len] : (v)[0])
#endif
#define megh_vec_clear(v)                                                       \
    do {                                                                       \
        if (v)                                                                 \
            megh_vec_hdr(v)->len = 0;                                           \
    } while (0)

/* 
 * Open-Addressing Arena HashMap
 */

typedef struct MeghMap MeghMap;

MeghMap *megh_map_create(MeghArena *arena, size_t initial_buckets);
bool megh_map_set(MeghMap *map, MeghStr8 key, void *value);
void *megh_map_get(const MeghMap *map, MeghStr8 key, bool *out_found);
bool megh_map_remove(MeghMap *map, MeghStr8 key);
size_t megh_map_len(const MeghMap *map);

/* 
 * Cross-Platform File I/O, Threads, Lock-Free Ring & Channels
 */

MeghStr8 megh_file_read_all(MeghArena *arena, const char *path, bool *out_ok);
bool megh_file_write_all(const char *path, MeghStr8 data);
uint64_t megh_time_ns(void);

typedef struct MeghRing MeghRing;

MeghRing *megh_ring_create(MeghArena *arena, size_t capacity_pow2);
bool megh_ring_push(MeghRing *ring, void *item);
bool megh_ring_pop(MeghRing *ring, void **out_item);
size_t megh_ring_len(const MeghRing *ring);

typedef struct MeghThread MeghThread;
typedef void *(*MeghThreadFn)(void *arg);

MeghThread *megh_thread_spawn(MeghThreadFn fn, void *arg);
void *megh_thread_join(MeghThread *thread);

typedef struct MeghChan MeghChan;

MeghChan *megh_chan_create(size_t capacity);
void megh_chan_destroy(MeghChan *chan);
bool megh_chan_send(MeghChan *chan, void *item);
bool megh_chan_recv(MeghChan *chan, void **out_item);
void megh_chan_close(MeghChan *chan);

/*
 * Cross-Platform TCP/UDP Sockets & Poll Event Loop
 */

typedef struct MeghSock {
    uintptr_t fd;
    bool valid;
} MeghSock;

#define MEGH_SOCK_INVALID ((MeghSock){(uintptr_t)-1, false})

enum {
    MEGH_POLL_IN  = 1 << 0,
    MEGH_POLL_OUT = 1 << 1,
    MEGH_POLL_ERR = 1 << 2
};

typedef struct MeghPollFd {
    MeghSock sock;
    int events;
    int revents;
} MeghPollFd;

bool megh_net_init(void);
void megh_net_shutdown(void);
MeghSock megh_tcp_listen(const char *host, uint16_t port, int backlog);
MeghSock megh_tcp_accept(MeghSock listener);
MeghSock megh_tcp_connect(const char *host, uint16_t port);
MeghSock megh_udp_open(const char *bind_host, uint16_t bind_port);
ptrdiff_t megh_sock_read(MeghSock sock, void *buf, size_t len);
ptrdiff_t megh_sock_write(MeghSock sock, const void *buf, size_t len);
ptrdiff_t megh_udp_sendto(MeghSock sock, const char *host, uint16_t port,
                          const void *buf, size_t len);
ptrdiff_t megh_udp_recvfrom(MeghSock sock, void *buf, size_t len);
bool megh_sock_set_nonblocking(MeghSock sock, bool nonblocking);
uint16_t megh_sock_local_port(MeghSock sock);
void megh_sock_close(MeghSock sock);
int megh_poll(MeghPollFd *fds, size_t count, int timeout_ms);

/*
 * Scalable Event Loop (epoll on Linux, kqueue on macOS/BSD, WSAPoll on Windows)
 */

typedef struct MeghEventLoop MeghEventLoop;

typedef struct MeghLoopEvent {
    MeghSock sock;
    void *user_data;
    int revents;
} MeghLoopEvent;

MeghEventLoop *megh_loop_create(int max_events);
void megh_loop_destroy(MeghEventLoop *loop);
bool megh_loop_add(MeghEventLoop *loop, MeghSock sock, int events, void *user_data);
bool megh_loop_mod(MeghEventLoop *loop, MeghSock sock, int events, void *user_data);
bool megh_loop_del(MeghEventLoop *loop, MeghSock sock);
int megh_loop_wait(MeghEventLoop *loop, MeghLoopEvent *out_events, int max_out,
                   int timeout_ms);

/*
 * Virtual-Memory Backed Arena (mmap / VirtualAlloc)
 */

typedef struct MeghVmArena {
    uint8_t *base;
    size_t reserved;
    size_t committed;
    size_t used;
    size_t page_size;
} MeghVmArena;

MeghVmArena *megh_vm_arena_create(size_t reserve_size);
void megh_vm_arena_destroy(MeghVmArena *arena);
void *megh_vm_arena_alloc(MeghVmArena *arena, size_t size, size_t align);
void megh_vm_arena_reset(MeghVmArena *arena);

/*
 * Fixed Worker Thread Pool
 */

typedef struct MeghThreadPool MeghThreadPool;
typedef void (*MeghTaskFn)(void *arg);

MeghThreadPool *megh_pool_exec_create(size_t num_workers, size_t queue_cap);
bool megh_pool_exec_submit(MeghThreadPool *pool, MeghTaskFn fn, void *arg);
void megh_pool_exec_wait(MeghThreadPool *pool);
void megh_pool_exec_destroy(MeghThreadPool *pool);

/*
 * Arena-Backed JSON & CLI Flag Parsers
 */

typedef enum MeghJsonType {
    MEGH_JSON_NULL = 0,
    MEGH_JSON_BOOL,
    MEGH_JSON_NUMBER,
    MEGH_JSON_STRING,
    MEGH_JSON_ARRAY,
    MEGH_JSON_OBJECT
} MeghJsonType;

typedef struct MeghJsonVal MeghJsonVal;

typedef struct MeghJsonKV {
    MeghStr8 key;
    MeghJsonVal *val;
} MeghJsonKV;

struct MeghJsonVal {
    MeghJsonType type;
    union {
        bool boolean;
        double number;
        MeghStr8 str;
        MeghVec(MeghJsonVal *) arr;
        MeghVec(MeghJsonKV) obj;
    } as;
};

MeghJsonVal *megh_json_parse(MeghArena *arena, MeghStr8 input, bool *out_ok);
const MeghJsonVal *megh_json_get(const MeghJsonVal *obj, const char *key);
MeghStr8 megh_json_stringify(MeghArena *arena, const MeghJsonVal *val);

typedef struct MeghCliOpt {
    const char *long_name;
    char short_name;
    bool takes_value;
    const char *value;
    bool present;
} MeghCliOpt;

bool megh_cli_parse(int argc, char **argv, MeghCliOpt *opts, size_t opt_count,
                    const char **out_err);
bool megh_cli_parse_pos(int argc, char **argv, MeghCliOpt *opts, size_t opt_count,
                        const char **pos_out, size_t pos_cap, size_t *pos_count,
                        const char **out_err);

/*
 * Cross-Platform Subprocess & Directory Traversal
 */

typedef struct MeghDirEntry {
    const char *name;
    bool is_dir;
    uint64_t size;
} MeghDirEntry;

bool megh_proc_run(const char *const *argv, MeghArena *arena,
                   MeghStr8 *out_stdout, int *out_exit_code);
MeghVec(MeghDirEntry) megh_dir_list(MeghArena *arena, const char *path,
                                    bool *out_ok);

/*
 * Minimal HTTP/1.1 Parser & Router
 */

typedef struct MeghHttpReq {
    MeghStr8 method;
    MeghStr8 path;
    MeghStr8 version;
    MeghMap *headers;
    MeghStr8 body;
} MeghHttpReq;

bool megh_http_parse_request(MeghArena *arena, MeghStr8 raw,
                             MeghHttpReq *out_req);

typedef void (*MeghHttpHandler)(const MeghHttpReq *req, MeghArena *arena,
                                MeghStr8 *out_status, MeghStr8 *out_body,
                                void *user_data);

typedef struct MeghHttpRouter MeghHttpRouter;

MeghHttpRouter *megh_http_router_create(MeghArena *arena);
void megh_http_route(MeghHttpRouter *router, const char *method,
                     const char *path, MeghHttpHandler handler,
                     void *user_data);
bool megh_http_dispatch(const MeghHttpRouter *router, const MeghHttpReq *req,
                        MeghArena *arena, MeghStr8 *out_response);

/*
 * Structured Logger & Test Runner Macros
 */

typedef enum MeghLogLevel {
    MEGH_LOG_DEBUG = 0,
    MEGH_LOG_INFO,
    MEGH_LOG_WARN,
    MEGH_LOG_ERROR
} MeghLogLevel;

void megh_log_set_level(MeghLogLevel level);
void megh_log(MeghLogLevel level, const char *file, int line, const char *fmt,
              ...);

#define MEGH_LOG_DEBUG(...) megh_log(MEGH_LOG_DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define MEGH_LOG_INFO(...)  megh_log(MEGH_LOG_INFO, __FILE__, __LINE__, __VA_ARGS__)
#define MEGH_LOG_WARN(...)  megh_log(MEGH_LOG_WARN, __FILE__, __LINE__, __VA_ARGS__)
#define MEGH_LOG_ERROR(...) megh_log(MEGH_LOG_ERROR, __FILE__, __LINE__, __VA_ARGS__)

#define MEGH_TEST_BEGIN()                                                      \
    int _megh_tests_run = 0;                                                   \
    int _megh_tests_failed = 0

#define MEGH_TEST(name)                                                        \
    do {                                                                       \
        _megh_tests_run++;                                                     \
        printf("[TEST] %s\n", (name));                                         \
    } while (0)

#define MEGH_ASSERT(cond)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            _megh_tests_failed++;                                              \
            return 1;                                                          \
        }                                                                      \
    } while (0)

#define MEGH_ASSERT_EQ(a, b) MEGH_ASSERT((a) == (b))

#define MEGH_TEST_SUMMARY()                                                    \
    do {                                                                       \
        printf("Summary: %d run, %d failed\n", _megh_tests_run,                \
               _megh_tests_failed);                                            \
        if (_megh_tests_failed != 0)                                           \
            return 1;                                                          \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* MEGH_H */
