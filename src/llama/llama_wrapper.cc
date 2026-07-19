#include "llama_wrapper.h"

#include <llama.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

extern "C" {

static llama_model* g_model = NULL;    

extern "C" int llm_init(const char* model_path) {
    ggml_backend_load_all();

    llama_model_params params = llama_model_default_params();
    params.n_gpu_layers = 99;
    params.use_mmap     = true;

    g_model = llama_model_load_from_file(model_path, params);

    if (!g_model) {
        perror("llama_model_load_from_file");
        return -600;
    }    

    return g_model ? 0 : -1;
}

int llm_generate(const char* prompt,
                            char* out, int out_len, int max_tokens) {
    const llama_vocab* vocab = llama_model_get_vocab(g_model);

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx   = 2048;          // bağlam penceresi
    cparams.n_batch = 512;
    llama_context* ctx = llama_init_from_model(g_model, cparams);
    if (!ctx) { fprintf(stderr, "context could not be created.i\n"); return -1; }

    //llama_sampler* smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
    //llama_sampler_chain_add(smpl, llama_sampler_init_greedy());

    llama_sampler* smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(smpl, llama_sampler_init_top_k(40));
    llama_sampler_chain_add(smpl, llama_sampler_init_top_p(0.95f, 1));
    llama_sampler_chain_add(smpl, llama_sampler_init_temp(0.8f));
    llama_sampler_chain_add(smpl, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));    

    int n_prompt = -llama_tokenize(vocab, prompt, strlen(prompt), NULL, 0, true, true);

    std::vector<llama_token> tokens(n_prompt);
    if (llama_tokenize(vocab, prompt, strlen(prompt),
                       tokens.data(), tokens.size(), true, true) < 0) {

        fprintf(stderr, "tokenize error\n");
        llama_sampler_free(smpl); llama_free(ctx);
        return -2;
    }

    llama_batch batch = llama_batch_get_one(tokens.data(), tokens.size());

    int out_pos = 0;
    
    for (int n = 0; n < max_tokens; n++) {

        if (llama_decode(ctx, batch) != 0) {
            fprintf(stderr, "decode error\n");
            break;
        }

        llama_token new_token = llama_sampler_sample(smpl, ctx, -1);

        if (llama_vocab_is_eog(vocab, new_token)) break;

        char piece[256];
        int n_chars = llama_token_to_piece(vocab, new_token, piece, sizeof(piece), 0, true);
        
        if (n_chars > 0 && out_pos + n_chars < out_len) {
            memcpy(out + out_pos, piece, n_chars);
            out_pos += n_chars;
        }

        batch = llama_batch_get_one(&new_token, 1);
    }

    out[out_pos] = '\0';

    llama_sampler_free(smpl);
    llama_free(ctx);

    return 0;
}

void llm_free(void) {
    if (g_model) { 
        llama_model_free(g_model); g_model = nullptr;
    }
}

}