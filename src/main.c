#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>       /* sleep() */

#include <termios.h>
#include <unistd.h>
#include <ctype.h>

#include "grpc_wrapper/grpc_wrapper.h"
#include "rdma/rdma_wrapper.h"
#include "tui.h"

#include "cuda/kernels.h"
#include "llama/llama_wrapper.h"

#define SERVER_ADDR "0.0.0.0:9012"

#define RC_DEVICE_NAME "irdma0\0"
#define RC_PORT_NUM 1
#define RC_GID_INDEX 1

struct rc_context _ctx = {0};
PeerClientHandle client;
void* grpc_callback(int funcid, void* data, int tag);

void* rc_event_callback(int event, void* data);

char param[1024];

int main(int argc, const char **argv) {

    printf("Simple RDMA RoCEv2 app\n\tRunning:");

    if (argc > 1) {
        if (argv[1][0] == 'f') {
            printf("[gRPC server mode]\n");
            strcpy(param, argv[2]);
        } else {
            _ctx.mode_client = 1;
            printf("[gRPC client mode]\n");
            strcpy(param, argv[1]);
        }
    } else {
        printf("[gRPC server mode]\n");
        strcpy(param, "./models/qwen3-4b-q4_k_m.gguf"); // use default
    }

    // set event callback
    _ctx.e_callback = rc_event_callback;

    // open device
    _ctx.ctx = open_target_dev_ctx(RC_DEVICE_NAME);
    if (_ctx.ctx) {
        fprintf(stdout, "[rdma] opened ibv device [%s]\n", RC_DEVICE_NAME);
    } else {
        fprintf(stderr, "[rdma] cannot be opened ibv device [%s]\n", RC_DEVICE_NAME);
        goto out;
    }

    // set default values
    set_default_con_info(&_ctx.self_con_info);
    set_default_con_info(&_ctx.peer_con_info);
    _ctx.self_con_info.lid = RC_PORT_NUM;

    // set bufsize from model file
    if (!_ctx.mode_client) {
        _ctx.bufsize = get_file_size(param);
        _ctx.self_con_info.bufsize = _ctx.bufsize;
        if (_ctx.self_con_info.bufsize < 0 ) {
            fprintf(stderr, "cannot read file %s\n", param);
            goto out;
        }

        // set calculate wr size
        set_wr_size(&_ctx);
    }

    // set self gid
    if (ibv_query_gid(_ctx.ctx, _ctx.self_con_info.lid, RC_GID_INDEX, &_ctx.self_con_info.gid)) {
        fprintf(stderr, "cannot read sgid of index %d\n", RC_GID_INDEX);
        goto out;
    }

    // create verbs
    int ret = create_pd_cq_qp_verbs(&_ctx); 
    if (ret != 0) {
        fprintf(stderr, "create_pd_cq_qp_verbs error: %d\n", ret);
        goto out;
    }

    _ctx.self_con_info.qpn = _ctx.qp->qp_num;

    // set self connection info
    gid_to_wire_gid(&_ctx.self_con_info.gid, _ctx.self_con_info.s_gid);
    printf("[rdma] lid:%d\n", _ctx.self_con_info.lid);
    printf("[rdma] qpn:%d\n", _ctx.self_con_info.qpn);
    printf("[rdma] psn:%d\n", _ctx.self_con_info.psn);
    printf("[rdma] gid:%s\n", _ctx.self_con_info.s_gid);
    //printf("[rdma] bufsize:%ld\n", _ctx.self_con_info.bufsize);

    if (!_ctx.mode_client) {
        printf("[rdma] buf_size:%ld\n", _ctx.bufsize);
        printf("[rdma] wr_size:%ld\n", _ctx.wr_size);
    }

    if (!modify_qp_to_init(&_ctx)) {
        printf("[rdma] qp reset to init\n");
    } else {
        goto out;
    }

    if (_ctx.mode_client) {
        client = peer_client_create(param, grpc_callback);
        if (!client) {
            fprintf(stderr, "[grpc] Client cannot be created\n");
            peer_server_stop();
            goto out;
        }

        printf("[grpc] Client connected to %s\n\n", param);
        
        if (exchange_peer_info(client, 
                _ctx.self_con_info.lid, _ctx.self_con_info.qpn,
                _ctx.self_con_info.psn, _ctx.self_con_info.bufsize, _ctx.self_con_info.s_gid) == 0) {
        } else {
            fprintf(stderr, "[grpc] ExchangePeerInfo failed\n");
            goto out;
        }

        //getchar(); // wait

    } else {
        printf("[grpc] Server starting: %s\n", SERVER_ADDR);

        if (peer_server_start(SERVER_ADDR, grpc_callback) != 0) {
            fprintf(stderr, "[grpc] Server cannot be started\n");
            goto out;
        }

        printf("[grpc] Server running (is_running=%d)\n\n", peer_server_is_running());
        
        //getchar(); // wait
    }

    //print sys config
    print_sys_config(&_ctx);

    //test cuda
    //allocati_dummy_gpu_mem();

    // interactive TUI
    tui_loop(&_ctx);

    if (_ctx.mode_client) {
        peer_client_destroy(client);
        printf("[main] client closing.\n");        
    } else {
        printf("\n[main] Server closing...\n");
        peer_server_stop();
    }

out:
    llm_free();
    atomic_store(&_ctx.is_loop_running, 0);
    rc_destroy(&_ctx);

    return EXIT_SUCCESS;
}

