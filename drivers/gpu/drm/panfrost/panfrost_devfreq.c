// SPDX-License-Identifier: GPL-2.0
/* Copyright 2019 Collabora ltd. */

#include <linux/clk.h>
#include <linux/devfreq.h>
#include <linux/devfreq_cooling.h>
#include <linux/math64.h>
#include <linux/nvmem-consumer.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_print.h>

#include "panfrost_device.h"
#include "panfrost_devfreq.h"

static void panfrost_devfreq_update_utilization(struct panfrost_devfreq *pfdevfreq)
{
	ktime_t now, last;

	now = ktime_get();
	last = pfdevfreq->time_last_update;

	if (pfdevfreq->busy_count > 0)
		pfdevfreq->busy_time += ktime_sub(now, last);
	else
		pfdevfreq->idle_time += ktime_sub(now, last);

	pfdevfreq->time_last_update = now;
}

/*
 * Reprogram the GPU PLL while the GPU is parked on the alternate parent.
 *
 * On MediaTek SoCs MFGPLL feeds the GPU through the MFG_PLL_SEL mux.  A
 * direct clk_set_rate() on the PLL makes it lose lock for a short while, and
 * any job running from that clock can then hang the job slot.  Switch the mux
 * to the low, always-stable reference parent first, reprogram the PLL while
 * nothing selects it, and only then switch back.
 */
static int panfrost_devfreq_set_rate_safe(struct panfrost_device *pfdev,
					  unsigned long freq, unsigned long uv)
{
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	unsigned long old_uv = pfdevfreq->current_voltage;
	bool raise_uv = uv && uv > old_uv;
	bool lower_uv = uv && uv < old_uv;
	int err, restore_err;

	if (raise_uv) {
		err = regulator_set_voltage(pfdevfreq->reg, uv, uv);
		if (err)
			return err;
		pfdevfreq->current_voltage = uv;
	}

	err = clk_set_parent(pfdev->clock, pfdevfreq->ref_clk);
	if (err)
		return err;

	err = clk_set_rate(pfdevfreq->pll_clk, freq);

	restore_err = clk_set_parent(pfdev->clock, pfdevfreq->pll_parent);
	if (restore_err) {
		DRM_DEV_ERROR(pfdev->base.dev,
			      "Failed to restore GPU PLL parent (%d)\n",
			      restore_err);
		if (!err)
			err = restore_err;
	}

	if (!err && lower_uv) {
		restore_err = regulator_set_voltage(pfdevfreq->reg, uv, uv);
		if (!restore_err)
			pfdevfreq->current_voltage = uv;
	}

	return err;
}

static int panfrost_devfreq_target(struct device *dev, unsigned long *freq,
				   u32 flags)
{
	struct panfrost_device *pfdev = dev_get_drvdata(dev);
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	struct dev_pm_opp *opp;
	unsigned long uv;
	int err;

	opp = devfreq_recommended_opp(dev, freq, flags);
	if (IS_ERR(opp))
		return PTR_ERR(opp);
	uv = dev_pm_opp_get_voltage(opp);
	dev_pm_opp_put(opp);

	/* Avoid reprogramming the PLL when the OPP did not change. */
	if (*freq == pfdevfreq->current_frequency)
		return 0;

	if (pfdevfreq->safe_switch)
		err = panfrost_devfreq_set_rate_safe(pfdev, *freq, uv);
	else
		err = dev_pm_opp_set_rate(dev, *freq);

	if (!err)
		pfdevfreq->current_frequency = *freq;

	return err;
}

static void panfrost_devfreq_reset(struct panfrost_devfreq *pfdevfreq)
{
	pfdevfreq->busy_time = 0;
	pfdevfreq->idle_time = 0;
	pfdevfreq->time_last_update = ktime_get();
}

static int panfrost_devfreq_get_dev_status(struct device *dev,
					   struct devfreq_dev_status *status)
{
	struct panfrost_device *pfdev = dev_get_drvdata(dev);
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	unsigned long irqflags;

	status->current_frequency = clk_get_rate(pfdev->clock);

	spin_lock_irqsave(&pfdevfreq->lock, irqflags);

	panfrost_devfreq_update_utilization(pfdevfreq);

	status->total_time = ktime_to_ns(ktime_add(pfdevfreq->busy_time,
						   pfdevfreq->idle_time));

	status->busy_time = ktime_to_ns(pfdevfreq->busy_time);

	panfrost_devfreq_reset(pfdevfreq);

	spin_unlock_irqrestore(&pfdevfreq->lock, irqflags);

	dev_dbg(pfdev->base.dev, "busy %lu total %lu %lu %% freq %lu MHz\n",
		status->busy_time, status->total_time,
		status->busy_time * 100 / MAX(status->total_time, 1),
		status->current_frequency / 1000 / 1000);

	return 0;
}

static struct devfreq_dev_profile panfrost_devfreq_profile = {
	.timer = DEVFREQ_TIMER_DELAYED,
	.polling_ms = 50, /* ~3 frames */
	.target = panfrost_devfreq_target,
	.get_dev_status = panfrost_devfreq_get_dev_status,
};

