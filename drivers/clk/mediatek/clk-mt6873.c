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
	FACTOR(TOP_OSC_D20, "osc_d20", "ulposc", 1, 20),
	FACTOR(TOP_F26M_CK_D2, "csw_f26m_ck_d2", "clk26m", 1, 2),
	FACTOR(TOP_MFGPLL_CK, "mfgpll_ck", "mfgpll", 1, 1),
	FACTOR(TOP_UNIVPLL_D6, "univpll_d6", "univpll", 1, 6),
	FACTOR(TOP_UNIVPLL_D5_D2, "univpll_d5_d2", "univpll", 1, 10),
	FACTOR(TOP_UNIVPLL_D5_D4, "univpll_d5_d4", "univpll", 1, 20),
	FACTOR(TOP_UNIVPLL_D6_D4, "univpll_d6_d4", "univpll", 1, 24),
	FACTOR(TOP_APLL1_CK, "apll1_ck", "apll1", 1, 1),
	FACTOR(TOP_APLL1_D2, "apll1_d2", "apll1", 1, 2),
	FACTOR(TOP_APLL1_D4, "apll1_d4", "apll1", 1, 4),
	FACTOR(TOP_APLL1_D8, "apll1_d8", "apll1", 1, 8),
	FACTOR(TOP_APLL2_CK, "apll2_ck", "apll2", 1, 1),
	FACTOR(TOP_APLL2_D2, "apll2_d2", "apll2", 1, 2),
	FACTOR(TOP_APLL2_D4, "apll2_d4", "apll2", 1, 4),
	FACTOR(TOP_APLL2_D8, "apll2_d8", "apll2", 1, 8),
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

static const char * const audio_parents[] = {
	"clk26m", "mainpll_d5_d8", "mainpll_d7_d8", "mainpll_d4_d16",
};

static const char * const aud_intbus_parents[] = {
	"clk26m", "mainpll_d4_d4", "mainpll_d7_d4",
};

static const char * const aud_engen1_parents[] = {
	"clk26m", "apll1_d2", "apll1_d4", "apll1_d8",
};

static const char * const aud_engen2_parents[] = {
	"clk26m", "apll2_d2", "apll2_d4", "apll2_d8",
};

static const char * const aud_1_parents[] = {
	"clk26m", "apll1_ck",
};

static const char * const aud_2_parents[] = {
	"clk26m", "apll2_ck",
};

static const char * const audio_h_parents[] = {
	"clk26m", "univpll_d7", "apll1_ck", "apll2_ck",
};

static const char * const aud_i2s_m_parents[] = {
	"aud_1_sel", "aud_2_sel",
};

static const char * const i2c_parents[] = {
	"clk26m", "mainpll_d4_d8", "univpll_d5_d4",
};

static const char * const spmi_mst_parents[] = {
	"clk26m", "csw_f26m_ck_d2", "osc_d8", "osc_d10",
	"osc_d16", "osc_d20", "clkrtc",
};

static const char * const mfg_ref_parents[] = {
	"clk26m", "clk26m", "univpll_d6", "mainpll_d5_d2",
};

static const char * const mfg_pll_parents[] = {
	"mfg_ref_sel", "mfgpll_ck",
};

