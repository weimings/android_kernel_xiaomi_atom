// SPDX-License-Identifier: GPL-2.0-only
/* MT6873 legacy M-PHY calibration, reconstructed from the atom BootROM. */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/nvmem-consumer.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/reset.h>
#include <linux/unaligned.h>

struct mt6873_ufsphy_field {
	u16 offset;
	u8 enable_word, enable_bit;
	u8 word, source, destination, width;
};

/* ROM 0x3052, efuse 0x260..0x278. See bringup/analyze-brom-phy.py. */
static const struct mt6873_ufsphy_field mt6873_calibration[] = {
	{ 0x1004, 0, 4, 0, 8, 24, 6 },
	{ 0xa02c, 0, 4, 0, 14, 12, 2 },
	{ 0x8030, 0, 4, 0, 16, 16, 5 },
	{ 0x8030, 0, 4, 0, 21, 24, 5 },
	{ 0xb000, 0, 4, 0, 26, 16, 6 },
	{ 0x0058, 0, 0, 1, 1, 0, 4 },
	{ 0x2008, 0, 0, 1, 5, 8, 4 },
	{ 0x2028, 0, 0, 1, 9, 16, 4 },
	{ 0x202c, 0, 0, 1, 13, 0, 1 },
	{ 0x202c, 0, 0, 1, 14, 8, 8 },
	{ 0x2084, 0, 0, 1, 22, 16, 1 },
	{ 0x208c, 0, 0, 1, 23, 8, 4 },
	{ 0x208c, 0, 0, 1, 27, 16, 5 },
	{ 0x20c4, 0, 1, 2, 0, 11, 2 },
	{ 0x20c8, 0, 1, 2, 2, 4, 1 },
	{ 0x20d0, 0, 1, 2, 3, 9, 1 },
	{ 0x20d0, 0, 1, 2, 4, 11, 2 },
	{ 0x8004, 0, 1, 2, 6, 4, 1 },
	{ 0x8004, 0, 1, 2, 7, 12, 1 },
	{ 0x80a4, 0, 1, 2, 8, 0, 3 },
	{ 0xa008, 0, 1, 2, 11, 2, 2 },
	{ 0xa008, 0, 1, 2, 13, 14, 1 },
	{ 0xa01c, 0, 1, 2, 14, 20, 2 },
	{ 0xa020, 0, 1, 2, 16, 30, 2 },
	{ 0xa080, 0, 1, 2, 18, 16, 9 },
	{ 0xa084, 0, 1, 2, 27, 16, 1 },
	{ 0xa048, 0, 1, 2, 28, 9, 3 },
	{ 0xa184, 0, 1, 2, 31, 16, 1 },
	{ 0x0080, 0, 3, 4, 30, 14, 2 },
	{ 0x8030, 5, 0, 5, 1, 21, 3 },
	{ 0x8030, 5, 0, 5, 4, 29, 3 },
	{ 0x8130, 5, 0, 5, 7, 21, 3 },
	{ 0x8130, 5, 0, 5, 16, 16, 5 },
	{ 0x8130, 5, 0, 5, 21, 24, 5 },
	{ 0x100c, 5, 0, 5, 10, 8, 4 },
	{ 0xa12c, 5, 0, 5, 14, 12, 2 },
	{ 0xb100, 5, 0, 5, 26, 16, 6 },
	{ 0x8130, 6, 0, 6, 1, 29, 3 },
	{ 0x0058, 6, 0, 6, 4, 4, 4 },
	{ 0x81a4, 6, 0, 6, 8, 0, 3 },
	{ 0xa108, 6, 0, 6, 11, 2, 2 },
	{ 0xa108, 6, 0, 6, 13, 14, 1 },
	{ 0xa11c, 6, 0, 6, 14, 20, 2 },
	{ 0xa120, 6, 0, 6, 16, 30, 2 },
	{ 0xa180, 6, 0, 6, 18, 16, 9 },
	{ 0x8104, 6, 0, 6, 27, 12, 1 },
	{ 0x8104, 6, 0, 6, 31, 4, 1 },
	{ 0xa148, 6, 0, 6, 28, 9, 3 },
};

