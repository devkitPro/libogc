/* Internal, fixed-size QR encoder for panic reports. */
#ifndef LIBOGC_PANIC_QR_H
#define LIBOGC_PANIC_QR_H

#include <stdbool.h>
#include <stdint.h>

#define PANIC_QR_SIZE 65

/* Encodes QR alphanumeric text, version 12-L. The output contains one byte
 * per module, in row-major order. No allocation is performed. */
bool __panic_qr_encode(const char *text, uint8_t modules[PANIC_QR_SIZE * PANIC_QR_SIZE]);

#endif
