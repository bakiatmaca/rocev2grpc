#include "rdma_wrapper.h"

#include <endian.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

const char *exc_state_str[] = {
    [EXC_IDLE] = "IDLE",
    [EXC_SYNC] = "SYNC",
    [EXC_READY] = "READY",
    [EXC_BUSY] = "BUSY"
};


uint64_t buffer_checksum(const void *buf, size_t buf_size) {
    uint64_t sum = 0;
    uint8_t *p = (uint8_t *)buf;
    for (size_t i = 0; i < buf_size; i++) 
        sum += p[i];
    return sum;
}

int64_t get_file_size(const char *filename) {
    FILE *file = fopen(filename, "rb");
    
    if (file == NULL) 
        return -1; 
    
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fclose(file);
    
    return (int64_t)size;
}

void set_wr_size(struct rc_context *rc_ctx) {
    rc_ctx->wr_size = (rc_ctx->bufsize + (RC_SIZE_SGE * RC_MAX_CHUNK_SIZE) - 1) 
                                            / (RC_SIZE_SGE * RC_MAX_CHUNK_SIZE);
}

int pp_get_port_info(struct ibv_context *context, int port,
		     struct ibv_port_attr *attr)
{
	return ibv_query_port(context, port, attr);
}

void wire_gid_to_gid(const char *wgid, union ibv_gid *gid)
{
	char tmp[9];
	__be32 v32;
	int i;
	uint32_t tmp_gid[4];

	for (tmp[8] = 0, i = 0; i < 4; ++i) {
		memcpy(tmp, wgid + i * 8, 8);
		sscanf(tmp, "%x", &v32);
		tmp_gid[i] = be32toh(v32);
	}
	memcpy(gid, tmp_gid, sizeof(*gid));
}

void gid_to_wire_gid(const union ibv_gid *gid, char wgid[])
{
	uint32_t tmp_gid[4];
	int i;

	memcpy(tmp_gid, gid, sizeof(tmp_gid));
	for (i = 0; i < 4; ++i)
		sprintf(&wgid[i * 8], "%08x", htobe32(tmp_gid[i]));
}

void set_default_con_info(struct con_info *c_info) {
    c_info->lid = 1;
    c_info->qpn = -1;
    c_info->bufsize = -1;
    c_info->state = EXC_IDLE;
    
    srand48(time(NULL));
    c_info->psn = (lrand48() % 0xffffff) + 1;
    
    memset(c_info->s_gid, 0, 33);
}

void rc_destroy(struct rc_context *rc_ctx) {

    if (rc_ctx->qp) {
        ibv_destroy_qp(rc_ctx->qp);
    }
    
    if (RC_USE_COMP_CHANNEL) {
        if (rc_ctx->channel) {
            ibv_destroy_comp_channel(rc_ctx->channel);
        }
    }

    if (rc_ctx->cq) {
        ibv_destroy_cq(rc_ctx->cq);
    }
    
    if (rc_ctx->mr) {
        ibv_dereg_mr(rc_ctx->mr);
    }

    if (rc_ctx->buf) {
        if (rc_ctx->memfd > 0) {
            close(rc_ctx->memfd);

            munlock(rc_ctx->buf, rc_ctx->bufsize);
        }

        if (RC_USE_MMAP)
            munmap(rc_ctx->buf, rc_ctx->bufsize);
        else
            free(rc_ctx->buf);
    }

    if (rc_ctx->pd) {
        ibv_dealloc_pd(rc_ctx->pd);
    }
    
    if (rc_ctx->ctx) {
        ibv_close_device(rc_ctx->ctx);
    }
}

struct ibv_context *open_target_dev_ctx(const char *dev_name) {
	int num_devices = -1;
    struct ibv_device **dev_list = ibv_get_device_list(&num_devices);
    if (!num_devices) {
        perror("ibv_get_device_list");

        return NULL;
    }

    if (num_devices == 0) {
        perror("There is no RDMA device");

        ibv_free_device_list(dev_list);

        return NULL;
    }

    struct ibv_device *target = NULL;
    for (int i = 0; i < num_devices; i++) {
        if (strcmp(ibv_get_device_name(dev_list[i]), dev_name) == 0) {
            target = dev_list[i];
            break;
        }
    }

    // check device
    if (!target) {
        fprintf(stderr, "%s device not found", dev_name);

        ibv_free_device_list(dev_list);
        return NULL;
    }	

    struct ibv_context *ctx = ibv_open_device(target);
    if (!ctx) {
        perror("ibv_open_device");

        ibv_free_device_list(dev_list);
        
		return NULL;
    } else {        
        // free device list because we have ctx
        ibv_free_device_list(dev_list);
    }

	return ctx;
}

