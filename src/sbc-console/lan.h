#pragma once
#include <cstdint>

struct LanRange {
    uint32_t first;
    uint32_t last;
    bool limited;
};

inline LanRange nearbyAddresses(uint32_t ip,uint32_t mask) {
    if (!ip || !mask) return {1,0,false};
    uint32_t network=ip&mask, broadcast=network|~mask;
    if (broadcast-network<2) return {1,0,false};
    uint32_t localBlock=ip&0xffffff00u;
    bool limited=(~mask)>255u;
    return {limited?localBlock+(localBlock==network):network+1,
            limited?(localBlock|255u)-((localBlock|255u)==broadcast):broadcast-1,
            limited};
}

void openLanDiscovery();
