#include <cuda_runtime.h>
#include <stdio.h>

#define CUDA_CHECK(err) \
    if (err != cudaSuccess) { \
        fprintf(stderr, "CUDA error: %s - %s:%d\n", \
                cudaGetErrorString(err), __FILE__, __LINE__); \
        return -1; \
    }

extern "C" {


void get_gpu_info() {
    
    int device_count = 0;
    cudaGetDeviceCount(&device_count);

    if (device_count < 0) {
        device_count = 0;
    }

    printf("Nvidia GPU count: %d\n\n", device_count);

    for (int i = 0; i < device_count; i++) {
        cudaDeviceProp prop;
        cudaGetDeviceProperties(&prop, i);

        printf("=== GPU %d ===\n", i);
        printf("Name                : %s\n",  prop.name);
        printf("VRAM                : %.0f MB\n",
               prop.totalGlobalMem / 1024.0 / 1024.0);
        printf("Compute Capability  : %d.%d\n",
               prop.major, prop.minor);
        printf("SM Count            : %d\n",  prop.multiProcessorCount);
        printf("Max Threads/Block   : %d\n",  prop.maxThreadsPerBlock);
        printf("Shared Mem/Block    : %zu KB\n",
               prop.sharedMemPerBlock / 1024);
        printf("L2 Cache            : %d MB\n",
               prop.l2CacheSize / 1024 / 1024);
        printf("Memory Bus Width    : %d bit\n", prop.memoryBusWidth);
        printf("PCIe Bus ID         : %d:%d.%d\n\n",
               prop.pciBusID, prop.pciDeviceID, prop.pciDomainID);
    }
}    

int dummy_allocation_gpu_mem() {

    printf("dummy_allocation_gpu_mem\n");
    size_t size = 1UL * 1024 * 1024 * 1024 * sizeof(float);

    float *h_data;
    CUDA_CHECK(cudaMallocHost(&h_data, size));

    float *d_data;
    CUDA_CHECK(cudaMalloc(&d_data, size));

    // copy RAM -> GPU
    CUDA_CHECK(cudaMemcpy(d_data, h_data, size, cudaMemcpyHostToDevice));
    
    // copy GPU -> RAM
    CUDA_CHECK(cudaMemcpy(h_data, d_data, size, cudaMemcpyDeviceToHost));

    printf("(dummy_allocation_gpu_mem) press nay key...");
    getchar();

    cudaFree(d_data);
    cudaFreeHost(h_data);    

    return 0;
}

}