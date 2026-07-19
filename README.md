# Blog Post

## RoCE: CPU Bypass Networking - RDMA #1  
<https://bakiatmaca.com/roce-cpu-bypass-networking-rdma-1-0d0d0403599e>

## RoCE ile Remote LLM Model Yükleme: Bir PoC Üzerinden AI Altyapısına Bakış - RDMA #2  
<https://bakiatmaca.com/roce-ile-remote-llm-model-yukleme-ai-infra-rdma-2-53d07d2c27dd>


## RoCE with remote LLM model loading

## node A
    ./build/peer_app f ./models/Qwen2.5-7B-Instruct-Q6_K.gguf

## Node B
    ./peer_app 192.168.2.142:9012


## for Rocky Linux release 10.2 (Red Quartz) 
### Enable CRB repos (protobuf-devel)
    sudo dnf config-manager --set-enabled crb

### Install EPEL 10 repo(grpc-devel)
    sudo dnf install -y epel-release

### Update repo
    sudo dnf makecache

### for grpc
    sudo dnf install \
        grpc \
        grpc-cpp \
        grpc-devel \
        grpc-plugins \
        protobuf \
        protobuf-devel \
        protobuf-compiler

### check libs
    pkg-config --modversion grpc++
    pkg-config --modversion protobuf

### check Headers
    ls /usr/include/grpc/grpc.h
    ls /usr/include/grpcpp/grpcpp.h

### Line load fro CPU utilization test
### server
    iperf3 -s

###  client
    iperf3 -c <NODE_A_IP> -n 8G -b 25G -i 1
    iperf3 -c <NODE_A_IP> -u -n 8G -b 25G -i 1
    
    iperf3 -c 10.10.8.30 -n 8G -b 25G -i 1
    
#### iterational test
    for i in $(seq 1 20); do
        iperf3 -c 10.10.8.30 -n 8G -J > result_$i.json
        sleep 2
    done