static const struct mtk_mux top_muxes[] = {
	MUX_CLR_SET(TOP_MUX_MFG_PLL, "mfg_pll_sel", mfg_pll_parents,
		    0x050, 0x054, 0x058, 18, 1),
	MUX_CLR_SET_UPD(TOP_MUX_MFG_REF, "mfg_ref_sel", mfg_ref_parents,
			0x050, 0x054, 0x058, 16, 2, 0x004, 18),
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
	MUX_CLR_SET_UPD(TOP_MUX_SPMI_MST, "spmi_mst_sel", spmi_mst_parents,
			0x100, 0x104, 0x108, 8, 3, 0x008, 30),
	/* Audio muxes; the layout matches the MT8192 topckgen. */
	MUX_CLR_SET_UPD(TOP_MUX_AUDIO, "audio_sel", audio_parents,
			0x080, 0x084, 0x088, 24, 2, 0x008, 0),
	MUX_CLR_SET_UPD(TOP_MUX_AUD_INTBUS, "aud_intbus_sel", aud_intbus_parents,
			0x090, 0x094, 0x098, 0, 2, 0x008, 1),
	MUX_CLR_SET_UPD(TOP_MUX_AUD_ENGEN1, "aud_engen1_sel", aud_engen1_parents,
			0x0d0, 0x0d4, 0x0d8, 0, 2, 0x008, 17),
	MUX_CLR_SET_UPD(TOP_MUX_AUD_ENGEN2, "aud_engen2_sel", aud_engen2_parents,
			0x0d0, 0x0d4, 0x0d8, 8, 2, 0x008, 18),
	MUX_CLR_SET_UPD(TOP_MUX_AUD_1, "aud_1_sel", aud_1_parents,
			0x0e0, 0x0e4, 0x0e8, 0, 1, 0x008, 21),
	MUX_CLR_SET_UPD(TOP_MUX_AUD_2, "aud_2_sel", aud_2_parents,
			0x0e0, 0x0e4, 0x0e8, 8, 1, 0x008, 22),
	MUX_CLR_SET_UPD(TOP_MUX_AUDIO_H, "audio_h_sel", audio_h_parents,
			0x100, 0x104, 0x108, 0, 2, 0x008, 29),
};

/*
 * Audio I2S master-clock selection and the APLL12 dividers live in the
 * separate CLK_AUDDIV block at 0x320.
 */
