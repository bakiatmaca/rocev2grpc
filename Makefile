CC       = gcc
CXX      = g++
PROTOC   = protoc
NVCC     = nvcc

GRPC_PLUGIN = $(shell which grpc_cpp_plugin)
CUDA    = /usr/local/cuda

CFLAGS   = -g3 -O0 -DDEBUG -Wall -Wextra -std=c11 
CXXFLAGS = -g3 -O0 -DDEBUG -Wall -Wextra -std=c++17 \
           $(shell pkg-config --cflags grpc++ protobuf)

LIBS     = $(shell pkg-config --libs grpc++ protobuf grpc) -libverbs -L$(CUDA)/lib64 -lcudart -lllama -lggml

SRC_DIR     = src
GRPC_DIR    = $(SRC_DIR)/grpc_wrapper
BUILD_DIR   = build

RDMA_DIR    = $(SRC_DIR)/rdma
LLAMA_DIR   = $(SRC_DIR)/llama

GEN_DIR     = $(GRPC_DIR)
CUDA_DIR    = $(SRC_DIR)/cuda

PROTO_FILE  = $(GRPC_DIR)/peer_info.proto

GEN_SRCS    = $(GRPC_DIR)/peer_info.pb.cc \
              $(GRPC_DIR)/peer_info.grpc.pb.cc

GRPC_SRCS   = $(GRPC_DIR)/grpc_wrapper.cc \
			  $(GRPC_DIR)/peer_server.cc

C_SRCS      = $(SRC_DIR)/main.c \
			  $(SRC_DIR)/tui.c \
			  $(RDMA_DIR)/rdma_wrapper.c \
			  $(LLAMA_DIR)/llama_wrapper.cc

CU_SRCS     = $(CUDA_DIR)/kernels.cu

GEN_OBJS    = $(patsubst $(GRPC_DIR)/%.cc,	$(BUILD_DIR)/grpc/%.o,	$(GEN_SRCS))
GRPC_OBJS   = $(patsubst $(GRPC_DIR)/%.cc,	$(BUILD_DIR)/grpc/%.o,	$(GRPC_SRCS))
C_OBJS      = $(patsubst $(SRC_DIR)/%.c,	$(BUILD_DIR)/src/%.o,	$(C_SRCS))
OBJS_CU     = $(patsubst $(CUDA_DIR)/%.cu,	$(BUILD_DIR)/src/cuda/%.o,	$(CU_SRCS))

ALL_OBJS    = $(GEN_OBJS) $(GRPC_OBJS) $(C_OBJS) $(OBJS_CU)

TARGET      = $(BUILD_DIR)/peer_app

PROTO_STAMP = $(BUILD_DIR)/.proto_stamp

.PHONY: build proto clean info

build: proto $(TARGET)
proto: $(PROTO_STAMP)

$(PROTO_STAMP): $(PROTO_FILE)
	mkdir -p $(BUILD_DIR)
	$(PROTOC) \
	    --cpp_out=$(GRPC_DIR) \
	    --grpc_out=$(GRPC_DIR) \
	    --plugin=protoc-gen-grpc=$(GRPC_PLUGIN) \
	    --proto_path=$(GRPC_DIR) \
	    $<
	touch $(PROTO_STAMP)

$(GEN_OBJS): $(PROTO_STAMP)

$(BUILD_DIR)/grpc/%.o: $(GRPC_DIR)/%.cc
	mkdir -p $(BUILD_DIR)/grpc
	$(CXX) $(CXXFLAGS) -I$(GRPC_DIR) -c -o $@ $<

$(BUILD_DIR)/$(SRC_DIR)/%.o: $(SRC_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(RDMA_DIR) -I$(LLAMA_DIR) -I$(GRPC_DIR) -c -o $@ $<

$(BUILD_DIR)/$(CUDA_DIR)/%.o: $(CUDA_DIR)/%.cu
	mkdir -p $(BUILD_DIR)/$(CUDA_DIR)
	$(NVCC) -c $< -o $@
#	$(NVCC) -arch=sm_86 -c $< -o $@	

$(TARGET): $(ALL_OBJS)
	mkdir -p $(BUILD_DIR)
	$(CXX) -o $@ $^ $(LIBS)

info:
	@echo "BUILD_DIR  : $(BUILD_DIR)"
	@echo "CFLAGS     : $(CFLAGS)"
	@echo "CXXFLAGS   : $(CXXFLAGS)"
	@echo "TARGET     : $(TARGET)"

clean:
	rm -rf build/
	rm -f  $(GRPC_DIR)/peer_info.pb.cc \
	       $(GRPC_DIR)/peer_info.pb.h \
	       $(GRPC_DIR)/peer_info.grpc.pb.cc \
	       $(GRPC_DIR)/peer_info.grpc.pb.h