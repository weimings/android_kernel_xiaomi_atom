// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal MT6873 clock support for the PMIC wrapper and USB.
 *
 * The topckgen mux fields and infracfg gate registers match the MT8192
 * implementation. The MT6873 clock IDs and parents come from the MT6873
 * clock binding and downstream clock table. This driver only registers the
 * clocks needed by the PMIC wrapper and leaves bootloader-selected mux parents
 * untouched unless a consumer explicitly changes them.
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#include "clk-gate.h"
#include "clk-mtk.h"
#include "clk-mux.h"
#include "reset.h"

#include <dt-bindings/clock/mt6873-clk.h>

static DEFINE_SPINLOCK(mt6873_clk_lock);

static const struct mtk_fixed_clk top_fixed_clks[] = {
	FIXED_CLK(TOP_ULPOSC, "ulposc", NULL, 260000000),
};

static const struct mtk_fixed_factor top_divs[] = {
	FACTOR(TOP_MAINPLL_D4_D2, "mainpll_d4_d2", "mainpll", 1, 8),
	FACTOR(TOP_MAINPLL_D7_D2, "mainpll_d7_d2", "mainpll", 1, 14),
	FACTOR(TOP_MAINPLL_D4_D4, "mainpll_d4_d4", "mainpll", 1, 16),
	FACTOR(TOP_MAINPLL_D4_D8, "mainpll_d4_d8", "mainpll", 1, 32),
	FACTOR(TOP_MAINPLL_D5_D2, "mainpll_d5_d2", "mainpll", 1, 10),
	FACTOR(TOP_MAINPLL_D6_D2, "mainpll_d6_d2", "mainpll", 1, 12),
	FACTOR(TOP_UNIVPLL_D4_D4, "univpll_d4_d4", "univpll", 1, 16),
	FACTOR(TOP_MSDCPLL_D2, "msdcpll_d2", "msdcpll", 1, 2),
	FACTOR(TOP_OSC_D4, "osc_d4", "ulposc", 1, 4),
	FACTOR(TOP_OSC_D8, "osc_d8", "ulposc", 1, 8),
	FACTOR(TOP_OSC_D10, "osc_d10", "ulposc", 1, 10),
	FACTOR(TOP_OSC_D16, "osc_d16", "ulposc", 1, 16),
	FACTOR(TOP_UNIVPLL_D5_D2, "univpll_d5_d2", "univpll", 1, 10),
	FACTOR(TOP_UNIVPLL_D5_D4, "univpll_d5_d4", "univpll", 1, 20),
	FACTOR(TOP_UNIVPLL_D6_D4, "univpll_d6_d4", "univpll", 1, 24),
};

static const char * const pwrap_ulposc_parents[] = {
	"osc_d10",
	"clk26m",
	"osc_d4",
	"osc_d8",
	"osc_d16",
};

static const char * const usb_parents[] = {
	"clk26m", "univpll_d5_d4", "univpll_d6_d4", "univpll_d5_d2",
};

static const char * const ufs_parents[] = {
	"clk26m", "mainpll_d4_d4", "mainpll_d4_d8", "univpll_d4_d4",
	"mainpll_d6_d2", "mainpll_d5_d2", "msdcpll_d2",
};

static const char * const axi_parents[] = {
	"clk26m", "mainpll_d4_d4", "mainpll_d7_d2", "mainpll_d4_d2",
	"mainpll_d5_d2", "mainpll_d6_d2", "osc_d4",
};

static const char * const i2c_parents[] = {
	"clk26m", "mainpll_d4_d8", "univpll_d5_d4",
};

static const struct mtk_mux top_muxes[] = {
	/* MT6873 AXI has no gate or update strobe. Preserve LK selection. */
	MUX_CLR_SET(TOP_MUX_AXI, "axi_sel", axi_parents,
		    0x020, 0x024, 0x028, 0, 3),
	MUX_GATE_CLR_SET_UPD(TOP_MUX_UFS, "ufs_sel", ufs_parents,
			     0x0d0, 0x0d4, 0x0d8, 24, 3, 31, 0x00c, 20),
	MUX_GATE_CLR_SET_UPD(TOP_MUX_PWRAP_ULPOSC, "pwrap_ulposc_sel",
			     pwrap_ulposc_parents,
			     0x090, 0x094, 0x098, 8, 3, 15, 0x008, 2),
	MUX_GATE_CLR_SET_UPD(TOP_MUX_USB_TOP, "usb_top_sel", usb_parents,
			     0x0a0, 0x0a4, 0x0a8, 24, 2, 31, 0x008, 8),
	MUX_GATE_CLR_SET_UPD(TOP_MUX_SSUSB_XHCI, "ssusb_xhci_sel", usb_parents,
			     0x0b0, 0x0b4, 0x0b8, 0, 2, 7, 0x008, 9),
	MUX_CLR_SET_UPD(TOP_MUX_I2C, "i2c_sel", i2c_parents,
			0x0b0, 0x0b4, 0x0b8, 8, 2, 0x008, 10),
};