struct mt6873_ufsphy {
	void __iomem *base;
	struct clk_bulk_data clocks[2];
	struct reset_control *reset;
	u32 efuse[7];
	u32 revision;
	struct device *dev;
};

static void mt6873_ufsphy_update(struct mt6873_ufsphy *phy, u32 offset,
			       u32 mask, u32 value)
{
	void __iomem *reg = phy->base + offset;

	writel((readl(reg) & ~mask) | (value & mask), reg);
}

static void mt6873_ufsphy_calibrate(struct mt6873_ufsphy *phy)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(mt6873_calibration); i++) {
		const struct mt6873_ufsphy_field *f = &mt6873_calibration[i];
		u32 mask = GENMASK(f->width - 1, 0) << f->destination;
		u32 value = (phy->efuse[f->word] >> f->source) << f->destination;

		if (phy->efuse[f->enable_word] & BIT(f->enable_bit))
			mt6873_ufsphy_update(phy, f->offset, mask, value);
	}

	/* Preloader 0x40558: revision-specific analog corrections. */
	if ((phy->revision & BIT(31)) &&
	    (phy->revision & 0xff) >= 5 && (phy->revision & 0xff) <= 7) {
		mt6873_ufsphy_update(phy, 0x0058, 0xf0, 0x30);
		mt6873_ufsphy_update(phy, 0x81a4, 0x7, 0x4);
		mt6873_ufsphy_update(phy, 0xa108, 0x400c, 0);
		mt6873_ufsphy_update(phy, 0xa11c, 0x300000, 0x200000);
		mt6873_ufsphy_update(phy, 0xa120, 0xc0000000, 0x80000000);
		mt6873_ufsphy_update(phy, 0xa180, 0x1ff0000, 0x1020000);
		mt6873_ufsphy_update(phy, 0x8104, 0x1010, 0);
		mt6873_ufsphy_update(phy, 0xa148, 0xe00, 0x800);
	}

	/* Preloader/LK timing adjustments, after BootROM calibration. */
	mt6873_ufsphy_update(phy, 0x1004, 0x700000, 0x300000);
	for (i = 0; i < 2; i++) {
		u32 offset = 0x8030 + i * 0x100;
		u32 tx = readl(phy->base + offset);
		u32 n = ((tx >> 24) & 0x1f) + (tx >> 29) + 2;
		u32 a = DIV_ROUND_CLOSEST(5 * n, 6) & 0x1f;
		u32 b = (DIV_ROUND_CLOSEST(n, 6) - 2) & 7;
		u32 c = DIV_ROUND_CLOSEST(3 * n, 4) & 0x1f;
		u32 d = (DIV_ROUND_CLOSEST(n, 4) - 2) & 7;

		writel((tx & 0xffff0000) | a | (a << 8) | (b << 5) | (b << 13),
		       phy->base + offset);
		writel(c | (c << 8) | (d << 16) | (d << 20),
		       phy->base + offset + 4);
	}
}

static int mt6873_ufsphy_reset(struct phy *generic_phy)
{
	struct mt6873_ufsphy *phy = phy_get_drvdata(generic_phy);
	int ret;

	ret = reset_control_assert(phy->reset);
	if (ret)
		return ret;
	usleep_range(100, 110);
	ret = reset_control_deassert(phy->reset);
	if (ret)
		return ret;
	dev_info(phy->dev, "PHY reset defaults: tx0=%08x tx1=%08x\n",
		 readl(phy->base + 0x8030), readl(phy->base + 0x8130));
	mt6873_ufsphy_calibrate(phy);
	dev_info(phy->dev, "PHY reset and calibration: tx0=%08x/%08x tx1=%08x/%08x\n",
		 readl(phy->base + 0x8030), readl(phy->base + 0x8034),
		 readl(phy->base + 0x8130), readl(phy->base + 0x8134));
	return 0;
}

