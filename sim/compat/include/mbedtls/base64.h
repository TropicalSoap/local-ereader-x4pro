#pragma once

#include <stddef.h>

#ifndef MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL
#define MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL -0x002A
#endif
#ifndef MBEDTLS_ERR_BASE64_INVALID_CHARACTER
#define MBEDTLS_ERR_BASE64_INVALID_CHARACTER -0x002C
#endif

int mbedtls_base64_decode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen);
int mbedtls_base64_encode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen);
