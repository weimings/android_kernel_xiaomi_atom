// SPDX-License-Identifier: GPL-2.0-only
/* MT6873 USB clock PLLs; register layout from the vendor clock table. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <dt-bindings/clock/mt6873-clk.h>

#include "clk-mtk.h"
#include "clk-pll.h"

static const struct mtk_pll_data usb_plls[] = {
	{
		.id = APMIXED_MFGPLL,
		.name = "mfgpll",
		.reg = 0x268,
		.pwr_reg = 0x274,
		.en_mask = BIT(0),
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 22,
		.pcwibits = 8,
		.pd_reg = 0x26c,
		.pd_shift = 24,
		.pcw_reg = 0x26c,
	}, {
		.id = APMIXED_MAINPLL,
		.name = "mainpll",
		.reg = 0x340,
		.pwr_reg = 0x34c,
		.en_mask = BIT(0),
		.flags = PLL_AO,
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 22,
		.pcwibits = 8,
		.pd_reg = 0x344,
		.pd_shift = 24,
		.pcw_reg = 0x344,
	}, {
		.id = APMIXED_MSDCPLL,
		.name = "msdcpll",
		.reg = 0x350,
		.pwr_reg = 0x35c,
		.en_mask = BIT(0),
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 22,
		.pcwibits = 8,
		.pd_reg = 0x354,
		.pd_shift = 24,
		.pcw_reg = 0x354,
	},
	{
		.id = APMIXED_UNIVPLL,
		.name = "univpll",
		.reg = 0x308,
		.pwr_reg = 0x314,
		.en_mask = BIT(0),
		.flags = HAVE_RST_BAR,
		.rst_bar_mask = BIT(23),
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 22,
		.pcwibits = 8,
		.pd_reg = 0x30c,
		.pd_shift = 24,
		.pcw_reg = 0x30c,
	}, {
		.id = APMIXED_USBPLL,
		.name = "usbpll",
		.reg = 0x3c4,
		.pwr_reg = 0x3cc,
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 22,
		.pcwibits = 8,
		.pd_reg = 0x3c4,
		.pd_shift = 24,
		.pcw_reg = 0x3c4,
		.en_reg = 0x3cc,
		.pll_en_bit = 2,
	}, {
		/* APLL1/APLL2 live at the same offsets as on MT8192:
		 * CON0 0x318/0x32c, CON1 post-div, CON2 PCW, CON4 power.
		 */
		.id = APMIXED_APLL1,
		.name = "apll1",
		.reg = 0x318,
		.pwr_reg = 0x328,
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 32,
		.pcwibits = 8,
		.pd_reg = 0x31c,
		.pd_shift = 24,
		.tuner_reg = 0x0040,
		.tuner_en_reg = 0x000c,
		.pcw_reg = 0x320,
	}, {
		.id = APMIXED_APLL2,
		.name = "apll2",
		.reg = 0x32c,
		.pwr_reg = 0x33c,
		.fmin = 1000000000UL,
		.fmax = 3800000000UL,
		.pcwbits = 32,
		.pcwibits = 8,
		.pd_reg = 0x330,
		.pd_shift = 24,
		.pcw_reg = 0x334,
	},
};

static int clk_mt6873_apmixed_probe(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data;
	int ret;

	data = mtk_alloc_clk_data(APMIXED_NR_CLK);
	if (!data)
		return -ENOMEM;
	ret = mtk_clk_register_plls(&pdev->dev, usb_plls,
				  ARRAY_SIZE(usb_plls), data);
	if (ret)
		goto free_data;
	ret = of_clk_add_hw_provider(pdev->dev.of_node, of_clk_hw_onecell_get, data);
	if (ret)
		goto unregister_plls;
	platform_set_drvdata(pdev, data);
	return 0;

unregister_plls:
	mtk_clk_unregister_plls(usb_plls, ARRAY_SIZE(usb_plls), data);
free_data:
	mtk_free_clk_data(data);
	return ret;
}

static void clk_mt6873_apmixed_remove(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_plls(usb_plls, ARRAY_SIZE(usb_plls), data);
	mtk_free_clk_data(data);
}

static const struct of_device_id clk_mt6873_apmixed_match[] = {
	{ .compatible = "mediatek,mt6873-apmixedsys" },
	{ }
};
MODULE_DEVICE_TABLE(of, clk_mt6873_apmixed_match);

static struct platform_driver clk_mt6873_apmixed_driver = {
	.probe = clk_mt6873_apmixed_probe,
	.remove = clk_mt6873_apmixed_remove,
	.driver = {
		.name = "clk-mt6873-apmixedsys",
		.of_match_table = clk_mt6873_apmixed_match,
	},
};
module_platform_driver(clk_mt6873_apmixed_driver);

MODULE_DESCRIPTION("MediaTek MT6873 apmixedsys PLL clocks");
MODULE_LICENSE("GPL");