static const struct mtk_composite top_audmuxes[] = {
	MUX(TOP_I2S0_M_SEL, "i2s0_m_ck_sel", aud_i2s_m_parents, 0x320, 16, 1),
	MUX(TOP_I2S1_M_SEL, "i2s1_m_ck_sel", aud_i2s_m_parents, 0x320, 17, 1),
	MUX(TOP_I2S2_M_SEL, "i2s2_m_ck_sel", aud_i2s_m_parents, 0x320, 18, 1),
	MUX(TOP_I2S3_M_SEL, "i2s3_m_ck_sel", aud_i2s_m_parents, 0x320, 19, 1),
	MUX(TOP_I2S4_M_SEL, "i2s4_m_ck_sel", aud_i2s_m_parents, 0x320, 20, 1),
	MUX(TOP_I2S5_M_SEL, "i2s5_m_ck_sel", aud_i2s_m_parents, 0x320, 21, 1),
	DIV_GATE(TOP_APLL12_DIV0, "apll12_div0", "i2s0_m_ck_sel",
		 0x320, 0, 0x328, 8, 0),
	DIV_GATE(TOP_APLL12_DIV1, "apll12_div1", "i2s1_m_ck_sel",
		 0x320, 1, 0x328, 8, 8),
	DIV_GATE(TOP_APLL12_DIV2, "apll12_div2", "i2s2_m_ck_sel",
		 0x320, 2, 0x328, 8, 16),
	DIV_GATE(TOP_APLL12_DIV3, "apll12_div3", "i2s3_m_ck_sel",
		 0x320, 3, 0x328, 8, 24),
	DIV_GATE(TOP_APLL12_DIV4, "apll12_div4", "i2s4_m_ck_sel",
		 0x320, 4, 0x334, 8, 0),
	DIV_GATE(TOP_APLL12_DIVB, "apll12_divb", "apll12_div4",
		 0x320, 5, 0x334, 8, 8),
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

static const struct mtk_gate_regs infra_sw_cg_1_regs = {
	.set_ofs = 0x88,
	.clr_ofs = 0x8c,
	.sta_ofs = 0x94,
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

static const struct mtk_gate_regs infra_sw_cg_3_regs = {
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
	GATE_MTK(INFRACFG_AO_CCIF4_AP_CG, "infra_ccif4_ap", "axi_sel",
		 &infra_sw_cg_3_regs, 28, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_I2C0_CG, "infra_i2c0", "i2c_sel",
		 &infra0_cg_regs, 11, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_BTIF_CG, "infra_btif", "axi_sel",
		 &infra0_cg_regs, 31, &mtk_clk_gate_ops_setclr),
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
	GATE_MTK(INFRACFG_AO_THERM_CG, "infra_therm", "axi_sel",
		 &infra0_cg_regs, 10, &mtk_clk_gate_ops_setclr),
	/*
	 * AP UART0 bus gate. Bit 22 and the set/clr registers come from the
	 * downstream MT6873 clock table. The mux feeding this gate is left at
	 * the 26 MHz parent selected by the bootloader, so model the gate
	 * parent as clk26m rather than adding an unverified mux driver.
	 */
	GATE_MTK(INFRACFG_AO_UART0_CG, "infra_uart0",
		 "clk26m", &infra0_cg_regs, 22,
		 &mtk_clk_gate_ops_setclr),
	/*
	 * SPI bus gates.  The vendor tree feeds these from the "spi_sel"
	 * mux; the bootloader leaves that mux on clk26m, so model the gate
	 * parent as clk26m exactly like the UART0 gate above.  Needed by the
	 * sensor bring-up probe on i2c/SPI buses that Linux normally leaves
	 * to the SCP firmware.
	 */
	GATE_MTK(INFRACFG_AO_SPI0_CG, "infra_spi0", "clk26m",
		 &infra_sw_cg_1_regs, 1, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SPI1_CG, "infra_spi1", "clk26m",
		 &infra2_cg_regs, 6, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SPI2_CG, "infra_spi2", "clk26m",
		 &infra2_cg_regs, 9, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SSUSB_CG, "infra_ssusb",
		 "usbpll", &infra2_cg_regs, 1, &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_SSUSB_XHCI_CG, "infra_ssusb_xhci",
		 "ssusb_xhci_sel", &infra2_cg_regs, 31,
		 &mtk_clk_gate_ops_setclr),
	GATE_MTK(INFRACFG_AO_AUDIO_CG, "infra_audio", "axi_sel",
		 &infra_sw_cg_1_regs, 25, &mtk_clk_gate_ops_setclr),
	/*
	 * 26 MHz audio bus clock (downstream "infracfg_ao_audio_26m_bclk_ck",
	 * module_sw_cg_2 bit 4, same register block as infra2_cg_regs).  The
	 * MTCMOS SRAM power-down delay IP and the MTKAIF interface need it; the
	 * downstream table puts it behind the f26m_sel mux, which is left at
	 * its boot parent here.
	 */
	GATE_MTK(INFRACFG_AO_AUDIO_26M_BCLK_CK, "infra_audio_26m", "clk26m",
		 &infra2_cg_regs, 4, &mtk_clk_gate_ops_setclr),
};

static const struct mtk_gate infra_audio_clks[] = {
	GATE_MTK(INFRACFG_AO_AUDIO_CG, "infra_audio", "axi_sel",
		 &infra_sw_cg_1_regs, 25, &mtk_clk_gate_ops_setclr),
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

	data = mtk_alloc_clk_data(desc == &top_desc ? TOP_NR_CLK :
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
	if (desc == &top_desc) {
		void __iomem *base = devm_platform_ioremap_resource(pdev, 0);

		if (IS_ERR(base)) {
			ret = PTR_ERR(base);
			goto unregister_gates;
		}
		ret = mtk_clk_register_composites(&pdev->dev, top_audmuxes,
						  ARRAY_SIZE(top_audmuxes), base,
						  &mt6873_clk_lock, data);
		if (ret)
			goto unregister_gates;
	}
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