/*
 * Whole-GPU busy percentage since the previous read.  This is the same
 * busy/idle accounting the simple_ondemand governor uses, exposed so that
 * userspace can show GPU utilisation without attaching to a DRM client.
 */
static ssize_t gpu_busy_percentage_show(struct device *dev,
					struct device_attribute *attr, char *buf)
{
	struct panfrost_device *pfdev = dev_get_drvdata(dev);
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	unsigned long irqflags;
	s64 busy_time, idle_time, total_time;
	unsigned int percentage;

	spin_lock_irqsave(&pfdevfreq->lock, irqflags);
	panfrost_devfreq_update_utilization(pfdevfreq);
	busy_time = ktime_to_ns(pfdevfreq->busy_time);
	idle_time = ktime_to_ns(pfdevfreq->idle_time);
	panfrost_devfreq_reset(pfdevfreq);
	spin_unlock_irqrestore(&pfdevfreq->lock, irqflags);

	total_time = busy_time + idle_time;
	percentage = total_time > 0 ? div_u64(busy_time * 100, total_time) : 0;

	return sysfs_emit(buf, "%u\n", percentage);
}
static DEVICE_ATTR_RO(gpu_busy_percentage);

static struct attribute *panfrost_devfreq_attrs[] = {
	&dev_attr_gpu_busy_percentage.attr,
	NULL,
};

static const struct attribute_group panfrost_devfreq_attr_group = {
	.attrs = panfrost_devfreq_attrs,
};

static int panfrost_read_speedbin(struct device *dev)
{
	u32 val;
	int ret;

	ret = nvmem_cell_read_variable_le_u32(dev, "speed-bin", &val);
	if (ret) {
		/*
		 * -ENOENT means that this platform doesn't support speedbins
		 * as it didn't declare any speed-bin nvmem: in this case, we
		 * keep going without it; any other error means that we are
		 * supposed to read the bin value, but we failed doing so.
		 */
		if (ret != -ENOENT && ret != -EOPNOTSUPP) {
			DRM_DEV_ERROR(dev, "Cannot read speed-bin (%d).", ret);
			return ret;
		}

		return 0;
	}
	DRM_DEV_DEBUG(dev, "Using speed-bin = 0x%x\n", val);

	return devm_pm_opp_set_supported_hw(dev, &val, 1);
}

static int panfrost_devfreq_init_safe_switch(struct panfrost_device *pfdev)
{
	struct device *dev = pfdev->base.dev;
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	int ret;

	pfdevfreq->pll_clk = devm_clk_get_optional(dev, "core_pll");
	if (IS_ERR(pfdevfreq->pll_clk))
		return PTR_ERR(pfdevfreq->pll_clk);

	pfdevfreq->ref_clk = devm_clk_get_optional(dev, "core_ref");
	if (IS_ERR(pfdevfreq->ref_clk))
		return PTR_ERR(pfdevfreq->ref_clk);

	if (!pfdevfreq->pll_clk || !pfdevfreq->ref_clk)
		return 0;

	pfdevfreq->pll_parent = clk_get_parent(pfdev->clock);
	if (!pfdevfreq->pll_parent) {
		DRM_DEV_ERROR(dev, "GPU core clock has no PLL parent\n");
		return -EINVAL;
	}

	pfdevfreq->reg = devm_regulator_get_optional(dev, "mali");
	if (IS_ERR(pfdevfreq->reg)) {
		ret = PTR_ERR(pfdevfreq->reg);
		if (ret != -ENODEV)
			return ret;
		pfdevfreq->reg = NULL;
	}

	pfdevfreq->safe_switch = true;
	return 0;
}

