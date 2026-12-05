#ifndef __LWP_WKSPACE_H__
#define __LWP_WKSPACE_H__

#include <gctypes.h>
#include <ogc/lwp_heap.h>

#ifdef __cplusplus
extern "C" {
#endif

extern heap_cntrl __wkspace_heap;

void __lwp_wkspace_init(void);

#ifdef __cplusplus
	}
#endif

#endif
