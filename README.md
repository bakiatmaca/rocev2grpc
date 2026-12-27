# rocev2grpc

Remote LLM loading over RoCEv2 RDMA, with gRPC as the out-of-band control plane.

A proof of concept that transfers a GGUF model from one node to another over RoCEv2 and runs it with llama.cpp on the receiving node's GPU.

## Blog posts

- RoCE: CPU Bypass Networking - RDMA #1 [English](https://medium.com/@bakituranatmaca/roce-cpu-bypass-networking-rdma-1-9a4d8787cc09), [Türkçe](https://bakiatmaca.com/roce-cpu-bypass-networking-rdma-1-0d0d0403599e)

- Remote LLM Loading over RoCE: A Look at AI Infrastructure Through a PoC — RDMA #2 [English](https://medium.com/@bakituranatmaca/remote-llm-loading-over-roce-a-look-at-ai-infrastructure-through-a-poc-rdma-2-0dbaec34d3db), [Türkçe](https://bakiatmaca.com/roce-ile-remote-llm-model-yukleme-ai-infra-rdma-2-53d07d2c27dd)

## How it works

- **Control plane:** gRPC exchanges the connection information (GID, QPN, PSN) and the transfer metadata between the nodes.
- **Data plane:** the model is transferred over RoCEv2 into a registered memory buffer on Node B.
- **Loading:** the buffer is backed by a memfd, and llama.cpp opens it through `/proc/self/fd/<fd>`, so the model is loaded from memory without an extra copy.

[![Demo](assets/rdma_roce_load_llm_v2.gif)](assets/rdma_roce_load_llm_v2.gif)

## Requirements

- Linux with a RoCEv2-capable NIC and rdma-core (libibverbs)
- gRPC and Protobuf (grpc++, protoc, grpc_cpp_plugin)
- CUDA toolkit (nvcc, cudart) and an NVIDIA GPU on the inference node
- llama.cpp libraries (libllama, libggml)

The same binary runs on both nodes, so both nodes need these libraries installed.

A lossless Ethernet fabric (PFC/ECN) is recommended. For testing, the NIC ports can be connected directly with a DAC cable.

## Build

```bash
make build
```

The binary is created at `build/peer_app`.

## Usage

Node A (model server):

```bash
./build/peer_app f ./models/Qwen2.5-7B-Instruct-Q6_K.gguf
```

Node B (GPU, inference):

```bash
./build/peer_app <NODE_A_IP>:9012
```

## Test environment

Tested on two Proxmox VMs running Rocky Linux 10.2, each with one port of an Intel E810-XXV NIC via PCIe passthrough. Node B uses a GeForce RTX 3060 Ti, which does not support GPUDirect RDMA, so the model is copied to system memory first and then to GPU memory. See the RDMA #2 blog post for the full environment details.

## License

[Apache-2.0](LICENSE)