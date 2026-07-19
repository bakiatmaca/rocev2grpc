#include <sys/stat.h>

#include "tui.h"
#include "llama/llama_wrapper.h"

#include "cuda/kernels.h"

static struct termios orig_termios;

void print_buf_edges(const void *buf, size_t buf_size) {
    const uint8_t *b = (const uint8_t *)buf;

    /* first 16 byte */
    printf("first %d bytes : ", MAX_PRINT_BUFF_SIZE);
    for (size_t i = 0; i < MAX_PRINT_BUFF_SIZE; i++)
        printf("%02x ", b[i]);

    printf("| ");
    for (size_t i = 0; i < 16; i++)
        printf("%c", (b[i] >= 32 && b[i] < 127) ? b[i] : '.');
    printf("\n");

    /* last 16 byte */
    printf("last %d bytes  : ", MAX_PRINT_BUFF_SIZE);
    for (size_t i = buf_size - MAX_PRINT_BUFF_SIZE; i < buf_size; i++)
        printf("%02x ", b[i]);

    printf("| ");
    for (size_t i = buf_size - 16; i < buf_size; i++)
        printf("%c", (b[i] >= 32 && b[i] < 127) ? b[i] : '.');        
    printf("\n");

/*
    uint8_t *p = (uint8_t *)buf;
    size_t offset_6g = 3UL * CHUNK_SIZE;

    fprintf(stderr, "6GB before 16 byte: ");
    for (int i = 16; i > 0; i--) fprintf(stderr, "%02x ", p[offset_6g - i]);
    fprintf(stderr, "\n6GB after 16 byte: ");
    for (int i = 0; i < 16; i++) fprintf(stderr, "%02x ", p[offset_6g + i]);
    fprintf(stderr, "\n");
*/
}

void enable_raw_mode(void) {
    struct termios raw;
    tcgetattr(STDIN_FILENO, &orig_termios);
    raw = orig_termios;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VMIN]  = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}

void disable_raw_mode(void) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enable_normal_mode(void) {
    struct termios normal = orig_termios;
    normal.c_lflag |= (ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &normal);
}

void print_menu(int mode_client) {
    printf("\n[*] Operations\n");
    printf("        r → Read Local Buffer\n");
    printf("        w → Write Raw Data to Local Buffer\n");
    printf("        s → Send Local Buffer Data to Remote Buffer via RDMA\n");
    if (!mode_client) {
        printf("        l → Load Model File to Buffer\n");
    }
    printf("        c → Local Buffer Checksum\n");
    printf("        o → Info\n");
    if (mode_client) {
        printf("        t → Request to Transfer Data to Remote RAM via RDMA\n");
        printf("        i → Initialize LLM Model From Buffer\n");
        printf("        p → LLM inference\n");
    }
    printf("        g → GPU Info\n");
    printf("        h → Help\n");
    printf("        q → Exit\n");
}

void print_sys_config(struct rc_context *rc_ctx) {
    struct ibv_device_attr attr;
    ibv_query_device(rc_ctx->ctx, &attr);
    
    size_t actual_size = -1;
    if (rc_ctx->memfd > 0) {
        struct stat st;
        fstat(rc_ctx->memfd, &st);
        actual_size = st.st_size;
    }

    printf("[info] System configuration\n");
    printf("         ~%.2f GB buffer (%lu sge in %zu wr)\n", ( rc_ctx->bufsize > 0 ? (double)rc_ctx->bufsize / (1024*1024*1024) : 0), RC_SIZE_SGE, rc_ctx->wr_size);
    printf("         memory allocation method : %s\n", (RC_USE_MMAP ? "mmap" : "malloc") );
    printf("         using memfd (fd:%d, size:%zu) : %s\n", rc_ctx->memfd, actual_size, (rc_ctx->memfd > 0 ? "yes" : "no") );
    printf("         always send signaled=%d\n", RC_ALWAYS_SEND_SIGNALED);
    printf("         max_mr_size=%lu\n", attr.max_mr_size);
    printf("         max_sge=%d\n", attr.max_sge);
    printf("         max_sge_rd=%d\n", attr.max_sge_rd);
    printf("\n");
}

