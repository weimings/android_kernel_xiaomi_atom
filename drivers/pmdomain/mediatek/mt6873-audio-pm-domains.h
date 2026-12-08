/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __SOC_MEDIATEK_MT6873_AUDIO_PM_DOMAINS_H
#define __SOC_MEDIATEK_MT6873_AUDIO_PM_DOMAINS_H

#include "mtk-pm-domains.h"

/*
 * MT6873 AUDIO (SCP_SYS_AUDIO) MTCMOS domain.
 *
 * Register layout is identical to MT8192: AUDIO_PWR_CON at SPM+0x354, status
 * bit 21 of PWR_STATUS/PWR_STATUS_2ND, SRAM power-down request in bit 8 with
 * its acknowledge in bit 12.  Downstream keeps the domain in
 * drivers/clk/mediatek/clk-mt6873-pg.c as a clock gate; here it is a regular
 * scpsys domain so the AFE device can own it through runtime PM.
 *
 * No bus protection is programmed: the audio block is never powered off by
 * this kernel (the AFE keeps a runtime PM reference), so the protection
 * sequence used before a power-down is not needed yet.  Add the INFRA
 * TOP_AXI_PROT_EN_2 audio bits before enabling power-down.
 */
static const struct scpsys_domain_data mt6873_audio_domains[] = {
	[0] = {
		.name = "audio",
		.sta_mask = BIT(21),
		.ctl_offs = 0x0354,
		.pwr_sta_offs = 0x016c,
		.pwr_sta2nd_offs = 0x0170,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
		.caps = MTK_SCPD_KEEP_DEFAULT_OFF,
	},
};

static const struct scpsys_soc_data mt6873_audio_scpsys_data = {
	.domains_data = mt6873_audio_domains,
	.num_domains = ARRAY_SIZE(mt6873_audio_domains),
};

#endif
