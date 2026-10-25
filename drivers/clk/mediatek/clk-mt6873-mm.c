// SPDX-License-Identifier: GPL-2.0
/* MT6873 MMSYS display gates. */

#include <linux/module.h>
#include <linux/platform_device.h>

#include <dt-bindings/clock/mt6873-clk.h>

#include "clk-gate.h"
#include "clk-mtk.h"

#define GATE_MM0(_id, _name, _parent, _shift) \
	GATE_MTK(_id, _name, _parent, &mm0_cg_regs, _shift, &mtk_clk_gate_ops_setclr)
#define GATE_MM2(_id, _name, _parent, _shift) \
	GATE_MTK(_id, _name, _parent, &mm2_cg_regs, _shift, &mtk_clk_gate_ops_setclr)

static const struct mtk_gate_regs mm0_cg_regs = {
	.set_ofs = 0x0104,
	.clr_ofs = 0x0108,
	.sta_ofs = 0x0100,
};

static const struct mtk_gate_regs mm2_cg_regs = {
	.set_ofs = 0x01a4,
	.clr_ofs = 0x01a8,
	.sta_ofs = 0x01a0,
};

#define CLK_MT6873_MM_DISP_MUTEX0	MM_DISP_MUTEX0
#define CLK_MT6873_MM_DISP_CONFIG	MM_DISP_CONFIG
#define CLK_MT6873_MM_DISP_OVL0		MM_DISP_OVL0
#define CLK_MT6873_MM_DISP_OVL0_2L	MM_DISP_OVL0_2L
#define CLK_MT6873_MM_DISP_RDMA0	MM_DISP_RDMA0
#define CLK_MT6873_MM_DISP_COLOR0	MM_DISP_COLOR0
#define CLK_MT6873_MM_DISP_CCORR0	MM_DISP_CCORR0
#define CLK_MT6873_MM_DISP_AAL0		MM_DISP_AAL0
#define CLK_MT6873_MM_DISP_GAMMA0	MM_DISP_GAMMA0
#define CLK_MT6873_MM_DISP_DITHER0	MM_DISP_DITHER0
#define CLK_MT6873_MM_DSI0_MM_CK	MM_DSI0
#define CLK_MT6873_MM_DSI0_IF_CK	MM_DSI_DSI0
#define CLK_MT6873_MM_26M		MM_26MHZ
#define CLK_MT6873_MM_DISP_RSZ		MM_DISP_RSZ0
#define CLK_MT6873_MM_DISP_POSTMASK0	MM_DISP_POSTMASK0

static const struct mtk_gate mt6873_mm_clks[] = {
	GATE_DUMMY(0, "mm_unused0"),
	GATE_MM0(CLK_MT6873_MM_DISP_MUTEX0, "mm_disp_mutex0", "mm_sel", 0),
	GATE_MM0(CLK_MT6873_MM_DISP_CONFIG, "mm_disp_config", "mm_sel", 1),
	GATE_MM0(CLK_MT6873_MM_DISP_OVL0, "mm_disp_ovl0", "mm_sel", 2),
	GATE_MM0(CLK_MT6873_MM_DISP_RDMA0, "mm_disp_rdma0", "mm_sel", 3),
	GATE_MM0(CLK_MT6873_MM_DISP_OVL0_2L, "mm_disp_ovl0_2l", "mm_sel", 4),
	GATE_DUMMY(6, "mm_unused6"),
	GATE_DUMMY(7, "mm_unused7"),
	GATE_MM0(CLK_MT6873_MM_DISP_RSZ, "mm_disp_rsz", "mm_sel", 7),
	GATE_MM0(CLK_MT6873_MM_DISP_AAL0, "mm_disp_aal0", "mm_sel", 8),
	GATE_MM0(CLK_MT6873_MM_DISP_CCORR0, "mm_disp_ccorr0", "mm_sel", 9),
	GATE_MM0(CLK_MT6873_MM_DISP_DITHER0, "mm_disp_dither0", "mm_sel", 10),
	GATE_DUMMY(12, "mm_unused12"),
	GATE_MM0(CLK_MT6873_MM_DISP_GAMMA0, "mm_disp_gamma0", "mm_sel", 12),
	GATE_MM0(CLK_MT6873_MM_DISP_POSTMASK0, "mm_disp_pm0", "mm_sel", 13),
	GATE_DUMMY(15, "mm_unused15"),
	GATE_MM0(CLK_MT6873_MM_DSI0_MM_CK, "mm_dsi0_mmck", "mm_sel", 15),
	GATE_MM0(CLK_MT6873_MM_DISP_COLOR0, "mm_disp_color0", "mm_sel", 16),
	GATE_DUMMY(18, "mm_unused18"),
	GATE_DUMMY(19, "mm_unused19"),
	GATE_DUMMY(20, "mm_unused20"),
	GATE_DUMMY(21, "mm_unused21"),
	GATE_DUMMY(22, "mm_unused22"),
	GATE_DUMMY(23, "mm_unused23"),
	GATE_DUMMY(24, "mm_unused24"),
	GATE_DUMMY(25, "mm_unused25"),
	GATE_DUMMY(26, "mm_unused26"),
	GATE_DUMMY(27, "mm_unused27"),
	GATE_DUMMY(28, "mm_unused28"),
	GATE_DUMMY(29, "mm_unused29"),
	GATE_DUMMY(30, "mm_unused30"),
	GATE_DUMMY(31, "mm_unused31"),
	GATE_DUMMY(32, "mm_unused32"),
	GATE_MM2(CLK_MT6873_MM_DSI0_IF_CK, "mm_dsi0_ifck", "mm_sel", 0),
	GATE_DUMMY(34, "mm_unused34"),
	GATE_DUMMY(35, "mm_unused35"),
	GATE_MM2(CLK_MT6873_MM_26M, "mm_26m", "f26m_sel", 24),
	GATE_DUMMY(37, "mm_unused37"),
};

static const struct mtk_clk_desc mt6873_mm_desc = {
	.clks = mt6873_mm_clks,
	.num_clks = ARRAY_SIZE(mt6873_mm_clks),
};

static const struct platform_device_id clk_mt6873_mm_id_table[] = {
	{ .name = "clk-mt6873-mm", .driver_data = (kernel_ulong_t)&mt6873_mm_desc },
	{ }
};
MODULE_DEVICE_TABLE(platform, clk_mt6873_mm_id_table);

static struct platform_driver clk_mt6873_mm_drv = {
	.probe = mtk_clk_pdev_probe,
	.remove = mtk_clk_pdev_remove,
	.driver = {
		.name = "clk-mt6873-mm",
	},
	.id_table = clk_mt6873_mm_id_table,
};

module_platform_driver(clk_mt6873_mm_drv);

MODULE_DESCRIPTION("MediaTek MT6873 multimedia display clocks");
MODULE_LICENSE("GPL");
