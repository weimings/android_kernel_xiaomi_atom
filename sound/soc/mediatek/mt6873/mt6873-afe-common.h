/* SPDX-License-Identifier: GPL-2.0 */
/*
 * mt6873-afe-common.h  --  Mediatek 6873 audio driver definitions
 *
 * Copyright (c) 2018 MediaTek Inc.
 * Author: KaiChieh Chuang <kaichieh.chuang@mediatek.com>
 */

#ifndef _MT_6873_AFE_COMMON_H_
#define _MT_6873_AFE_COMMON_H_

#include <sound/soc.h>
#include <linux/list.h>
#include <linux/regmap.h>
#include "../common/mtk-base-afe.h"

enum {
	MT6873_MEMIF_DL1,
	MT6873_MEMIF_DL2,
	MT6873_MEMIF_DL3,
	MT6873_MEMIF_VUL12,
	MT6873_MEMIF_VUL2,
	MT6873_MEMIF_AWB,
	MT6873_MEMIF_AWB2,
	MT6873_MEMIF_MOD_DAI,
	MT6873_MEMIF_HDMI,
	MT6873_MEMIF_NUM,
	MT6873_DAI_ADDA = MT6873_MEMIF_NUM,
	MT6873_DAI_PCM_1,
	MT6873_DAI_PCM_2,
	MT6873_DAI_I2S_0,
	MT6873_DAI_I2S_1,
	MT6873_DAI_I2S_2,
	MT6873_DAI_I2S_3,
	MT6873_DAI_I2S_5,
	MT6873_DAI_TDM,
	MT6873_DAI_HOSTLESS_LPBK,
	MT6873_DAI_HOSTLESS_SPEECH,
	MT6873_DAI_NUM,
};

enum {
	MT6873_IRQ_0,
	MT6873_IRQ_1,
	MT6873_IRQ_2,
	MT6873_IRQ_3,
	MT6873_IRQ_4,
	MT6873_IRQ_5,
	MT6873_IRQ_6,
	MT6873_IRQ_7,
	MT6873_IRQ_8,
	MT6873_IRQ_9,
	MT6873_IRQ_10,
	MT6873_IRQ_11,
	MT6873_IRQ_12,
	MT6873_IRQ_13,
	MT6873_IRQ_14,
	MT6873_IRQ_15,
	MT6873_IRQ_16,
	MT6873_IRQ_17,
	MT6873_IRQ_18,
	MT6873_IRQ_19,
	MT6873_IRQ_20,
	MT6873_IRQ_21,
	MT6873_IRQ_22,
	MT6873_IRQ_23,
	MT6873_IRQ_24,
	MT6873_IRQ_25,
	MT6873_IRQ_26,
	MT6873_IRQ_31,
	MT6873_IRQ_NUM,
};

enum {
	MT6873_MTKAIF_PROTOCOL_1 = 0,
	MT6873_MTKAIF_PROTOCOL_2,
	MT6873_MTKAIF_PROTOCOL_2_CLK_P2,
};

/* MCLK */
enum {
	MT6873_I2S0_MCK = 0,
	MT6873_I2S1_MCK,
	MT6873_I2S2_MCK,
	MT6873_I2S3_MCK,
	MT6873_I2S4_MCK,
	MT6873_I2S4_BCK,
	MT6873_I2S5_MCK,
	MT6873_MCK_NUM,
};

struct clk;

struct mt6873_afe_private {
	struct clk **clk;

	int pm_runtime_bypass_reg_ctl;

	/* dai */
	void *dai_priv[MT6873_DAI_NUM];

	/* adda */
	int mtkaif_protocol;
	int mtkaif_calibration_ok;
	int mtkaif_chosen_phase[4];
	int mtkaif_phase_cycle[4];
	int mtkaif_calibration_num_phase;
	int mtkaif_dmic;

	/* mck */
	int mck_rate[MT6873_MCK_NUM];
};

unsigned int mt6873_general_rate_transform(struct device *dev,
					   unsigned int rate);
unsigned int mt6873_rate_transform(struct device *dev,
				   unsigned int rate, int aud_blk);

int mt6873_dai_i2s_set_share(struct mtk_base_afe *afe, const char *main_i2s_name,
			     const char *secondary_i2s_name);

/* dai register */
int mt6873_dai_adda_register(struct mtk_base_afe *afe);
int mt6873_dai_pcm_register(struct mtk_base_afe *afe);
int mt6873_dai_i2s_register(struct mtk_base_afe *afe);
int mt6873_dai_tdm_register(struct mtk_base_afe *afe);
int mt6873_dai_hostless_register(struct mtk_base_afe *afe);
#endif
