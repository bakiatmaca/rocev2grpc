#ifndef P_LLAMA_WRAPPER_H
#define P_LLAMA_WRAPPER_H

#define RC_LLM_PROMT_BUF_SIZE 1024
#define RC_LLM_OUPUT_BUF_SIZE 4096
#define RC_LLM_USE_MAX_TOKEN 256

#ifdef __cplusplus
extern "C" {
#endif

int llm_init(const char* model_path);

int llm_generate(const char* prompt,
                            char* out, int out_len, int max_tokens);

void llm_free(void);

#ifdef __cplusplus
}
#endif

#endif /* P_LLAMA_WRAPPER_H */