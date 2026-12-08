/* SPDX-License-Identifier: GPL-2.0 */
/* Minimal devinfo stub for the cpuhvfs bring-up port. */
#ifndef _MTK_DEVINFO_H
#define _MTK_DEVINFO_H

#include <linux/types.h>

struct mtk_devinfo_ops {
	int dummy;
};

unsigned int get_devinfo_with_index(unsigned int index);

#endif