int create_memfd(int64_t size) {
    int fd = memfd_create(RC_MEMFD_NAME, MFD_CLOEXEC);
    ftruncate(fd, size);

    return fd;
}

int create_pd_cq_qp_verbs(struct rc_context *rc_ctx) {
    
    // allow protection domain
    rc_ctx->pd = ibv_alloc_pd(rc_ctx->ctx);
    if (!rc_ctx->pd) {
        perror("ibv_alloc_pd");

        return -100;
    }

    // create completion queue
    if (RC_USE_COMP_CHANNEL) {
        rc_ctx->channel = ibv_create_comp_channel(rc_ctx->ctx);
        if (!rc_ctx->channel) { 
            perror("ibv_create_comp_channel");
            return -104;
        }

        rc_ctx->cq = ibv_create_cq(rc_ctx->ctx, RC_USE_COMP_CHANNEL_MIN_CQE, NULL, rc_ctx->channel, 0);
    } else {
        rc_ctx->cq = ibv_create_cq(rc_ctx->ctx, MR_SIZE, NULL, NULL, 0);
    }


    if (!rc_ctx->cq) {
        perror("ibv_create_cq");
        return -105;
    } else {
        // check mr size
        printf("[rdma] CQ-size %d. Real CQ-size %d\n", MR_SIZE, rc_ctx->cq->cqe);
    }

    // create queue pair
    struct ibv_qp_init_attr qp_attr = {
        .send_cq    = rc_ctx->cq,
        .recv_cq    = rc_ctx->cq,
        .srq        = NULL,
        .cap = {
            .max_send_wr        = 128,
            .max_recv_wr        = 512,
            .max_send_sge       = RC_SIZE_SGE,
            .max_recv_sge       = RC_SIZE_SGE,
            .max_inline_data    = 0,
        },
        .qp_type    = IBV_QPT_RC,
        .sq_sig_all = 0,
    };
    
    rc_ctx->qp = ibv_create_qp(rc_ctx->pd, &qp_attr);
    if (!rc_ctx->qp) {
        perror("ibv_create_qp");
        return -106;
    }

    return 0;
}

int create_reg_mr(struct rc_context *rc_ctx) {

    // register memory region
    if (RC_USE_MMAP) {
        // create_memfd
        rc_ctx->memfd = create_memfd(rc_ctx->bufsize);

        if (rc_ctx->memfd < 0) {
            rc_ctx->buf = mmap(NULL, rc_ctx->bufsize,
                                PROT_READ | PROT_WRITE,
                                MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE,
                                -1, 0);
        } else {
            rc_ctx->buf = mmap(NULL, rc_ctx->bufsize,
                    PROT_READ | PROT_WRITE,
                    MAP_SHARED,  // ← MAP_POPULATE critical
                    (rc_ctx->memfd > 0 ? rc_ctx->memfd : -1), 0);
        }
    } else {
        rc_ctx->buf  = malloc(rc_ctx->bufsize);
    }

    if (rc_ctx->buf == MAP_FAILED) {
        perror("mmap");
        return -101;
    }

    if (rc_ctx->memfd > 0) {
        int ret = mlock(rc_ctx->buf, rc_ctx->bufsize);
        if (ret != 0) {
            perror("mlock");
            return -102;
        }
    }

    rc_ctx->mr = ibv_reg_mr(rc_ctx->pd, rc_ctx->buf, rc_ctx->bufsize, 
        IBV_ACCESS_LOCAL_WRITE |
        IBV_ACCESS_REMOTE_WRITE |
        IBV_ACCESS_REMOTE_READ
    );
    
    if (!rc_ctx->mr) {
        perror("ibv_reg_mr");
        return -103;
    }

    return 0;
}

int modify_qp_to_init(struct rc_context *rc_ctx) {
    
    struct ibv_qp_attr attr = {
        .qp_state           = IBV_QPS_INIT,
        .pkey_index         = 0,
        .port_num           = 1,
        .qp_access_flags    = IBV_ACCESS_REMOTE_WRITE |
                                IBV_ACCESS_REMOTE_READ  |
                                IBV_ACCESS_LOCAL_WRITE,
    };


    int ret = ibv_modify_qp(rc_ctx->qp, &attr, 
                        IBV_QP_STATE |
                        IBV_QP_PKEY_INDEX |
                        IBV_QP_PORT|
                        IBV_QP_ACCESS_FLAGS);
    
    if (ret) {
        perror("ibv_modify_qp RESET to INIT");
        return -201;
    }

    return 0;
}

