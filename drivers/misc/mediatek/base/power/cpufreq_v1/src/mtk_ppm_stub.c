// SPDX-License-Identifier: GPL-2.0
/* No-op PPM hooks: the PPM framework is not ported yet. */
#include "mtk_ppm_api.h"

void mt_ppm_set_dvfs_table(u32 cpu_id, struct cpufreq_frequency_table *freq_tbl,
			   u32 nr, u32 lv)
{
}

void mt_ppm_register_client(int client, void (*cb)(struct ppm_client_req))
{
}

unsigned int get_devinfo_with_index(unsigned int index)
{
	return 0;
}

void aee_kernel_exception_api_func(const char *file, const int line,
				   const int db_opt, const char *module,
				   const char *msg, ...)
{
}
