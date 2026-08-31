
#pragma once

#include <cstdint>

namespace ipcbench {

struct Message {
    uint64_t seq;
    uint64_t tsc_at_send;
    uint64_t payload[6];  // pads Message to 64 bytes = one cache line
};

static_assert(sizeof(Message) == 64, "Message must be exactly one cache line");

}  // namespace ipcbench