int modify_qp_to_rtr(struct rc_context *rc_ctx) {
    
    struct ibv_qp_attr attr = {
        .qp_state           = IBV_QPS_RTR,
        .path_mtu           = IBV_MTU_4096,
        .dest_qp_num        = rc_ctx->peer_con_info.qpn, //FROM OOB
        .rq_psn             = rc_ctx->peer_con_info.psn, //FROM OOB
        .max_dest_rd_atomic = 1,
        .min_rnr_timer      = 12,
        .ah_attr    = {
            .is_global      = 1, // for RoCE v2
            .dlid           = rc_ctx->peer_con_info.lid, //FROM OOB
            .sl             = 0,
            .src_path_bits  = 0,
            .port_num       = 1,
            .grh    = {
                .dgid       = rc_ctx->peer_con_info.gid, //FROM OOB
                .sgid_index = 1,
                .hop_limit  = 1,
            },
        },
        
    };

    int ret = ibv_modify_qp(rc_ctx->qp, &attr, 
                        IBV_QP_STATE |
                        IBV_QP_AV |
                        IBV_QP_PATH_MTU |
                        IBV_QP_DEST_QPN |
                        IBV_QP_RQ_PSN |
                        IBV_QP_MAX_DEST_RD_ATOMIC |
                        IBV_QP_MIN_RNR_TIMER);

    if (ret) {
        perror("ibv_modify_qp INIT to RTR");
        return -202;
    }

    return 0;
}

int modify_qp_to_rts(struct rc_context *rc_ctx) {
    
    struct ibv_qp_attr attr = {
        .qp_state       = IBV_QPS_RTS,
        .timeout        = 10,
        .retry_cnt      = 7,
        .rnr_retry      = 7,
        .sq_psn         = rc_ctx->self_con_info.psn, // own PSN
        .max_rd_atomic  = 1,
    };

    int ret = ibv_modify_qp(rc_ctx->qp, &attr, 
                        IBV_QP_STATE |
                        IBV_QP_TIMEOUT |
                        IBV_QP_RETRY_CNT |
                        IBV_QP_RNR_RETRY |
                        IBV_QP_SQ_PSN |
                        IBV_QP_MAX_QP_RD_ATOMIC);

    if (ret) {
        perror("ibv_modify_qp RTR to RTS");
        return -203;
    }

    return 0;
}

int post_recv(struct rc_context *rc_ctx) {
    struct ibv_recv_wr *bad_wr;

    struct ibv_recv_wr *wr = malloc(sizeof(struct ibv_recv_wr) * rc_ctx->wr_size);
    struct ibv_sge *sge = malloc(sizeof(struct ibv_sge) * rc_ctx->wr_size);

    for (size_t k = 0; k < rc_ctx->wr_size; k++) {

        sge[k].addr = (uintptr_t)rc_ctx->buf + (RC_MAX_CHUNK_SIZE * k);
        
        if (k == rc_ctx->wr_size - 1) {
            sge[k].length = (uint32_t)(rc_ctx->bufsize - (RC_MAX_CHUNK_SIZE * k));
        } else {
            sge[k].length = (uint32_t)RC_MAX_CHUNK_SIZE;
        }

        sge[k].lkey = rc_ctx->mr->lkey,

        wr[k].wr_id      = k;
        wr[k].next       = (k < rc_ctx->wr_size -1 ) ? &wr[k+1] : NULL;
        wr[k].sg_list    = &sge[k];
        wr[k].num_sge = RC_SIZE_SGE;
    }

    int ret = ibv_post_recv(rc_ctx->qp, wr, &bad_wr);

    // free
    free(sge);
    sge = NULL;
    free(wr);
    wr = NULL;

    if (ret) {
        fprintf(stderr, "post_recv error: %d\n", ret);
        return -204;
    }

    return 0;
}

int allow_recv(struct rc_context *rc_ctx) {
    post_recv(rc_ctx);
    return 0;
}

int post_send(struct rc_context *rc_ctx) {
    struct ibv_send_wr *bad_wr;

    struct ibv_send_wr *wr = malloc(sizeof(struct ibv_send_wr) * rc_ctx->wr_size);
    struct ibv_sge *sge = malloc(sizeof(struct ibv_sge) * rc_ctx->wr_size);
    
    for (size_t k = 0; k < rc_ctx->wr_size; k++) {

        sge[k].addr = (uintptr_t)rc_ctx->buf + (RC_MAX_CHUNK_SIZE * k);

        if (k == rc_ctx->wr_size - 1) {
            sge[k].length = (uint32_t)(rc_ctx->bufsize - (RC_MAX_CHUNK_SIZE * k));
        } else {
            sge[k].length = (uint32_t)RC_MAX_CHUNK_SIZE;
        }

        sge[k].lkey = rc_ctx->mr->lkey;

        wr[k].wr_id      = k;
        wr[k].next       = (k < rc_ctx->wr_size -1 ) ? &wr[k+1] : NULL;
        wr[k].sg_list    = &sge[k];
        wr[k].num_sge    = RC_SIZE_SGE;
        wr[k].opcode     = IBV_WR_SEND;
        wr[k].send_flags = (RC_ALWAYS_SEND_SIGNALED ? IBV_SEND_SIGNALED : 0); 
    }

    int ret = ibv_post_send(rc_ctx->qp, wr, &bad_wr);

    // free
    free(sge);
    sge = NULL;
    free(wr);
    wr = NULL;

    if (ret) {
        fprintf(stderr, "ibv_post_send error: %d\n", ret);
        return -401;
    }

    return 0;
}

