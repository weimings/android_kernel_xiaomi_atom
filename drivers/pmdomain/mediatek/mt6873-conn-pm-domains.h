/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __SOC_MEDIATEK_MT6873_CONN_PM_DOMAINS_H
#define __SOC_MEDIATEK_MT6873_CONN_PM_DOMAINS_H

#include "mtk-pm-domains.h"

static enum scpsys_bus_prot_block mt6873_conn_bus_prot[] = {
	BUS_PROT_BLOCK_INFRA,
};

static const struct scpsys_domain_data mt6873_conn_domains[] = {
	[0] = {
		.name = "conn", .sta_mask = BIT(1), .ctl_offs = 0x304,
		.pwr_sta_offs = 0x16c, .pwr_sta2nd_offs = 0x170,
		.bp_cfg = {
			BUS_PROT_WR_IGN(INFRA, BIT(13) | BIT(18), 0x2a0, 0x2a4, 0x228),
			BUS_PROT_WR_IGN(INFRA, BIT(14), 0x2a0, 0x2a4, 0x228),
			BUS_PROT_WR_IGN(INFRA, BIT(10), 0x2a8, 0x2ac, 0x258),
		},
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF | MTK_SCPD_MT6873_CONN,
	},
};

static const struct scpsys_soc_data mt6873_conn_scpsys_data = {
	.domains_data = mt6873_conn_domains,
	.num_domains = ARRAY_SIZE(mt6873_conn_domains),
	.bus_prot_blocks = mt6873_conn_bus_prot,
	.num_bus_prot_blocks = ARRAY_SIZE(mt6873_conn_bus_prot),
};
#endif
