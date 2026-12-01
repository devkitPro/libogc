/*-------------------------------------------------------------

default_panic.c -- Default panic screen for libogc

Copyright (C) 2025
Michael Wiedenbauer (shagkur)
Dave Murphy (WinterMute)
fincs

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any
damages arising from the use of this software.

Permission is granted to anyone to use this software for any
purpose, including commercial applications, and to alter it and
redistribute it freely, subject to the following restrictions:

1.	The origin of this software must not be misrepresented; you
must not claim that you wrote the original software. If you use
this software in a product, an acknowledgment in the product
documentation would be appreciated but is not required.

2.	Altered source versions must be plainly marked as such, and
must not be misrepresented as being the original software.

3.	This notice may not be removed or altered from any source
distribution.

-------------------------------------------------------------*/

#include <gctypes.h>
#include <tuxedo/env.h>
#include <tuxedo/thread.h>
#include <tuxedo/ppc/exception.h>
#include <ogc/system.h>
#include <ogc/pad.h>
#include <ogc/video.h>
#include <ogc/gx.h>
#include <ogc/console.h>
#include <ogc/color.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include "console_internal.h"
#include "panic_qr.h"
#include "panic_controls.h"

#define CPU_STACK_TRACE_DEPTH		10
#define PANIC_QR_QUIET_ZONE		4
#define PANIC_QR_TOTAL_MODULES		(PANIC_QR_SIZE + 2 * PANIC_QR_QUIET_ZONE)

typedef struct PPCStackFrame {
	uptr next;
	void* lr;
} PPCStackFrame;

typedef struct PanicFramebuffer {
	unsigned width, height, stride;
} PanicFramebuffer;

static void *exception_xfb = (void*)0xC1700000;			//we use a static address above ArenaHi.
static int reload_timer = -1;
static sys_panic_view panic_default_view = SYS_PANIC_VIEW_DETAILS;
static u32 panic_dar, panic_dsisr;

/* Keep the report and QR buffers off the exception stack. */
static char panic_report[536];
static u8 panic_qr[PANIC_QR_SIZE * PANIC_QR_SIZE];

extern void VIDEO_SetFramebuffer(void *);
extern void __VIClearFramebuffer(void*, u32, u32);
extern bool __VIGetPanicFramebufferSize(unsigned*, unsigned*, unsigned*);
extern void __reload(void);

static const char* const exception_name[] =
{
	[PPC_EXCPT_RESET]   = "System Reset",
	[PPC_EXCPT_MCHK]    = "Machine Check",
	[PPC_EXCPT_DSI]     = "DSI",
	[PPC_EXCPT_ISI]     = "ISI",
	[PPC_EXCPT_IRQ]     = "Interrupt",
	[PPC_EXCPT_ALIGN]   = "Alignment",
	[PPC_EXCPT_UNDEF]   = "Program",
	[PPC_EXCPT_FPU]     = "Floating Point",
	[PPC_EXCPT_DECR]    = "Decrementer",
	[PPC_EXCPT_SYSCALL] = "System Call",
	[PPC_EXCPT_TRACE]   = "Trace",
	[PPC_EXCPT_PM]      = "Performance",
	[PPC_EXCPT_BKPT]    = "IABR",
};

MK_INLINE PPCStackFrame* check_stack_address(uptr sp)
{
	if (!sp || sp == UINT32_MAX) {
		return NULL;
	}

	return (PPCStackFrame*)sp;
}

static void __libogc_print_stack(uptr pc, uptr sp)
{
	kprintf("\nSTACK DUMP:\n%p", (void*)pc);

	PPCStackFrame* p = check_stack_address(sp);
	for (unsigned i = 1; p && i < CPU_STACK_TRACE_DEPTH; p = check_stack_address(p->next), i ++) {
		if ((i%4) == 0) {
			kprintf(" -->\n");
		} else {
			kprintf(" --> ");
		}

		kprintf("%p", p->lr);
	}

	if (p) {
		kprintf(" --> ...");
	}

	kprintf("\n");
}

void __exception_setreload(int t)
{
	reload_timer = t*50;
}

void SYS_SetPanicDefaultView(sys_panic_view view)
{
	panic_default_view = view;
}

static void showPanicText(unsigned exid, PPCContext* ctx);
static unsigned showPanicQR(unsigned exid, const PPCContext* ctx, bool auto_view);

static void printPanicTextControls(bool auto_view)
{
	kprintf("\nRESET/Y: show QR code  Hold RESET/Z: reload\n");
	if (auto_view) {
		kprintf("Auto: 15s until input\n");
	}
}

static void printReloadCountdown(unsigned qr_countdown_row)
{
	if (qr_countdown_row) {
		kprintf("\x1b[%u;1H\x1b[0J", qr_countdown_row);
	} else {
		kprintf("\x1b[2K\r");
	}
	kprintf("Reloading in %d seconds", 1 + reload_timer / 50);
}

