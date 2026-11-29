// Host stub of lwip/ip4_addr.h. The default fake of ip4addr_aton parses the dotted address.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ip4_addr {
    uint32_t addr;
} ip4_addr_t;

int ip4addr_aton(const char* cp, ip4_addr_t* addr);

#ifdef __cplusplus
}
#endif
