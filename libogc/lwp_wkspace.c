/*

  Contains code inspired by and derived from code written for the RTEMS project.
  See LICENSE for more information.

*/

#include <stdlib.h>
#include <system.h>
#include <string.h>
#include <asm.h>
#include <processor.h>
#include "system.h"
#include "lwp_wkspace.h"

#define KERNEL_HEAP				(64*1024)

heap_cntrl __wkspace_heap;
static heap_iblock __wkspace_iblock;
static u32 __wkspace_heap_size = 0;
alignas(32) static u8 __wkspace_buffer[KERNEL_HEAP];

u32 __lwp_wkspace_heapsize(void)
{
	return __wkspace_heap_size;
}

u32 __lwp_wkspace_heapfree(void)
{
	__lwp_heap_getinfo(&__wkspace_heap,&__wkspace_iblock);
	return __wkspace_iblock.free_size;
}

u32 __lwp_wkspace_heapused(void)
{
	__lwp_heap_getinfo(&__wkspace_heap,&__wkspace_iblock);
	return __wkspace_iblock.used_size;
}

void __lwp_wkspace_init(void)
{
	__wkspace_heap_size += __lwp_heap_init(&__wkspace_heap,__wkspace_buffer,sizeof(__wkspace_buffer),PPC_ALIGNMENT);
}