void read_alphanumeric(char *buf, size_t buf_size) {
    enable_normal_mode();
    fflush(stdout);

    if (fgets(buf, (int)buf_size, stdin) != NULL) {
        size_t len = strlen(buf);
        if (len > 0 && buf[len - 1] == '\n')
            buf[len - 1] = '\0';
    }

    enable_raw_mode();
}

void tui_loop(struct rc_context* _ctx) {
    enable_raw_mode();

    char c;
    int running = 1;

    while (running) {
        read(STDIN_FILENO, &c, 1);

        switch (c) {
            case 'r':
                printf("[Read Local Buffer]\n");
                //post_recv(_ctx, 1);
                
                print_buf_edges(_ctx->buf, _ctx->bufsize);

                break;
            case 'w':
                printf("[Write Raw Data to Local Buffer]\n");
                printf("data : ");
                char value[MAX_PRINT_BUFF_SIZE] = {0};
                read_alphanumeric(value, MAX_PRINT_BUFF_SIZE);
                if (value[0] != '\0') {
                    memcpy(_ctx->buf, &value, sizeof(value));

                    if (sizeof(_ctx->buf) < MAX_PRINT_BUFF_SIZE) {
                        printf("Current buf (first %d bytes) : %s\n", MAX_PRINT_BUFF_SIZE, (char *)_ctx->buf);
                    }
                    else {
                        printf("Current buf : (buffer size) %ld\n", sizeof(_ctx->buf));
                    }
                }

                break;
            case 's':
                printf("[Send Local Buffer Data to Remote Buffer via RDMA]\n");
                if (post_send(_ctx)) {
                    perror("post_send");
                } else {
                    printf("Sent via RDMA RoCEv2\n");
                }

                break;
            case 'l':
                if (!_ctx->mode_client) {
                    printf("[Load Model File to Buffer]\n");
                    _ctx->e_callback(AC_LOAD_LLM_MODEL_FILE_TO_BUF, 0);
                }
                break;
            case 'i':
                if (_ctx->mode_client) {
                    printf("[Initialize LLM Model From Buffer]\n");
                    _ctx->e_callback(AC_LOAD_LLM_INIT, 0);
                }
                break;
            case 'p':
                if (_ctx->mode_client) {
                    printf("[LLM inference]\n");
                    printf("prompt > ");
                    char prompt_str[RC_LLM_PROMT_BUF_SIZE] = {0};
                    read_alphanumeric(prompt_str, RC_LLM_PROMT_BUF_SIZE);
                    if (prompt_str[0] != '\0') {
                        _ctx->e_callback(AC_LOAD_LLM_INFERENCE, prompt_str);
                    }
                }
                break;                
            case 'c':
                printf("[Local Buffer Checksum]\n");
                printf("calculating...\n");
                printf("buffer checksum : %lu\n", buffer_checksum(_ctx->buf, _ctx->bufsize));
                break;
            case 'o':
                printf("[Info]\n");
                print_sys_config(_ctx);
                break;
            case 't':
                if (_ctx->mode_client) {
                    printf("[Request to Transfer Data to Remote RAM via RDMA]\n");
                    _ctx->e_callback(AC_ARG_TRANFER_TO_RAM, 0);
                }
                break;
            case 'g':
                printf("[GPU Info]\n");
                get_gpu_info();
                break;                
            case 'h':
                print_menu(_ctx->mode_client);
                break;
            case 'q':
                printf("\nExiting...\n");
                running = 0;
                continue;
                break;                
            default:
                printf("[?] press 'q' to exit\n");
                break;
        }
    }

    disable_raw_mode();    
}