int load_file_to_buf(struct rc_context *rc_ctx, const char *path) {
    printf("file loading...\n");

    FILE* f = fopen(path, "rb");
    fread(rc_ctx->buf, 1, rc_ctx->bufsize, f);
    fclose(f);
    
    printf("%.2f GB %s load to buffer\n", (double)rc_ctx->bufsize / (1024*1024*1024), path);

    /*    
    arc4random_buf(rc_ctx->buf, BUF_SIZE);

    printf("%.2f GB load to buffer\n", (double)BUF_SIZE / (1024*1024*1024));
    */
    return 0;
}

void handle_completion(struct rc_context *rc_ctx, struct ibv_wc *wc) {
    switch (wc->opcode) {
        case IBV_WC_SEND:
            printf("[rc_event_loop] [send] wid: %lu len: %u\n", wc->wr_id, wc->byte_len);
            break;
        case IBV_WC_RECV:
            printf("[rc_event_loop] [recv] wid: %lu len: %u\n", wc->wr_id, wc->byte_len);

            if (rc_ctx->e_callback) {
                rc_ctx->e_callback(IBV_WC_RECV, wc);
            }
/*
            // checking all part completed
            if (wc->wr_id == RC_WR_SIZE -1 ) { 
                post_recv(rc_ctx);
            }
            */            

            break;
        case IBV_WC_RECV_RDMA_WITH_IMM:
            // RDMA write with immediate
            // wc.imm_data: immediate value (network byte order)
            //uint32_t imm = ntohl(wc.imm_data);
            break;
        default:
            printf("[rc_event_loop] WC Error: %s, wr_id=%lu\n", ibv_wc_status_str(wc->status), wc->wr_id);
            break;
    }     
}

void *rc_event_loop(void* handle) {
    struct rc_context *rc_ctx = (struct rc_context*)(handle);
    
    atomic_store(&rc_ctx->is_loop_running, 1);
    // atomic_load(&rc_ctx->is_loop_running) ? 1 : 0;

    int ret = 0;
    int ne;
    struct ibv_wc wc;
    int spin = 0;    
    
    while (atomic_load(&rc_ctx->is_loop_running)) {
        ne = ibv_poll_cq(rc_ctx->cq, 1, &wc);
        if (ne < 0) {
            fprintf(stderr, "[rc_event_loop] ibv_poll_cq error\n");

            ret = -500;
            atomic_store(&rc_ctx->is_loop_running, 0);
        }

        if (wc.status != IBV_WC_SUCCESS) {
            fprintf(stderr, "[rc_event_loop] rc_event_loop WC Error: status=%d (%s), opcode=%d, wr_id=%lu\n",
                wc.status,
                ibv_wc_status_str(wc.status),
                wc.opcode,
                wc.wr_id);

            break;
        }

        if (ne > 0) {
            handle_completion(rc_ctx, &wc);
            continue;
        }

        if (RC_USE_COMP_CHANNEL) {
            
            if (++spin < RC_EVENT_LOOP_SPIN_LIMIT) {
                continue;
            }

            // ibv_req_notify_cq
            if (ibv_req_notify_cq(rc_ctx->cq, 0)) {
                perror("ibv_req_notify_cq");
                ret = -502;
                atomic_store(&rc_ctx->is_loop_running, 0);
            }

            // do not miss cq when switch to using channel 
            ne = ibv_poll_cq(rc_ctx->cq, 1, &wc);
            if (ne > 0) {
                spin = 0;
                handle_completion(rc_ctx, &wc);
                continue;
            }

            struct ibv_cq *ev_cq;
            void *ev_ctx;
            if (ibv_get_cq_event(rc_ctx->channel, &ev_cq, &ev_ctx)) {
                
                perror("ibv_get_cq_event");
                
                ret = -503;
                atomic_store(&rc_ctx->is_loop_running, 0);
            }

            ibv_ack_cq_events(ev_cq, 1);
            spin = 0;
        }

    } // switch

    if (ret) {
        fprintf(stderr, "[rc_event_loop] error:%d\n", ret);
    }

    return NULL;
}

void start_rc_event_loop(void* handle) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    pthread_t t;
    pthread_create(&t, &attr, rc_event_loop, handle);

    pthread_attr_destroy(&attr);
}
