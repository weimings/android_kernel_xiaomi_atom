// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal MCUPM CPU-DVFS IPI probe for board bring-up.
 *
 * MT6873 CPU DVFS is owned by the MCUPM firmware (CH_S_CPU_DVFS = 1, one
 * mailbox, 4-word send slot, 4-word reply slot).  This driver sends the
 * vendor INIT_PTBL request (cmd 0, seg 0) through mailbox 1 and logs whether
 * the firmware acknowledges it, without touching any OPP request path.
 */
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/regulator/consumer.h>
#include <mt-plat/mtk-mbox.h>
#include <mt-plat/mtk_tinysys_ipi.h>
#include "mcupm/mcupm_ipi_id.h"
#include "mcupm/mcupm_ipi_table.h"

struct cdvfs_data {
	u32 cmd;
	union {
		struct {
			u32 arg[3];
		} set_fv;
	} u;
};

static u32 mcupm_ack_data;

struct mcupm_dvfs {
	struct regulator *vproc1;
	struct regulator *vproc2;
	void __iomem *base;
	void __iomem *set;
	void __iomem *clr;
	void __iomem *send;
	void __iomem *recv;
};

static struct mcupm_dvfs *g_d;

static int mcupm_dvfs_send(u32 cmd, u32 arg)
{
	struct cdvfs_data msg = { .cmd = cmd, .u.set_fv.arg = { arg, 0, 0 } };

	return mtk_ipi_send_compl(&mcupm_ipidev, CH_S_CPU_DVFS,
				  IPI_SEND_POLLING, &msg,
				  sizeof(msg) / MBOX_SLOT_SIZE, 2000);
}

/*
 * The MT6315 rails cannot be reached through the DT supply properties here
 * (fw_devlink parks the device on an unresolved regulator subnode), so look
 * them up globally by regulator name.  Raise VPROC to the vendor's 950 mV
 * bring-up level before handing DVFS over to MCUPM.
 */
static struct regulator *vproc1_named, *vproc2_named;

static void mcupm_raise_rail(const char *name, struct regulator **slot)
{
	struct regulator *r = *slot;
	int ret;

	if (!r || IS_ERR(r)) {
		r = regulator_get(NULL, name);
		*slot = r;
	}
	if (IS_ERR_OR_NULL(r)) {
		pr_info("atom-mcupm-dvfs: %s unavailable (%ld)\n", name,
			PTR_ERR(r));
		*slot = NULL;
		return;
	}
	ret = regulator_set_voltage(r, 950000, 950000);
	regulator_enable(r);
	pr_info("atom-mcupm-dvfs: %s -> 950 mV (ret=%d)\n", name, ret);
}

static void mcupm_raise_vproc(void)
{
	mcupm_raise_rail("VPROC1", &vproc1_named);
	mcupm_raise_rail("VPROC2", &vproc2_named);
}

static ssize_t send_init_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	int ret;

	mcupm_raise_vproc();
	ret = mcupm_dvfs_send(1, 0);

	dev_info(dev, "manual DVFS INIT ret=%d\n", ret);
	return count;
}
static ssize_t send_ptbl_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	int ret = mcupm_dvfs_send(0, 0);

	dev_info(dev, "manual DVFS INIT_PTBL ret=%d\n", ret);
	return count;
}
static DEVICE_ATTR_WO(send_ptbl);
static DEVICE_ATTR_WO(send_init);

/*
 * Bring-up SRAM poke: "echo <offset> <value> > sram" (hex).  Lets the DVFSP
 * shared-SRAM protocol be probed without a kernel rebuild, e.g. re-asserting
 * the cluster on/off words after a late INIT.
 */
static void __iomem *g_sram;

static ssize_t sram_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	unsigned int off, val;

	if (!g_sram) {
		g_sram = devm_ioremap(dev, 0x11bc00, 0x1400);
		if (!g_sram)
			return -ENOMEM;
	}
	if (sscanf(buf, "%x %x", &off, &val) != 2 ||
	    off >= 0x1400 - 4 || (off & 3))
		return -EINVAL;

	writel(val, g_sram + off);
	dev_info(dev, "sram[0x%x] = 0x%x (readback 0x%x)\n", off, val,
		 readl(g_sram + off));
	return count;
}
static DEVICE_ATTR_WO(sram);

