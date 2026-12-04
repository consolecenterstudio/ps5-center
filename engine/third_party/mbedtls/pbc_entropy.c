/* Hasard de mbedTLS (PS5 Backup Center) : arc4random_buf du système, comme libsmb2 (HAVE_ARC4RANDOM_BUF). */
#include <stddef.h>
#include <stdlib.h>
#include "mbedtls/entropy.h"

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
    (void)data;
    arc4random_buf(output, len);
    *olen = len;
    return 0;
}