void* do_exchange_state(void* data) {
    exchange_state(client, (exc_state)(intptr_t)data);
    return NULL;
}

void on_exchange_state(void* userdata) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    pthread_t t;
    pthread_create(&t, &attr, do_exchange_state, userdata);

    pthread_attr_destroy(&attr);
}

void* rc_event_callback(int event, void* data) {
    switch (event) {
    case AC_ARG_TRANFER_TO_RAM:
        if (!_ctx.mode_client)
            break; // only using client mode

        trigger(client, AC_ACTION_TRANFER_BEGIN, (int)(intptr_t)event);

        break;
    case IBV_WC_RECV:
        struct ibv_wc *wc = (struct ibv_wc*)data;

        // checking all part completed
        if (wc->wr_id == _ctx.wr_size -1 ) { 
            post_recv(&_ctx);

            //toto: copy buf to GPU
        }

        break;
    case AC_LOAD_LLM_MODEL_FILE_TO_BUF:
        load_file_to_buf(&_ctx, param);
        break;        
    case AC_LOAD_LLM_INIT:
        char path[64];
        snprintf(path, sizeof(path), "/proc/self/fd/%d",_ctx.memfd);

        // load llm model
        llm_init(path);

        break;
    case  AC_LOAD_LLM_INFERENCE:
        char* prompt_buf = (char*)data;

        char o_buf[RC_LLM_OUPUT_BUF_SIZE];
        if (llm_generate(prompt_buf, o_buf, RC_LLM_OUPUT_BUF_SIZE, RC_LLM_USE_MAX_TOKEN)) {
            perror("llm_generate");
        } else {
            printf("\n[llama.cpp] prompt > %s\n", prompt_buf);
            printf("\n[llama.cpp] output > %s\n", o_buf);
        }
    
        break;
    default:
        break;
    }
    return NULL;
}

void ctx_state_handle() {
    if (_ctx.self_con_info.state == EXC_SYNC 
        && _ctx.peer_con_info.state == EXC_SYNC) {

        if (create_reg_mr(&_ctx) == 0) { // late crete mr

            if (!allow_recv(&_ctx)) {
                printf("[rdma] allow_recv\n");
            } else {
                perror("allow_recv");
            }

            if (modify_qp_to_rtr(&_ctx) == 0) {
                printf("[rdma] modify_qp_to_rtr\n");
                if (modify_qp_to_rts(&_ctx) == 0) {
                    printf("[rdma] modify_qp_to_rts\n");
    
                    _ctx.self_con_info.state = EXC_READY;
                    on_exchange_state((void*)(intptr_t)_ctx.self_con_info.state);
    
                    //start_rc_event_loop
                    start_rc_event_loop(&_ctx);
                }
            }

        } 
    } else if (_ctx.self_con_info.state == EXC_READY) {
        print_menu(_ctx.mode_client);
    }
}