static int mt6873_ufsphy_power_on(struct phy *generic_phy)
{
	struct mt6873_ufsphy *phy = phy_get_drvdata(generic_phy);

	return clk_bulk_prepare_enable(ARRAY_SIZE(phy->clocks), phy->clocks);
}

static int mt6873_ufsphy_power_off(struct phy *generic_phy)
{
	struct mt6873_ufsphy *phy = phy_get_drvdata(generic_phy);

	/* No undocumented analog power-down sequence: only release our clocks. */
	clk_bulk_disable_unprepare(ARRAY_SIZE(phy->clocks), phy->clocks);
	return 0;
}

static const struct phy_ops mt6873_ufsphy_ops = {
	.power_on = mt6873_ufsphy_power_on,
	.power_off = mt6873_ufsphy_power_off,
	.reset = mt6873_ufsphy_reset,
	.owner = THIS_MODULE,
};

static int mt6873_ufsphy_read_cell(struct device *dev, const char *name,
				 u32 *words, size_t count)
{
	struct nvmem_cell *cell;
	size_t length;
	u8 *data;
	int i;

	cell = devm_nvmem_cell_get(dev, name);
	if (IS_ERR(cell))
		return PTR_ERR(cell);
	data = nvmem_cell_read(cell, &length);
	if (IS_ERR(data))
		return PTR_ERR(data);
	if (length != count * sizeof(u32)) {
		kfree(data);
		return -EINVAL;
	}
	for (i = 0; i < count; i++)
		words[i] = get_unaligned_le32(data + i * sizeof(u32));
	kfree(data);
	return 0;
}

static int mt6873_ufsphy_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6873_ufsphy *phy;
	struct phy_provider *provider;
	struct phy *generic_phy;
	int ret;

	phy = devm_kzalloc(dev, sizeof(*phy), GFP_KERNEL);
	if (!phy)
		return -ENOMEM;
	phy->dev = dev;
	phy->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(phy->base))
		return PTR_ERR(phy->base);
	phy->clocks[0].id = "unipro";
	phy->clocks[1].id = "mp";
	ret = devm_clk_bulk_get(dev, ARRAY_SIZE(phy->clocks), phy->clocks);
	if (ret)
		return dev_err_probe(dev, ret, "PHY clocks\n");
	phy->reset = devm_reset_control_get_exclusive(dev, NULL);
	if (IS_ERR(phy->reset))
		return dev_err_probe(dev, PTR_ERR(phy->reset), "PHY reset\n");
	ret = mt6873_ufsphy_read_cell(dev, "calibration", phy->efuse, 7);
	if (ret)
		return dev_err_probe(dev, ret, "PHY calibration efuse\n");
	ret = mt6873_ufsphy_read_cell(dev, "revision", &phy->revision, 1);
	if (ret)
		return dev_err_probe(dev, ret, "PHY revision efuse\n");
	/* These fuses require additional post-HCE UIC calibration. */
	if (phy->efuse[0] & (BIT(2) | BIT(3)))
		return dev_err_probe(dev, -EOPNOTSUPP, "UIC calibration required\n");
	generic_phy = devm_phy_create(dev, NULL, &mt6873_ufsphy_ops);
	if (IS_ERR(generic_phy))
		return PTR_ERR(generic_phy);
	phy_set_drvdata(generic_phy, phy);
	provider = devm_of_phy_provider_register(dev, of_phy_simple_xlate);
	return PTR_ERR_OR_ZERO(provider);
}

static const struct of_device_id mt6873_ufsphy_match[] = {
	{ .compatible = "mediatek,mt6873-ufsphy" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6873_ufsphy_match);

static struct platform_driver mt6873_ufsphy_driver = {
	.probe = mt6873_ufsphy_probe,
	.driver = {
		.name = "mt6873-ufsphy",
		.of_match_table = mt6873_ufsphy_match,
	},
};
module_platform_driver(mt6873_ufsphy_driver);
MODULE_DESCRIPTION("MediaTek MT6873 legacy UFS M-PHY");
MODULE_LICENSE("GPL");
