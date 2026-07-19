#ifndef P_RDMA_WRAPPER_H
#define P_RDMA_WRAPPER_H

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <malloc.h>
#include <getopt.h>
#include <arpa/inet.h>
#include <time.h>
#include <inttypes.h>
#include <stdatomic.h>

#include <infiniband/verbs.h>

#define RC_MEMFD_NAME "rc_buf_fd"
#define RC_USE_MMAP 1
#define RC_USE_COMP_CHANNEL 1 // cq event loop
#define RC_USE_COMP_CHANNEL_MIN_CQE 1024 // Minimum number of entries required for CQ

#define RC_EVENT_LOOP_SPIN_LIMIT 1000000 // default 1000000

#define RC_ALWAYS_SEND_SIGNALED 1
#define MR_SIZE 1024
#define RC_MAX_CHUNK_SIZE  (2UL * 1024 * 1024 * 1024 - 1) // ~2G, -1 for integer limit
#define RC_SIZE_SGE 1UL // 1 = 2G, 2 = 4G

// change buffer size by RC_WR_SIZE
//#define RC_WR_SIZE 2UL //  1 = 2G buf, 2 = 4G buf, 4 = 8G buf  ...
//#define RC_WR_SIZE 3UL

//#define BUF_SIZE (RC_WR_SIZE * RC_SIZE_SGE * RC_MAX_CHUNK_SIZE)
//#define BUF_SIZE 2497280800
//#define BUF_SIZE 5027783872

//#define BUF_SIZE 10240
//#define BUF_SIZE (1UL * 1024 * 1024 * 1024) // 1 GB
//#define BUF_SIZE ((2UL * 1024 * 1024 * 1024) - 1 ) // ~2 GB

typedef enum {
	EXC_IDLE,
	EXC_SYNC,
	EXC_READY,
	EXC_BUSY,
} exc_state;

extern const char *exc_state_str[];

struct con_info {
	int lid;
	int qpn;
	int psn;
	int64_t bufsize;
	exc_state state;
	char s_gid[33];
	union ibv_gid gid;
};

typedef void* (*on_rc_event_callback)(int event, void* data);

struct rc_context {
	struct con_info self_con_info;
	struct con_info peer_con_info;

	struct ibv_context* ctx;
	struct ibv_pd *pd;
	
	struct ibv_mr *mr;
	void *buf;
	int64_t bufsize;

	int memfd;
	
	size_t wr_size;

	struct ibv_cq *cq;
	struct ibv_qp *qp;

	struct ibv_comp_channel *channel;

	on_rc_event_callback e_callback;
	atomic_int is_loop_running;

	int mode_client; // 1 = grpc client , 0 = grpc server
};

enum ibv_mtu pp_mtu_to_enum(int mtu);

uint64_t buffer_checksum(const void *buf, size_t buf_size);

int64_t get_file_size(const char *filename);

void set_wr_size(struct rc_context *rc_ctx);

int pp_get_port_info(struct ibv_context *context, int port, struct ibv_port_attr *attr);

void wire_gid_to_gid(const char *wgid, union ibv_gid *gid);

void gid_to_wire_gid(const union ibv_gid *gid, char wgid[]);

void set_default_con_info(struct con_info *c_info);

void rc_destroy(struct rc_context *ctx);

struct ibv_context *open_target_dev_ctx(const char *dev_name);

int create_memfd(int64_t size);

int create_pd_cq_qp_verbs(struct rc_context *rc_ctx);

int create_reg_mr(struct rc_context *rc_ctx);

int modify_qp_to_init(struct rc_context *rc_ctx);

int modify_qp_to_rtr(struct rc_context *rc_ctx);

int modify_qp_to_rts(struct rc_context *rc_ctx);

int post_recv(struct rc_context *rc_ctx);

int allow_recv(struct rc_context *rc_ctx);

int post_send(struct rc_context *rc_ctx);

int load_file_to_buf(struct rc_context *rc_ctx, const char *path);

void handle_completion(struct rc_context *rc_ctx, struct ibv_wc *wc);

void *rc_event_loop(void* handle);

void start_rc_event_loop(void* handle);

#endif /* P_RDMA_WRAPPER_H */