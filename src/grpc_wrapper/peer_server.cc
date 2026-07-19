#include "grpc_wrapper.h"
#include <grpcpp/grpcpp.h>
#include "peer_info.grpc.pb.h"

#include <atomic>
#include <memory>
#include <string>
#include <thread>

static on_grpc_callback g_callback = nullptr;

class PeerServiceImpl final : public peer::PeerService::Service {

    grpc::Status ExchangePeerInfo(grpc::ServerContext* /*ctx*/,
                             const peer::PeerInfo* request,
                             peer::PeerInfo* response) override {

        struct peer_info o_info;

        o_info.lid = request->lid();
        o_info.qpn = request->qpn();
        o_info.psn = request->psn();
        o_info.bufsize = request->bufsize();

        strncpy(o_info.gid, request->gid().c_str(), 32);
        o_info.gid[32] = '\0';

        struct peer_info* c_peer;
        if (g_callback) {
            void* res = g_callback(CB_FUNC_EXCHANGE_PEER_INFO_REQ, &o_info, 0);
            if (res) {
                c_peer = (struct peer_info*)res;
            } else {
                return grpc::Status::CANCELLED;
            }            
        }

        response->set_lid(c_peer->lid);
        response->set_qpn(c_peer->qpn);
        response->set_psn(c_peer->psn);
        response->set_bufsize(c_peer->bufsize);
        response->set_gid(c_peer->gid, 32);

        if (c_peer) {
            free(c_peer);
            c_peer = NULL;
        }
        
        return grpc::Status::OK;
    }

    grpc::Status ExchangeState(grpc::ServerContext* /* ctx */, 
                                    const peer::StateRequest* request, 
                                    peer::StateResponse* response) override {

        intptr_t c_state = 0;

        if (g_callback) {
            void* res = g_callback(CB_FUNC_EXCHANGE_PEER_STATE_REQ, (void *)(intptr_t)request->param(), 0);
            if (res) {
                c_state = (int)(intptr_t)res;
            }
        }

        response->set_state(c_state);

        return grpc::Status::OK;
    }

    grpc::Status Trigger(grpc::ServerContext* /* ctx */, 
                                    const peer::TriggerRequest* request, 
                                    peer::TriggerResponse* /* response */ )  override {


        if (g_callback) {
            void* res = g_callback(CB_FUNC_TRIGGER_REQ, (void *)(intptr_t)request->action(), request->arg());
            if (res) {
                // todo:
            }
        }

        return grpc::Status::OK;
    }
};


static std::unique_ptr<grpc::Server> g_server;
static std::thread g_thread;
static std::atomic<int> g_running{0};

static void server_thread_func(const std::string address) {
    PeerServiceImpl service;
    grpc::ServerBuilder builder;

    grpc::ResourceQuota rq;
    rq.SetMaxThreads(20);

    builder.AddListeningPort(address, grpc::InsecureServerCredentials());
    builder.SetResourceQuota(rq);
    builder.RegisterService(&service);

    g_server = builder.BuildAndStart();

    if (!g_server) {
        g_running.store(0);
        return;
    }

    g_running.store(1);
    g_server->Wait();
    g_running.store(0);
}


extern "C" {

int peer_server_start(const char* address, on_grpc_callback callback) {
    if (!address) 
        return -1;
    
    if (g_running.load()) 
        return -1;

    g_callback = callback;

    try {
        g_thread = std::thread(server_thread_func,
                               std::string(address));

        int waited_ms = 0;
        while (!g_running.load() && waited_ms < 3000) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            waited_ms += 10;
        }

        return g_running.load() ? 0 : -1;

    } catch (...) {
        return -1;
    }
}

void peer_server_stop(void) {
    if (g_server) {
        g_server->Shutdown();
    }

    if (g_thread.joinable()) {
        g_thread.join();
    }

    g_server.reset();
}

int peer_server_is_running(void) {
    return g_running.load();
}

} /* extern "C" */