/* Raw ARMPLL / CKDIV snapshot so bring-up can decode the real CPU clock. */
static void __iomem *g_apmixed, *g_mcucfg;

static ssize_t regs_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	int n = 0;

	if (!g_apmixed)
		g_apmixed = devm_ioremap(dev, 0x1000c000, 0x1000);
	if (!g_mcucfg)
		g_mcucfg = devm_ioremap(dev, 0x0c53a000, 0x10000);
	if (!g_apmixed || !g_mcucfg)
		return -ENOMEM;

	n += scnprintf(buf + n, PAGE_SIZE - n,
		       "arp_ll_con1=0x%08x arp_l_con1=0x%08x cci_con1=0x%08x\n",
		       readl(g_apmixed + 0x20c), readl(g_apmixed + 0x21c),
		       readl(g_apmixed + 0x25c));
	n += scnprintf(buf + n, PAGE_SIZE - n,
		       "ckdiv_ll=0x%08x ckdiv_l=0x%08x ckdiv_cci=0x%08x\n",
		       readl(g_mcucfg + 0xa2a0), readl(g_mcucfg + 0xa2a4),
		       readl(g_mcucfg + 0xa2e0));
	return n;
}
static DEVICE_ATTR_RO(regs);

static int mcupm_dvfs_probe(struct platform_device *pdev)
{
	struct mcupm_dvfs *d;

	d = devm_kzalloc(&pdev->dev, sizeof(*d), GFP_KERNEL);
	if (!d)
		return -ENOMEM;

	if (mtk_mbox_probe(pdev, &mcupm_mboxdev, 1))
		return dev_err_probe(&pdev->dev, -EINVAL, "mbox1 probe failed\n");

	if (mtk_ipi_device_register(&mcupm_ipidev, pdev, &mcupm_mboxdev,
				   MCUPM_IPI_COUNT))
		return dev_err_probe(&pdev->dev, -EINVAL, "ipi register failed\n");

	/* Bind the reply buffer so the mailbox ISR has a valid destination. */
	if (mtk_ipi_register(&mcupm_ipidev, CH_S_CPU_DVFS, NULL, NULL,
			     &mcupm_ack_data))
		return dev_err_probe(&pdev->dev, -EINVAL, "ipi channel register failed\n");

	/* CPU DVFS switches VPROC; make sure the rails are up at a safe
	 * voltage before the firmware can run INIT. */
	d->vproc1 = devm_regulator_get_optional(&pdev->dev, "vproc1");
	if (!IS_ERR(d->vproc1)) {
		regulator_set_voltage(d->vproc1, 950000, 950000);
		regulator_enable(d->vproc1);
	}
	d->vproc2 = devm_regulator_get_optional(&pdev->dev, "vproc2");
	if (!IS_ERR(d->vproc2)) {
		regulator_set_voltage(d->vproc2, 950000, 950000);
		regulator_enable(d->vproc2);
	}

	g_d = d;
	device_create_file(&pdev->dev, &dev_attr_send_ptbl);
	device_create_file(&pdev->dev, &dev_attr_send_init);
	device_create_file(&pdev->dev, &dev_attr_sram);
	device_create_file(&pdev->dev, &dev_attr_regs);

	return 0;
}

static const struct of_device_id mcupm_dvfs_of_match[] = {
	{ .compatible = "atom,mcupm-dvfs-probe" },
	{ }
};

static struct platform_driver mcupm_dvfs_driver = {
	.probe = mcupm_dvfs_probe,
	.driver = {
		.name = "atom-mcupm-dvfs",
		.of_match_table = mcupm_dvfs_of_match,
	},
};
static int __init mcupm_dvfs_init(void)
{
	return platform_driver_register(&mcupm_dvfs_driver);
}
/*
 * Must run before cpuhvfs' fs_initcall (mtk_cpufreq_hybrid.c): that code
 * registers CH_S_CPU_DVFS and immediately sends IPI_DVFS_INIT_PTBL, which
 * needs mcupm_ipidev initialized by this probe.  DT platform devices are
 * created at arch_initcall_sync, so registering at postcore is enough.
 */
postcore_initcall(mcupm_dvfs_init);
