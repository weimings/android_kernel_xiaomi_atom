// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6873 sound card: MT6359 PMIC codec (headset) and CS35L41 speaker amp.
 *
 * MediaTek AFE cards are always built out of two link classes:
 *
 *   FE  (dynamic DPCM front end)  cpu = "DL1"/"UL1" (memif DAIs), codec = dummy
 *   BE  (no_pcm backend)          cpu = "ADDA"/"I2S3", codec = real device
 *
 * The memif DAIs are the only ones carrying mtk_afe_fe_ops, which installs the
 * AFE snd_pcm_hardware through snd_soc_set_runtime_hwparams().  Putting a
 * backend DAI (ADDA) on a PCM-capable link leaves runtime->hw zeroed and every
 * snd_pcm_open() then fails with -EINVAL.
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <sound/soc.h>
#include <sound/pcm_params.h>

#include "../../codecs/cs35l41.h"

SND_SOC_DAILINK_DEFS(fe_dl1,
	DAILINK_COMP_ARRAY(COMP_CPU("DL1")),
	DAILINK_COMP_ARRAY(COMP_DUMMY()),
	DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(fe_ul1,
	DAILINK_COMP_ARRAY(COMP_CPU("UL1")),
	DAILINK_COMP_ARRAY(COMP_DUMMY()),
	DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(be_adda,
	DAILINK_COMP_ARRAY(COMP_CPU("ADDA")),
	DAILINK_COMP_ARRAY(COMP_CODEC("mt6359-sound", "mt6359-snd-codec-aif1")),
	DAILINK_COMP_ARRAY(COMP_EMPTY()));

SND_SOC_DAILINK_DEFS(be_speaker,
	DAILINK_COMP_ARRAY(COMP_CPU("I2S3")),
	DAILINK_COMP_ARRAY(COMP_CODEC(NULL, "cs35l41-pcm")),
	DAILINK_COMP_ARRAY(COMP_EMPTY()));

/* The speaker bus uses two 16-bit slots at 48 kHz. */
static int mt6873_speaker_fixup(struct snd_soc_pcm_runtime *rtd,
			      struct snd_pcm_hw_params *params)
{
	struct snd_interval *rate = hw_param_interval(params, SNDRV_PCM_HW_PARAM_RATE);
	struct snd_interval *channels = hw_param_interval(params, SNDRV_PCM_HW_PARAM_CHANNELS);
	struct snd_mask *format = hw_param_mask(params, SNDRV_PCM_HW_PARAM_FORMAT);

	rate->min = rate->max = 48000;
	channels->min = channels->max = 2;
	snd_mask_none(format);
	snd_mask_set_format(format, SNDRV_PCM_FORMAT_S16_LE);
	return 0;
}

static int mt6873_speaker_hw_params(struct snd_pcm_substream *substream,
				   struct snd_pcm_hw_params *params)
{
	struct snd_soc_pcm_runtime *rtd = snd_soc_substream_to_rtd(substream);
	struct snd_soc_dai *codec = snd_soc_rtd_to_codec(rtd, 0);
	unsigned int bclk = params_rate(params) * 32;
	unsigned int slot = 0;
	int ret;

	ret = snd_soc_component_set_sysclk(codec->component, CS35L41_CLKID_SCLK,
					 0, bclk, SND_SOC_CLOCK_IN);
	if (ret)
		return ret;
	ret = snd_soc_dai_set_sysclk(codec, CS35L41_CLKID_SCLK,
				     bclk, SND_SOC_CLOCK_IN);
	if (ret)
		return ret;
	ret = snd_soc_dai_set_channel_map(codec, 0, NULL, 1, &slot);
	if (ret)
		return ret;
	return snd_soc_dai_set_sysclk(snd_soc_rtd_to_cpu(rtd, 0), 0,
				      params_rate(params) * 128, SND_SOC_CLOCK_OUT);
}

static const struct snd_soc_ops mt6873_speaker_ops = {
	.hw_params = mt6873_speaker_hw_params,
};

/* Filled at probe from the "mediatek,platform" phandle (the AFE node). */
static struct snd_soc_dai_link_component mt6873_platform_comp;

static const struct snd_soc_dapm_widget mt6873_widgets[] = {
	SND_SOC_DAPM_HP("Headphone", NULL),
	SND_SOC_DAPM_SPK("Speaker", NULL),
};

static const struct snd_soc_dapm_route mt6873_routes[] = {
	{ "Headphone", NULL, "Headphone L" },
	{ "Headphone", NULL, "Headphone R" },
	{ "Speaker", NULL, "SPK" },
};

static struct snd_soc_dai_link mt6873_dai_links[] = {
	/* FE */
	{
		.name = "MT6873_DL1",
		.stream_name = "Multi Media1",
		.trigger = { SND_SOC_DPCM_TRIGGER_PRE,
			     SND_SOC_DPCM_TRIGGER_PRE },
		.dynamic = 1,
		.playback_only = 1,
		SND_SOC_DAILINK_REG(fe_dl1),
	},
	{
		.name = "MT6873_UL1",
		.stream_name = "Multi Media1 Capture",
		.trigger = { SND_SOC_DPCM_TRIGGER_PRE,
			     SND_SOC_DPCM_TRIGGER_PRE },
		.dynamic = 1,
		.capture_only = 1,
		SND_SOC_DAILINK_REG(fe_ul1),
	},
	/* BE */
	{
		.name = "Primary Codec",
		.no_pcm = 1,
		.ignore_suspend = 1,
		SND_SOC_DAILINK_REG(be_adda),
	},
	{
		.name = "Speaker Codec",
		.no_pcm = 1,
		.playback_only = 1,
		.dai_fmt = SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF |
			   SND_SOC_DAIFMT_CBC_CFC,
		.be_hw_params_fixup = mt6873_speaker_fixup,
		.ops = &mt6873_speaker_ops,
		SND_SOC_DAILINK_REG(be_speaker),
	},
};

static const struct snd_soc_card mt6873_card = {
	.name = "mt6873-mt6359",
	.owner = THIS_MODULE,
	.dai_link = mt6873_dai_links,
	.num_links = ARRAY_SIZE(mt6873_dai_links),
	.dapm_widgets = mt6873_widgets,
	.num_dapm_widgets = ARRAY_SIZE(mt6873_widgets),
	.dapm_routes = mt6873_routes,
	.num_dapm_routes = ARRAY_SIZE(mt6873_routes),
	.fully_routed = 0,
};

static int mt6873_sound_probe(struct platform_device *pdev)
{
	struct snd_soc_card *card;
	struct device_node *platform, *speaker;
	struct device_node *np = pdev->dev.of_node;
	int i, ret;

	platform = of_parse_phandle(np, "mediatek,platform", 0);
	if (!platform) {
		dev_err(&pdev->dev, "missing mediatek,platform phandle\n");
		return -EINVAL;
	}

	speaker = of_parse_phandle(np, "mediatek,speaker", 0);
	if (!speaker) {
		of_node_put(platform);
		return dev_err_probe(&pdev->dev, -EINVAL, "missing mediatek,speaker phandle\n");
	}
	be_speaker_codecs[0].of_node = speaker;

	mt6873_platform_comp.of_node = platform;
	for (i = 0; i < ARRAY_SIZE(mt6873_dai_links); i++) {
		mt6873_dai_links[i].platforms = &mt6873_platform_comp;
		mt6873_dai_links[i].num_platforms = 1;
	}

	card = devm_kzalloc(&pdev->dev, sizeof(*card), GFP_KERNEL);
	if (!card) {
		of_node_put(speaker);
		of_node_put(platform);
		return -ENOMEM;
	}
	*card = (struct snd_soc_card)mt6873_card;
	card->dev = &pdev->dev;

	ret = devm_snd_soc_register_card(&pdev->dev, card);
	if (ret)
		dev_err(&pdev->dev, "failed to register card: %d\n", ret);

	of_node_put(speaker);
	of_node_put(platform);
	return ret;
}

static const struct of_device_id mt6873_sound_of_match[] = {
	{ .compatible = "mediatek,mt6873-sound-card" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, mt6873_sound_of_match);

static struct platform_driver mt6873_sound_driver = {
	.probe = mt6873_sound_probe,
	.driver = {
		.name = "mt6873-sound-card",
		.of_match_table = mt6873_sound_of_match,
	},
};
module_platform_driver(mt6873_sound_driver);

MODULE_DESCRIPTION("MT6873 MT6359/CS35L41 sound card");
MODULE_LICENSE("GPL");