int panfrost_devfreq_init(struct panfrost_device *pfdev)
{
	int ret;
	struct dev_pm_opp *opp;
	unsigned long cur_freq;
	struct device *dev = pfdev->base.dev;
	struct devfreq *devfreq;
	struct thermal_cooling_device *cooling;
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;
	unsigned long freq = ULONG_MAX;

	if (pfdev->comp->num_supplies > 1) {
		/*
		 * GPUs with more than 1 supply require platform-specific handling:
		 * continue without devfreq
		 */
		DRM_DEV_INFO(dev, "More than 1 supply is not supported yet\n");
		return 0;
	}

	ret = panfrost_read_speedbin(dev);
	if (ret)
		return ret;

	ret = devm_pm_opp_set_regulators(dev, pfdev->comp->supply_names);
	if (ret) {
		/* Continue if the optional regulator is missing */
		if (ret != -ENODEV) {
			if (ret != -EPROBE_DEFER)
				DRM_DEV_ERROR(dev, "Couldn't set OPP regulators\n");
			return ret;
		}
	}

	ret = devm_pm_opp_of_add_table(dev);
	if (ret) {
		/* Optional, continue without devfreq */
		if (ret == -ENODEV)
			ret = 0;
		return ret;
	}
	pfdevfreq->opp_of_table_added = true;

	ret = panfrost_devfreq_init_safe_switch(pfdev);
	if (ret)
		return ret;

	spin_lock_init(&pfdevfreq->lock);

	panfrost_devfreq_reset(pfdevfreq);

	cur_freq = clk_get_rate(pfdev->clock);

	opp = devfreq_recommended_opp(dev, &cur_freq, 0);
	if (IS_ERR(opp))
		return PTR_ERR(opp);

	panfrost_devfreq_profile.initial_freq = cur_freq;

	/*
	 * We could wait until panfrost_devfreq_target() to set this value, but
	 * since the simple_ondemand governor works asynchronously, there's a
	 * chance by the time someone opens the device's fdinfo file, current
	 * frequency hasn't been updated yet, so let's just do an early set.
	 */
	pfdevfreq->current_frequency = cur_freq;

	/*
	 * Set the recommend OPP this will enable and configure the regulator
	 * if any and will avoid a switch off by regulator_late_cleanup().
	 *
	 * When the safe switch is available the PLL is left at the rate the
	 * firmware programmed: dev_pm_opp_set_opp() would push the rounded OPP
	 * rate through the mux into the PLL, and we only ever want to touch the
	 * PLL while the GPU is parked on the reference clock.
	 */
	if (pfdevfreq->safe_switch) {
		pfdevfreq->current_voltage = dev_pm_opp_get_voltage(opp);
		if (pfdevfreq->reg && pfdevfreq->current_voltage) {
			ret = regulator_set_voltage(pfdevfreq->reg,
						    pfdevfreq->current_voltage,
						    pfdevfreq->current_voltage);
			if (!ret)
				ret = regulator_enable(pfdevfreq->reg);
			if (ret) {
				dev_pm_opp_put(opp);
				DRM_DEV_ERROR(dev, "Couldn't set up GPU regulator\n");
				return ret;
			}
		}
		dev_pm_opp_put(opp);
	} else {
		ret = dev_pm_opp_set_opp(dev, opp);
		dev_pm_opp_put(opp);
		if (ret) {
			DRM_DEV_ERROR(dev, "Couldn't set recommended OPP\n");
			return ret;
		}
	}

	/* Find the fastest defined rate  */
	opp = dev_pm_opp_find_freq_floor(dev, &freq);
	if (IS_ERR(opp))
		return PTR_ERR(opp);
	pfdevfreq->fast_rate = freq;

	dev_pm_opp_put(opp);

	/*
	 * Setup default thresholds for the simple_ondemand governor.
	 * The values are chosen based on experiments.
	 */
	pfdevfreq->gov_data.upthreshold = 45;
	pfdevfreq->gov_data.downdifferential = 5;

	devfreq = devm_devfreq_add_device(dev, &panfrost_devfreq_profile,
					  DEVFREQ_GOV_SIMPLE_ONDEMAND,
					  &pfdevfreq->gov_data);
	if (IS_ERR(devfreq)) {
		DRM_DEV_ERROR(dev, "Couldn't initialize GPU devfreq\n");
		return PTR_ERR(devfreq);
	}
	pfdevfreq->devfreq = devfreq;

	ret = devm_device_add_group(dev, &panfrost_devfreq_attr_group);
	if (ret)
		DRM_DEV_ERROR(dev, "Couldn't create GPU usage attributes\n");

	cooling = devfreq_cooling_em_register(devfreq, NULL);
	if (IS_ERR(cooling))
		DRM_DEV_INFO(dev, "Failed to register cooling device\n");
	else
		pfdevfreq->cooling = cooling;

	return 0;
}

void panfrost_devfreq_fini(struct panfrost_device *pfdev)
{
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;

	if (pfdevfreq->cooling) {
		devfreq_cooling_unregister(pfdevfreq->cooling);
		pfdevfreq->cooling = NULL;
	}
}

void panfrost_devfreq_resume(struct panfrost_device *pfdev)
{
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;

	if (!pfdevfreq->devfreq)
		return;

	panfrost_devfreq_reset(pfdevfreq);

	devfreq_resume_device(pfdevfreq->devfreq);
}

void panfrost_devfreq_suspend(struct panfrost_device *pfdev)
{
	struct panfrost_devfreq *pfdevfreq = &pfdev->pfdevfreq;

	if (!pfdevfreq->devfreq)
		return;

	devfreq_suspend_device(pfdevfreq->devfreq);
}

void panfrost_devfreq_record_busy(struct panfrost_devfreq *pfdevfreq)
{
	unsigned long irqflags;

	if (!pfdevfreq->devfreq)
		return;

	spin_lock_irqsave(&pfdevfreq->lock, irqflags);

	panfrost_devfreq_update_utilization(pfdevfreq);

	pfdevfreq->busy_count++;

	spin_unlock_irqrestore(&pfdevfreq->lock, irqflags);
}

void panfrost_devfreq_record_idle(struct panfrost_devfreq *pfdevfreq)
{
	unsigned long irqflags;

	if (!pfdevfreq->devfreq)
		return;

	spin_lock_irqsave(&pfdevfreq->lock, irqflags);

	panfrost_devfreq_update_utilization(pfdevfreq);

	WARN_ON(--pfdevfreq->busy_count < 0);

	spin_unlock_irqrestore(&pfdevfreq->lock, irqflags);
}
