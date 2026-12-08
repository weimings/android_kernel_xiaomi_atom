/* SPDX-License-Identifier: GPL-2.0 */
/* Minimal PPM API stub for the cpuhvfs bring-up port. */
#ifndef _MTK_PPM_API_H
#define _MTK_PPM_API_H

#include <linux/types.h>
#include <linux/cpufreq.h>

#define PPM_CLIENT_DVFS	0

struct ppm_client_cpu_limit {
	u32 cluster_id;
	u32 cpu_id;
	u32 min_cpufreq_idx;
	u32 max_cpufreq_idx;
	u32 has_advise_freq;
	u32 advise_cpufreq_idx;
};

struct ppm_client_req {
	u32 cluster_num;
	struct ppm_client_cpu_limit cpu_limit[8];
};

void mt_ppm_set_dvfs_table(u32 cpu_id, struct cpufreq_frequency_table *freq_tbl,
			   u32 nr, u32 lv);
void mt_ppm_register_client(int client, void (*cb)(struct ppm_client_req));

#endif
