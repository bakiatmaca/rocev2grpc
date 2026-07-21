# Blog Post

## RoCE: CPU Bypass Networking - RDMA #1  
<https://bakiatmaca.com/roce-cpu-bypass-networking-rdma-1-0d0d0403599e>

## RoCE ile Remote LLM Model Yükleme: Bir PoC Üzerinden AI Altyapısına Bakış - RDMA #2  
<https://bakiatmaca.com/roce-ile-remote-llm-model-yukleme-ai-infra-rdma-2-53d07d2c27dd>


## Remote LLM model loading with RoCE

    node A (Model server)
    ./build/peer_app f ./models/Qwen2.5-7B-Instruct-Q6_K.gguf

    Node B (GPU, inference)
    ./peer_app <NODE A IP>:9012

![Demo](assets/rdma_roce_load_llm_v2.gif)