void* grpc_callback(int funcid, void* data, int tag) {
    //printf("[grpc-callback] Callback called, func id=%d\n", funcid);
    
    void* cb_res = NULL;

    switch (funcid) {
    case CB_FUNC_EXCHANGE_PEER_INFO_REQ:
        struct peer_info* c_peer = malloc(sizeof(struct peer_info));

        c_peer->lid = _ctx.self_con_info.lid;
        c_peer->qpn = _ctx.self_con_info.qpn;
        c_peer->psn = _ctx.self_con_info.psn;
        c_peer->bufsize = _ctx.self_con_info.bufsize;
        
        strncpy(c_peer->gid, _ctx.self_con_info.s_gid, 32);
        c_peer->gid[32] = '\0';

        cb_res = c_peer;

        [[fallthrough]];
    case CB_FUNC_EXCHANGE_PEER_INFO_RES:
        struct peer_info* p_info = (struct peer_info*)data;

        // set peer connection info
        _ctx.peer_con_info.lid = p_info->lid;
        _ctx.peer_con_info.qpn = p_info->qpn;
        _ctx.peer_con_info.psn = p_info->psn;
        _ctx.peer_con_info.bufsize = p_info->bufsize;

        strncpy(_ctx.peer_con_info.s_gid, p_info->gid, 32);
        _ctx.peer_con_info.s_gid[32] = '\0';
        wire_gid_to_gid(_ctx.peer_con_info.s_gid, &_ctx.peer_con_info.gid);

        if (_ctx.mode_client) {
            _ctx.bufsize = p_info->bufsize;
            _ctx.self_con_info.bufsize = _ctx.bufsize;

            // set calculate wr size
            set_wr_size(&_ctx);
        }

        // print peer info
        printf("[grpc-callback]-[ExchangePeerInfo] Remote Peer Info\n");
        printf("  lid : %d\n",  _ctx.peer_con_info.lid);
        printf("  qpn : %d\n",  _ctx.peer_con_info.qpn);
        printf("  psn : %d\n",  _ctx.peer_con_info.psn);
        printf("  gid : %s\n",  _ctx.peer_con_info.s_gid);
        printf("  bufsize : %ld\n",  _ctx.peer_con_info.bufsize);

        _ctx.self_con_info.state = EXC_SYNC;
        on_exchange_state((void*)(intptr_t)_ctx.self_con_info.state);

        break;
    case CB_FUNC_EXCHANGE_PEER_STATE_REQ:
        if (_ctx.self_con_info.state == EXC_IDLE) {
            _ctx.self_con_info.state = (_ctx.peer_con_info.qpn >= 0 ? EXC_SYNC : EXC_IDLE);
        }
        
        cb_res = (void *)(intptr_t)_ctx.self_con_info.state;

        [[fallthrough]];
    case CB_FUNC_EXCHANGE_PEER_STATE_RES:
        int state = (int)(intptr_t)data;
        _ctx.peer_con_info.state = state;

        printf("[grpc-callback]-[ExchangeState]\n");
        printf("  Remote state : %s (%d)\n",  exc_state_str[_ctx.peer_con_info.state], _ctx.peer_con_info.state);
        printf("  Local  state : %s (%d)\n",  exc_state_str[_ctx.self_con_info.state], _ctx.self_con_info.state);        
        
        // handle state
        ctx_state_handle();
        
        break;
    case CB_FUNC_TRIGGER_REQ:

        printf("[grpc] Request data transfer to remote %s\n", (tag == AC_ARG_TRANFER_TO_RAM ? "RAM" : "GPU"));
        if (post_send(&_ctx)) {
            perror("post_send");
        }

        [[fallthrough]];
    case CB_FUNC_TRIGGER_RES:
        
        break;
    default:
        break;
    }
    
    return cb_res;
}