static void waitForReload(unsigned exid, PPCContext* ctx, unsigned qr_countdown_row)
{
	PAD_Init();
	PanicControls controls = {0};

	if (!qr_countdown_row) {
		printPanicTextControls(true);
	}

	for (;;) {
		udelay(20000);
		PAD_ScanPads();

		unsigned buttonsDown = PAD_ButtonsDown(0);
		bool was_auto_view = !controls.manual_input;
		PanicControlAction action = panicControlsPoll(&controls, SYS_ResetButtonDown(),
			(buttonsDown & PAD_BUTTON_Y) != 0, (buttonsDown & PAD_TRIGGER_Z) != 0);
		bool auto_view = !controls.manual_input;
		if (was_auto_view && !auto_view) {
			if (!qr_countdown_row) {
				/* The hint is one row above the text countdown. */
				kprintf("\x1b[A\x1b[2K\x1b[B");
			} else if (reload_timer <= 0) {
				kprintf("\x1b[%u;1H\x1b[0J", qr_countdown_row);
			}
		}
		if (action.show_other_view) {
			if (qr_countdown_row) {
				showPanicText(exid, ctx);
				printPanicTextControls(auto_view);
				qr_countdown_row = 0;
			} else {
				qr_countdown_row = showPanicQR(exid, ctx, auto_view);
			}
		}

		if (!reload_timer || action.reload) {
			if (!qr_countdown_row) {
				kprintf("\x1b[2K\rReload\n");
			}
			__reload();
		}

		if (buttonsDown & PAD_BUTTON_A) {
			if (!qr_countdown_row) {
				kprintf("\x1b[2K\rReset\n");
			}
			// Destroy bootstub signature
			g_envBootstub->magic[0] = 0;
			g_envBootstub->magic[1] = 0;
			__reload();
		}

		if (reload_timer > 0) {
			printReloadCountdown(qr_countdown_row);
			reload_timer--;
		}
	}
}

static void showPanicText(unsigned exid, PPCContext* ctx)
{
	const bool is_pal = VIDEO_GetCurrentTvMode() == VI_PAL;
	const unsigned console_width  = 640;
	const unsigned console_height = is_pal ? 574 : 480;
	const unsigned border_width   = 48;
	const unsigned border_height  = is_pal ? 96 : 48;

	VIDEO_SetFramebuffer(exception_xfb);
	__VIClearFramebuffer(exception_xfb, console_height*console_width*VI_DISPLAY_PIX_SZ, COLOR_MAROON);
	__console_init(exception_xfb, border_width, border_height, console_width - 2*border_width, console_height - 2*border_height, 2*console_width);
	CON_EnableGecko(1, true);

	kprintf("Exception (%s) occurred!\n", exception_name[exid]);

	for (unsigned i = 0; i < 8; i ++) {
		kprintf("GPR%02d %08X GPR%02d %08X GPR%02d %08X GPR%02d %08X\n",
			0+i, ctx->gpr[0+i], 8+i, ctx->gpr[8+i], 16+i, ctx->gpr[16+i], 24+i, ctx->gpr[24+i]);
	}

	kprintf("   PC %08X    LR %08X   MSR %08X  Thrd %08X\n", ctx->pc, ctx->lr, ctx->msr, (u32)KThreadGetSelf());
	kprintf("   CR %08X   CTR %08X   XER %08X\n", ctx->cr, ctx->ctr, ctx->xer);
	if (exid == PPC_EXCPT_DSI) {
		kprintf("  DAR %08X DSISR %08X\n", panic_dar, panic_dsisr);
	}

	__libogc_print_stack(ctx->pc, ctx->gpr[1]);

	if(exid == PPC_EXCPT_DSI) {
		u32* pAdd = (u32*)ctx->pc;
		kprintf("\nCODE DUMP:\n");
		for (unsigned i = 0; i < 12; i += 4) {
			kprintf("%p:  %08X %08X %08X %08X\n",
				&pAdd[i], pAdd[i], pAdd[i+1], pAdd[i+2], pAdd[i+3]);
		}
	}
}

static char* reportText(char* out, const char* text)
{
	while (*text) {
		*out++ = *text++;
	}
	return out;
}

static char* reportHex(char* out, u32 value)
{
	static const char hex[] = "0123456789ABCDEF";
	for (int shift = 28; shift >= 0; shift -= 4) {
		*out++ = hex[(value >> shift) & 15];
	}
	return out;
}

static char* reportField(char* out, const char* label, u32 value)
{
	return reportHex(reportText(out, label), value);
}

