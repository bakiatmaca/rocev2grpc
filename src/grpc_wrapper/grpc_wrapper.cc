#include "grpc_wrapper.h"
#include <grpcpp/grpcpp.h>
#include "peer_info.grpc.pb.h"
#include <cstring>
#include <memory>
#include <string>

static on_grpc_callback g_callback = nullptr;

class PeerClient {
public:
    
    explicit PeerClient(const std::string& addr, on_grpc_callback callback)
        : stub_(peer::PeerService::NewStub(
              grpc::CreateChannel(addr,
                  grpc::InsecureChannelCredentials()))) {
                    
         g_callback = callback;
    }

    bool ExchangePeerInfo(peer::PeerInfo& s_in, struct peer_info* out) {
        peer::PeerInfo     reply;
        grpc::ClientContext ctx;
        
        grpc::Status status = stub_->ExchangePeerInfo(&ctx, s_in, &reply);

        if (!status.ok()) {
            return false;
        }

        //out convert
        out->lid = reply.lid();
        out->qpn = reply.qpn();
        out->psn = reply.psn();
        out->bufsize = reply.bufsize();

        memcpy(out->gid, reply.gid().c_str(), 32);
        out->gid[32] = '\0';   /* null terminator guarantee */

        return true;
    }

    bool ExchangeState(peer::StateRequest in, peer::StateResponse* out) {
        grpc::ClientContext ctx;
        
        grpc::Status status = stub_->ExchangeState(&ctx, in, out);

        if (!status.ok()) {
            return false;
        }

        return true;
    }

    bool Trigger(peer::TriggerRequest in, peer::TriggerResponse* out) {
        grpc::ClientContext ctx;
        
        grpc::Status status = stub_->Trigger(&ctx, in, out);

        if (!status.ok()) {
            return false;
        }

        return true;
    }    

private:
    std::unique_ptr<peer::PeerService::Stub> stub_;
};

extern "C" {

PeerClientHandle peer_client_create(const char* server_address, on_grpc_callback callback) {
    try {
        return new PeerClient(std::string(server_address), callback);
    } catch (...) {
        return nullptr;
    }
}

void peer_client_destroy(PeerClientHandle handle) {
    delete static_cast<PeerClient*>(handle);
}

int exchange_peer_info(PeerClientHandle  handle,
                            int lid, int qpn, int psn, int64_t bufsize, char *gid                            )
{
    if (!handle) return -1;

    peer::PeerInfo s_in;
    s_in.set_lid(lid);
    s_in.set_qpn(qpn);
    s_in.set_psn(psn);
    s_in.set_bufsize(bufsize);
    s_in.set_gid(gid);

    try {
        auto* client = static_cast<PeerClient*>(handle);
        
        struct peer_info out;
        int ret = client->ExchangePeerInfo(s_in, &out) ? 0 : -1;

        if (!ret) {
            struct peer_info o_info;

            o_info.lid = out.lid;
            o_info.qpn = out.qpn;
            o_info.psn = out.psn;
            o_info.bufsize = out.bufsize;

            strncpy(o_info.gid, out.gid, 32);
            o_info.gid[32] = '\0';

            if (g_callback)
                g_callback(CB_FUNC_EXCHANGE_PEER_INFO_RES, &o_info, 0);
        }
     
        return ret;
    } catch (...) {
        return -1;
    }
}

int exchange_state(PeerClientHandle handle, int state) {
     if (!handle) return -1;

    try {
        
        peer::StateResponse response;
        peer::StateRequest request;
        request.set_param(state);

        auto* client = static_cast<PeerClient*>(handle);

        int ret = client->ExchangeState(request, &response) ? 0 : -1;

        if (!ret) {
            if (g_callback)
                g_callback(CB_FUNC_EXCHANGE_PEER_STATE_RES, (void *)(intptr_t)response.state(), 0);
        }
     
        return ret;
    } catch (...) {
        return -1;
    }    
}

int trigger(PeerClientHandle handle, int action, int arg) {
     if (!handle) return -1;

    try {
        
        peer::TriggerResponse response;
        peer::TriggerRequest request;
        request.set_action(action);
        request.set_arg(arg);

        auto* client = static_cast<PeerClient*>(handle);

        int ret = client->Trigger(request, &response) ? 0 : -1;

        if (!ret) {
            if (g_callback)
                g_callback(CB_FUNC_TRIGGER_RES, (void *)(intptr_t)response.state(), 0);
        }
     
        return ret;
    } catch (...) {
        return -1;
    }    

    return 0;
}

} /* extern "C" */