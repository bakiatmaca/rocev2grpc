#ifndef GRPC_WRAPPER_H
#define GRPC_WRAPPER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CB_FUNC_EXCHANGE_PEER_INFO_REQ 1
#define CB_FUNC_EXCHANGE_PEER_INFO_RES 2
#define CB_FUNC_EXCHANGE_PEER_STATE_REQ 3
#define CB_FUNC_EXCHANGE_PEER_STATE_RES 4

#define CB_FUNC_TRIGGER_REQ 5
#define CB_FUNC_TRIGGER_RES 6

#define AC_ACTION_TRANFER_BEGIN 2
#define AC_ACTION_TRANFER_END 3

#define AC_ARG_TRANFER_TO_RAM 1
#define AC_ARG_TRANFER_TO_GPU 2

#define AC_LOAD_LLM_MODEL_FILE_TO_BUF 3
#define AC_LOAD_LLM_INIT 4
#define AC_LOAD_LLM_INFERENCE 5

typedef void* (*on_grpc_callback)(int funcid, void* data, int tag);

struct peer_info {
    int  lid;
    int  qpn;
    int  psn;
    int64_t bufsize;
    char gid[33];
};

typedef void* PeerClientHandle;

PeerClientHandle peer_client_create(const char* server_address, on_grpc_callback callback);

void peer_client_destroy(PeerClientHandle handle);

int exchange_peer_info(PeerClientHandle handle,
                                    int lid, int qpn, int psn, int64_t bufsize, char *gid);

int exchange_state(PeerClientHandle handle, int state);

int trigger(PeerClientHandle handle, int action, int arg);

int peer_server_start(const char* address, on_grpc_callback callback);
void peer_server_stop(void);

int peer_server_is_running(void);

#ifdef __cplusplus
}
#endif

#endif /* GRPC_WRAPPER_H */