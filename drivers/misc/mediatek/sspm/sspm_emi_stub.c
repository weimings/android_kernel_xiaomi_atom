// SPDX-License-Identifier: GPL-2.0
/*
 * Local stand-in for the vendor sspm_emi_mpu.c.  The vendor late_initcall
 * programs the EMI MPU region protecting SSPM SRAM through the MediaTek
 * emimpu framework, which is not ported yet.  Keep the bookkeeping the
 * rest of the SSPM code expects and skip the protection for now.
 */
#include <linux/types.h>
#include "sspm_reservedmem.h"

static phys_addr_t sspm_start;
static phys_addr_t sspm_end;

void sspm_set_emi_mpu(phys_addr_t base, phys_addr_t size)
{
	sspm_start = base;
	sspm_end = base + size - 1;
}
