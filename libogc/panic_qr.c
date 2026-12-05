/* SPDX-License-Identifier: Zlib
 * Panic-screen adapter for Project Nayuki's QR Code generator. */
#include "panic_qr.h"

/* Match the private symbols built by panic_qr_encoder.c. */
#define qrcodegen_encodeText __libogc_qr_encodeText
#define qrcodegen_getModule __libogc_qr_getModule
#include "../external/qrcodegen/qrcodegen.h"

#define PANIC_QR_VERSION 12

/* Exception handling must not depend on the heap or a large stack frame. */
static uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(PANIC_QR_VERSION)];
static uint8_t encoded[qrcodegen_BUFFER_LEN_FOR_VERSION(PANIC_QR_VERSION)];

bool __panic_qr_encode(const char *text, uint8_t modules[PANIC_QR_SIZE * PANIC_QR_SIZE])
{
	if (!qrcodegen_encodeText(text, temp, encoded, qrcodegen_Ecc_LOW,
		PANIC_QR_VERSION, PANIC_QR_VERSION, qrcodegen_Mask_AUTO, true)) {
		return false;
	}

	for (int y = 0; y < PANIC_QR_SIZE; y++) {
		for (int x = 0; x < PANIC_QR_SIZE; x++) {
			modules[y * PANIC_QR_SIZE + x] = qrcodegen_getModule(encoded, x, y);
		}
	}
	return true;
}
