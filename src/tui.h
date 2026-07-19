#ifndef P_TUI_H
#define P_TUI_H

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>

#include <termios.h>
#include <unistd.h>
#include <ctype.h>

#include "grpc_wrapper/grpc_wrapper.h"
#include "rdma/rdma_wrapper.h"

#define MAX_PRINT_BUFF_SIZE 32

void print_buf_edges(const void *buf, size_t buf_size);

void enable_raw_mode(void);

void disable_raw_mode(void);

void enable_normal_mode(void);

void print_menu(int mode_client);

void print_sys_config(struct rc_context *rc_ctx);

void read_alphanumeric(char *buf, size_t buf_size);

void tui_loop(struct rc_context* _ctx);


#endif /* P_TUI_H */