static const struct mtk_clk_desc top_desc = {
	.fixed_clks = top_fixed_clks,
	.num_fixed_clks = ARRAY_SIZE(top_fixed_clks),
	.factor_clks = top_divs,
	.num_factor_clks = ARRAY_SIZE(top_divs),
	.mux_clks = top_muxes,
	.num_mux_clks = ARRAY_SIZE(top_muxes),
	.clk_lock = &mt6873_clk_lock,
};

static const struct mtk_gate_regs infra0_cg_regs = {
	.set_ofs = 0x080,
	.clr_ofs = 0x084,
	.sta_ofs = 0x090,
};

static const struct mtk_gate_regs infra2_cg_regs = {
	.set_ofs = 0x0a4,
	.clr_ofs = 0x0a8,
	.sta_ofs = 0x0ac,
};

static const struct mtk_gate_regs infra3_cg_regs = {
	.set_ofs = 0x0c0,
	.clr_ofs = 0x0c4,
	.sta_ofs = 0x0c8,
};

static const struct mtk_gate_regs infra5_cg_regs = {
	.set_ofs = 0x0d0,
	.clr_ofs = 0x0d4,
	.sta_ofs = 0x0d8,
};

static const struct mtk_gate_regs imp_iic_wrap_cg_regs = {
	.set_ofs = 0xe08,
	.clr_ofs = 0xe04,
	.sta_ofs = 0xe00,
};

static const struct mtk_gate infra_clks[] = {
	GATE_MTK(INFRACFG_AO_I2C0_CG, "infra_i2c0", "i2c_sel",
		 &infra0_cg_regs, 11, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_AP_DMA_PSEUDO_CG, "infra_ap_dma_pseudo",
		 "axi_sel", &infra0_cg_regs, 12, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_AP_DMA_CG, "infra_ap_dma",
		 "infra_ap_dma_pseudo", &infra5_cg_regs, 31,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UFS_AXI_CG, "infra_ufs_axi",
		 "axi_sel", &infra3_cg_regs, 5, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UNIPRO_SYSCLK_CG, "infra_unipro_sysclk",
		 "ufs_sel", &infra2_cg_regs, 11, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UNIPRO_TICK_CG, "infra_unipro_tick",
		 "clk26m", &infra2_cg_regs, 12, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UFS_MP_SAP_BCLK_CG, "infra_ufs_mp",
		 "clk26m", &infra2_cg_regs, 13, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UFS_CG, "infra_ufs",
		 "ufs_sel", &infra2_cg_regs, 28, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_UFS_TICK_CG, "infra_ufs_tick",
		 "ufs_sel", &infra2_cg_regs, 30, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_PMIC_CG_TMR, "infra_pmic_tmr",
		 "pwrap_ulposc_sel", &infra0_cg_regs, 0,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_PMIC_CG_AP, "infra_pmic_ap",
		 "pwrap_ulposc_sel", &infra0_cg_regs, 1,
		 &mtk_clk_gate_ops_setclr),
	/*
	 * AP UART0 bus gate. Bit 22 and the set/clr registers come from the
	 * downstream MT6873 clock table. The mux feeding this gate is left at
	 * the 26 MHz parent selected by the bootloader, so model the gate
	 * parent as clk26m rather than adding an unverified mux driver.
	 */
	GATE_MTK(INFRACFG_AO_UART0_CG, "infra_uart0",
		 "clk26m", &infra0_cg_regs, 22,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SSUSB_CG, "infra_ssusb",
		 "usbpll", &infra2_cg_regs, 1, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SSUSB_XHCI_CG, "infra_ssusb_xhci",
		 "ssusb_xhci_sel", &infra2_cg_regs, 31,
		 &mtk_clk_gate_ops_setclr),
};

static const struct mtk_gate imp_iic_wrap_n_clks[] = {
	GATE_MTK_FLAGS(0, "imp_iic_wrap_n_i2c0", "clk26m",
		       &imp_iic_wrap_cg_regs, 0,
		       &mtk_clk_gate_ops_setclr, CLK_OPS_PARENT_ENABLE),
	GATE_MTK_FLAGS(1, "imp_iic_wrap_n_i2c6", "infra_i2c0",
		       &imp_iic_wrap_cg_regs, 1,
		       &mtk_clk_gate_ops_setclr, CLK_OPS_PARENT_ENABLE),
};

