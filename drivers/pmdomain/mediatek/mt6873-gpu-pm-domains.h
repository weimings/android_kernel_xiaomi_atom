/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __SOC_MEDIATEK_MT6873_GPU_PM_DOMAINS_H
#define __SOC_MEDIATEK_MT6873_GPU_PM_DOMAINS_H

#include "mtk-pm-domains.h"

/* MT6873 MFG register offsets, status bits and protection masks match MT8192. */
static enum scpsys_bus_prot_block mt6873_gpu_bus_prot[] = {
	BUS_PROT_BLOCK_INFRA,
};

#define MT6873_MFG_DOMAIN(_n) \
	[_n] = { \
		.name = "mfg" #_n, .sta_mask = BIT((_n) + 2), \
		.ctl_offs = 0x308 + 4 * (_n), \
		.pwr_sta_offs = 0x16c, .pwr_sta2nd_offs = 0x170, \
		.sram_pdn_bits = BIT(8), .sram_pdn_ack_bits = BIT(12), \
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF | MTK_SCPD_MT6873_MFG, \
	}

static const struct scpsys_domain_data mt6873_gpu_domains[] = {
	[0] = {
		.name = "mfg0", .sta_mask = BIT(2), .ctl_offs = 0x308,
		.pwr_sta_offs = 0x16c, .pwr_sta2nd_offs = 0x170,
		.sram_pdn_bits = BIT(8), .sram_pdn_ack_bits = BIT(12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF | MTK_SCPD_DOMAIN_SUPPLY |
			MTK_SCPD_MT6873_MFG | MTK_SCPD_MT6873_MFG_ROOT,
	},
	[1] = {
		.name = "mfg1", .sta_mask = BIT(3), .ctl_offs = 0x30c,
		.pwr_sta_offs = 0x16c, .pwr_sta2nd_offs = 0x170,
		.sram_pdn_bits = BIT(8), .sram_pdn_ack_bits = BIT(12),
		.bp_cfg = {
			BUS_PROT_WR_IGN(INFRA, MT8192_TOP_AXI_PROT_EN_1_MFG1,
				MT8192_TOP_AXI_PROT_EN_1_SET, MT8192_TOP_AXI_PROT_EN_1_CLR,
				MT8192_TOP_AXI_PROT_EN_1_STA1),
			BUS_PROT_WR_IGN(INFRA, MT8192_TOP_AXI_PROT_EN_2_MFG1,
				MT8192_TOP_AXI_PROT_EN_2_SET, MT8192_TOP_AXI_PROT_EN_2_CLR,
				MT8192_TOP_AXI_PROT_EN_2_STA1),
			BUS_PROT_WR_IGN(INFRA, MT8192_TOP_AXI_PROT_EN_MFG1,
				MT8192_TOP_AXI_PROT_EN_SET, MT8192_TOP_AXI_PROT_EN_CLR,
				MT8192_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR_IGN(INFRA, MT8192_TOP_AXI_PROT_EN_2_MFG1_2ND,
				MT8192_TOP_AXI_PROT_EN_2_SET, MT8192_TOP_AXI_PROT_EN_2_CLR,
				MT8192_TOP_AXI_PROT_EN_2_STA1),
		},
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF |
			MTK_SCPD_MT6873_MFG_WAY | MTK_SCPD_MT6873_MFG,
	},
	MT6873_MFG_DOMAIN(2),
	MT6873_MFG_DOMAIN(3),
	MT6873_MFG_DOMAIN(4),
	MT6873_MFG_DOMAIN(5),
	MT6873_MFG_DOMAIN(6),
};
#undef MT6873_MFG_DOMAIN

static const struct scpsys_soc_data mt6873_gpu_scpsys_data = {
	.domains_data = mt6873_gpu_domains,
	.num_domains = ARRAY_SIZE(mt6873_gpu_domains),
	.bus_prot_blocks = mt6873_gpu_bus_prot,
	.num_bus_prot_blocks = ARRAY_SIZE(mt6873_gpu_bus_prot),
};
#endif
