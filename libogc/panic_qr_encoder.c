/* Build the unmodified vendor source with libogc-private symbol names. */
/* Keep the private vendored encoder from colliding with an application's copy. */
#define qrcodegen_encodeText __libogc_qr_encodeText
#define qrcodegen_encodeBinary __libogc_qr_encodeBinary
#define qrcodegen_encodeSegments __libogc_qr_encodeSegments
#define qrcodegen_encodeSegmentsAdvanced __libogc_qr_encodeSegmentsAdvanced
#define qrcodegen_getSize __libogc_qr_getSize
#define qrcodegen_getModule __libogc_qr_getModule
#define qrcodegen_isNumeric __libogc_qr_isNumeric
#define qrcodegen_isAlphanumeric __libogc_qr_isAlphanumeric
#define qrcodegen_calcSegmentBufferSize __libogc_qr_calcSegmentBufferSize
#define qrcodegen_makeBytes __libogc_qr_makeBytes
#define qrcodegen_makeNumeric __libogc_qr_makeNumeric
#define qrcodegen_makeAlphanumeric __libogc_qr_makeAlphanumeric
#define qrcodegen_makeEci __libogc_qr_makeEci
#include "../external/qrcodegen/qrcodegen.c"