static const struct mtk_clk_desc imp_iic_wrap_n_desc = {
	.clks = imp_iic_wrap_n_clks,
	.num_clks = ARRAY_SIZE(imp_iic_wrap_n_clks),
};

static u16 infra_rst_ofs[] = { 0x120, 0x130, 0x140, 0x150 };

static const struct mtk_clk_rst_desc infra_rst_desc = {
	.version = MTK_RST_SET_CLR,
	.rst_bank_ofs = infra_rst_ofs,
	.rst_bank_nr = ARRAY_SIZE(infra_rst_ofs),
};

static const struct mtk_clk_desc infra_desc = {
	.clks = infra_clks,
	.num_clks = ARRAY_SIZE(infra_clks),
};

static const struct of_device_id of_match_clk_mt6873[] = {
	{ .compatible = "mediatek,mt6873-topckgen", .data = &top_desc },
	{ .compatible = "mediatek,mt6873-infracfg_ao", .data = &infra_desc },
	{ .compatible = "mediatek,mt8192-imp_iic_wrap_n",
	  .data = &imp_iic_wrap_n_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6873);

/* The vendor DTB uses sparse IDs; the simple helper sizes by clock count. */
static int clk_mt6873_probe(struct platform_device *pdev)
{
	const struct mtk_clk_desc *desc = device_get_match_data(&pdev->dev);
	struct device_node *node = pdev->dev.of_node;
	struct clk_hw_onecell_data *data;
	int ret;

	data = mtk_alloc_clk_data(desc == &top_desc ? TOP_OSC_D16 + 1 :
				 desc == &infra_desc ? INFRACFG_AO_AP_DMA_CG + 1 : 2);
	if (!data)
		return -ENOMEM;

	ret = mtk_clk_register_fixed_clks(desc->fixed_clks,
					desc->num_fixed_clks, data);
	if (ret)
		goto free_data;
	ret = mtk_clk_register_factors(desc->factor_clks,
				      desc->num_factor_clks, data);
	if (ret)
		goto unregister_fixed;
	ret = mtk_clk_register_muxes(&pdev->dev, desc->mux_clks,
				    desc->num_mux_clks, node,
				    desc->clk_lock, data);
	if (ret)
		goto unregister_factors;
	ret = mtk_clk_register_gates(&pdev->dev, node, desc->clks,
				    desc->num_clks, data);
	if (ret)
		goto unregister_muxes;
	ret = of_clk_add_hw_provider(node, of_clk_hw_onecell_get, data);
	if (ret)
		goto unregister_gates;
	if (desc == &infra_desc) {
		ret = mtk_register_reset_controller_with_dev(&pdev->dev,
						     &infra_rst_desc);
		if (ret)
			goto unregister_provider;
	}
	platform_set_drvdata(pdev, data);
	return 0;

unregister_provider:
	of_clk_del_provider(node);
unregister_gates:
	mtk_clk_unregister_gates(desc->clks, desc->num_clks, data);
unregister_muxes:
	mtk_clk_unregister_muxes(desc->mux_clks, desc->num_mux_clks, data);
unregister_factors:
	mtk_clk_unregister_factors(desc->factor_clks, desc->num_factor_clks, data);
unregister_fixed:
	mtk_clk_unregister_fixed_clks(desc->fixed_clks, desc->num_fixed_clks, data);
free_data:
	mtk_free_clk_data(data);
	return ret;
}

static void clk_mt6873_remove(struct platform_device *pdev)
{
	const struct mtk_clk_desc *desc = device_get_match_data(&pdev->dev);
	struct clk_hw_onecell_data *data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_gates(desc->clks, desc->num_clks, data);
	mtk_clk_unregister_muxes(desc->mux_clks, desc->num_mux_clks, data);
	mtk_clk_unregister_factors(desc->factor_clks, desc->num_factor_clks, data);
	mtk_clk_unregister_fixed_clks(desc->fixed_clks, desc->num_fixed_clks, data);
	mtk_free_clk_data(data);
}

static struct platform_driver clk_mt6873_drv = {
	.probe = clk_mt6873_probe,
	.remove = clk_mt6873_remove,
	.driver = {
		.name = "clk-mt6873",
		.of_match_table = of_match_clk_mt6873,
	},
};
module_platform_driver(clk_mt6873_drv);

MODULE_DESCRIPTION("MediaTek MT6873 minimal clock driver");
MODULE_LICENSE("GPL");