static void formatPanicReport(unsigned exid, const PPCContext* ctx)
{
	char* out = panic_report;
	out = reportField(out, "LIBOGC 1 EX ", exid);
	out = reportField(out, " PC ", ctx->pc);
	out = reportField(out, " LR ", ctx->lr);
	out = reportField(out, " MSR ", ctx->msr);
	out = reportField(out, " CR ", ctx->cr);
	out = reportField(out, " CTR ", ctx->ctr);
	out = reportField(out, " XER ", ctx->xer);
	out = reportField(out, " THREAD ", (u32)KThreadGetSelf());
	if (exid == PPC_EXCPT_DSI) {
		out = reportField(out, " DAR ", panic_dar);
		out = reportField(out, " DSISR ", panic_dsisr);
	}
	out = reportText(out, " GPR");
	for (unsigned i = 0; i < 32; i++) {
		out = reportField(out, " ", ctx->gpr[i]);
	}
	out = reportText(out, " STACK");
	PPCStackFrame* frame = check_stack_address(ctx->gpr[1]);
	for (unsigned i = 1; frame && i < CPU_STACK_TRACE_DEPTH; i++) {
		out = reportField(out, " ", (u32)frame->lr);
		frame = check_stack_address(frame->next);
	}
	*out = 0;
}

static void drawPanicQR(const PanicFramebuffer* fb, unsigned top, unsigned scale)
{
	const unsigned side = PANIC_QR_TOTAL_MODULES * scale;
	const unsigned x0 = ((fb->width - side) / 2) & ~1u;
	const unsigned y0 = top + (fb->height - top - side) / 2;
	u32* xfb = (u32*)exception_xfb;
	/* The XFB stores pairs of pixels, so modules use an even pixel size. */
	for (unsigned y = 0; y < side; y++) {
		int my = (int)(y / scale) - PANIC_QR_QUIET_ZONE;
		u32* row = xfb + (y0 + y) * (fb->stride / sizeof(*xfb)) + x0 / 2;
		for (unsigned x = 0; x < side; x += 2) {
			int mx = (int)(x / scale) - PANIC_QR_QUIET_ZONE;
			bool dark = mx >= 0 && my >= 0 && mx < PANIC_QR_SIZE && my < PANIC_QR_SIZE
				&& panic_qr[my * PANIC_QR_SIZE + mx];
			row[x / 2] = dark ? COLOR_BLACK : COLOR_WHITE;
		}
	}
}

static unsigned panicTextRows(unsigned length, unsigned columns)
{
	return (length + columns - 1) / columns;
}

/* Returns the countdown row, or zero when the QR view is unavailable. */
static unsigned showPanicQR(unsigned exid, const PPCContext* ctx, bool auto_view)
{
	static const char details_hint[] = "RESET/Y: show details";
	static const char reload_hint[] = "Hold RESET/Z: reload";
	PanicFramebuffer fb;
	if (!__VIGetPanicFramebufferSize(&fb.width, &fb.height, &fb.stride)) {
		return 0;
	}

	const unsigned border_x = fb.width >= 480 ? 48 : 16;
	const unsigned border_y = fb.height >= 400 ? 48 : 16;
	const unsigned console_width = fb.width - 2 * border_x;
	const unsigned columns = console_width / FONT_XSIZE;
	const unsigned hint_rows = panicTextRows(sizeof(details_hint) - 1, columns)
		+ panicTextRows(sizeof(reload_hint) - 1, columns);
	const unsigned countdown_row = hint_rows + 1;
	const unsigned status_rows = panicTextRows(sizeof("Reloading in 0000000000 seconds") - 1, columns);
	const unsigned header_height = (hint_rows + status_rows) * FONT_YSIZE;
	const unsigned qr_top = border_y + header_height + FONT_YSIZE / 2;
	if (fb.width < PANIC_QR_TOTAL_MODULES * 2 || fb.height < qr_top + PANIC_QR_TOTAL_MODULES * 2) {
		return 0;
	}

	formatPanicReport(exid, ctx);
	if (!__panic_qr_encode(panic_report, panic_qr)) {
		return 0;
	}

	VIDEO_SetFramebuffer(exception_xfb);
	__VIClearFramebuffer(exception_xfb, (fb.height * fb.stride + 255) & ~255u, COLOR_MAROON);
	__console_init(exception_xfb, border_x, border_y, console_width, header_height, fb.stride);
	kprintf("%s\n%s\n", details_hint, reload_hint);
	if (reload_timer > 0) {
		printReloadCountdown(countdown_row);
	} else if (auto_view) {
		kprintf("Auto: 15s until input");
	}
	const unsigned available_height = fb.height - qr_top;
	const unsigned scale = fb.width >= PANIC_QR_TOTAL_MODULES * 4
		&& available_height >= PANIC_QR_TOTAL_MODULES * 4 ? 4 : 2;
	drawPanicQR(&fb, qr_top, scale);
	return countdown_row;
}

void __libogc_panic(unsigned exid, PPCContext* ctx)
{
	if (exid == PPC_EXCPT_DSI) {
		panic_dar = mfspr(DAR);
		panic_dsisr = mfspr(DSISR);
	}
	GX_AbortFrame();
	showPanicText(exid, ctx);
	unsigned qr_countdown_row = 0;
	if (panic_default_view == SYS_PANIC_VIEW_QR) {
		qr_countdown_row = showPanicQR(exid, ctx, true);
	}
	waitForReload(exid, ctx, qr_countdown_row);
}
