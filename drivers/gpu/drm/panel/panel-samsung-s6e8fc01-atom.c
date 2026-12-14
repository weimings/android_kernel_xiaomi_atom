// SPDX-License-Identifier: GPL-2.0-only
/*
 * Samsung S6E8FC01 1080x2400 panel used by Xiaomi Redmi 10X 5G.
 *
 * Copyright 2026 weimings <12570243+weimings@users.noreply.github.com>
 * (mode clock set to the measured refresh rate; DCS brightness)
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <video/mipi_display.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

struct s6e8fc01_atom {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator *vibr;
	struct gpio_desc *pm_enable;
	struct gpio_desc *reset;
	struct backlight_device *bl;
	struct mutex lock;	/* prepared state vs. brightness writes */
	bool prepared;
	bool enabled;
	bool dcs_readback;
	int error;
};

static inline struct s6e8fc01_atom *to_s6e8fc01_atom(struct drm_panel *panel)
{
	return container_of(panel, struct s6e8fc01_atom, panel);
}

static void s6e8fc01_write(struct s6e8fc01_atom *ctx, const u8 *data,
			   size_t len)
{
	ssize_t ret;

	if (ctx->error < 0)
		return;

	ret = mipi_dsi_dcs_write_buffer(ctx->dsi, data, len);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "failed to write panel command %*ph: %zd\n",
			(int)len, data, ret);
		ctx->error = ret;
	}
}

#define s6e8fc01_write_seq(ctx, ...) \
	do { \
		static const u8 data[] = { __VA_ARGS__ }; \
		s6e8fc01_write(ctx, data, ARRAY_SIZE(data)); \
	} while (0)

/*
 * Brightness is the DCS display brightness (0x51), 11 bits like the vendor
 * driver (lcm_setbacklight_cmdq). The vendor driver goes up to 0x7ff only in
 * high brightness mode; normal operation tops out at 0x3ff, which is also
 * what the init sequence used to write, so that is the maximum here.
 */
#define S6E8FC01_BRIGHTNESS_MAX	0x3ff

static void s6e8fc01_write_brightness(struct s6e8fc01_atom *ctx, int level)
{
	u8 data[] = { MIPI_DCS_SET_DISPLAY_BRIGHTNESS, (level >> 8) & 0x07,
		      level & 0xff };

	s6e8fc01_write(ctx, data, ARRAY_SIZE(data));
}

static int s6e8fc01_bl_update_status(struct backlight_device *bl)
{
	struct s6e8fc01_atom *ctx = bl_get_data(bl);
	int ret = 0;

	mutex_lock(&ctx->lock);
	/* The panel only takes commands while it is powered; prepare() writes
	 * the current level when it is turned on again. */
	if (ctx->prepared) {
		ctx->error = 0;
		s6e8fc01_write_brightness(ctx, backlight_get_brightness(bl));
		ret = ctx->error;
	}
	mutex_unlock(&ctx->lock);

	return ret;
}

static const struct backlight_ops s6e8fc01_bl_ops = {
	.options = BL_CORE_SUSPENDRESUME,
	.update_status = s6e8fc01_bl_update_status,
};

/*
 * Kiosk power-key support: let the Weston session blank/unblank the panel
 * without stopping compositor repaint.  Standard DRM DPMS would also stop
 * the compositor and make the Waydroid client exit, so expose the panel's
 * DCS display-on/off command directly.  Write 0 for off, 1 for on.
 */
static ssize_t panel_power_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t count)
{
	struct s6e8fc01_atom *ctx = dev_get_drvdata(dev);
	unsigned int value;

	if (kstrtouint(buf, 0, &value))
		return -EINVAL;

	if (value)
		s6e8fc01_write_seq(ctx, MIPI_DCS_SET_DISPLAY_ON);
	else
		s6e8fc01_write_seq(ctx, MIPI_DCS_SET_DISPLAY_OFF);

	return count;
}
static DEVICE_ATTR(panel_power, 0644, NULL, panel_power_store);

/*
 * Diagnostic only.  A DCS read needs the panel to be powered, out of reset and
 * to answer the bus turnaround, so it is a much stronger check than "the host
 * accepted the write": it proves the DSI link, the panel supply and the command
 * path are all alive.  0x0a (power mode) is the interesting one -- bit4 set
 * means sleep-out was received, bit2 set means display-on was received.
 */
static void s6e8fc01_debug_read(struct s6e8fc01_atom *ctx, u8 cmd, size_t len,
				const char *name)
{
	u8 buf[8] = { 0 };
	ssize_t ret;

	ret = mipi_dsi_dcs_read(ctx->dsi, cmd, buf, len);
	dev_info(&ctx->dsi->dev,
		 "DCS read %s(0x%02x): ret=%zd data=%*ph\n",
		 name, cmd, ret, (int)len, buf);
}

static void s6e8fc01_debug_reads(struct s6e8fc01_atom *ctx, const char *tag)
{
	/*
	 * Off unless the DT explicitly asks for it: a timed out read makes
	 * mtk_dsi_wait_for_irq_done() reset the DSI engine, so doing this on
	 * every boot is invasive and only useful while diagnosing.
	 */
	if (!ctx->dcs_readback)
		return;

	dev_info(&ctx->dsi->dev, "DCS readback %s\n", tag);
	s6e8fc01_debug_read(ctx, MIPI_DCS_GET_POWER_MODE, 1, "power");
	s6e8fc01_debug_read(ctx, MIPI_DCS_GET_ADDRESS_MODE, 1, "madctl");
	s6e8fc01_debug_read(ctx, MIPI_DCS_GET_PIXEL_FORMAT, 1, "pixfmt");
	s6e8fc01_debug_read(ctx, MIPI_DCS_GET_DISPLAY_STATUS, 1, "status");
	s6e8fc01_debug_read(ctx, 0x04, 3, "ddb");
}

static int s6e8fc01_init(struct s6e8fc01_atom *ctx)
{
	gpiod_set_value_cansleep(ctx->reset, 0);
	msleep(1);
	gpiod_set_value_cansleep(ctx->reset, 1);
	msleep(10);

	s6e8fc01_debug_reads(ctx, "after reset");

	s6e8fc01_write_seq(ctx, 0x11);
	msleep(20);
	s6e8fc01_write_seq(ctx, 0x35, 0x00);
	s6e8fc01_write_seq(ctx, 0xfc, 0x5a, 0x5a);
	s6e8fc01_write_seq(ctx, 0xb0, 0x03, 0xed);
	s6e8fc01_write_seq(ctx, 0xed, 0x40, 0x04, 0x08, 0xa8, 0x84, 0x4a,
			   0x73, 0x02, 0x0a);
	s6e8fc01_write_seq(ctx, 0xed, 0x01, 0xcd, 0x00);
	s6e8fc01_write_seq(ctx, 0xe1, 0x93);
	s6e8fc01_write_seq(ctx, 0xdf, 0x09, 0x30, 0x95, 0x43, 0x34, 0x05,
			   0x00, 0x27, 0x00, 0x2e, 0x4f, 0x7a, 0x77, 0x10,
			   0x3d, 0x73, 0x00, 0xff, 0x01, 0x8b, 0x08);
	s6e8fc01_write_seq(ctx, 0xfc, 0xa5, 0xa5);
	s6e8fc01_write_seq(ctx, 0xf0, 0x5a, 0x5a);
	s6e8fc01_write_seq(ctx, 0xb3, 0x11, 0x4b);
	s6e8fc01_write_seq(ctx, 0xb0, 0x03);
	s6e8fc01_write_seq(ctx, 0xcd, 0x04);
	s6e8fc01_write_seq(ctx, 0xb0, 0x04, 0xb3);
	s6e8fc01_write_seq(ctx, 0xb3, 0xc0);
	s6e8fc01_write_seq(ctx, 0xb0, 0x06, 0xb3);
	s6e8fc01_write_seq(ctx, 0xb3, 0x10);
	s6e8fc01_write_seq(ctx, 0xb0, 0x05, 0xb3);
	s6e8fc01_write_seq(ctx, 0xb3, 0x93);
	s6e8fc01_write_seq(ctx, 0x80, 0x01);
	s6e8fc01_write_seq(ctx, 0xb1, 0x01);
	s6e8fc01_write_seq(ctx, 0xb0, 0x01, 0xb1);
	s6e8fc01_write_seq(ctx, 0xb1, 0xa7, 0x02, 0x05, 0x34, 0xcf, 0x14,
			   0x09, 0x04, 0xae, 0x46, 0xeb, 0xd0, 0xc7, 0x06,
			   0xc1, 0xe6, 0xe2, 0x1d, 0xff, 0xfa, 0xe1);
	s6e8fc01_write_seq(ctx, 0xb0, 0x16, 0xb1);
	s6e8fc01_write_seq(ctx, 0xb1, 0xd9, 0x00, 0x00, 0x06, 0xcf, 0x02,
			   0x09, 0x03, 0xc6, 0x10, 0xf4, 0xd9, 0xfd, 0x00,
			   0xe0, 0xe8, 0xe1, 0x03, 0xff, 0xff, 0xff);
	s6e8fc01_write_seq(ctx, 0xb0, 0x55, 0xb1);
	s6e8fc01_write_seq(ctx, 0xb1, 0x80);
	s6e8fc01_write_seq(ctx, 0xf0, 0xa5, 0xa5);
	s6e8fc01_write_seq(ctx, 0x53, 0x20);
	/* The panel is being turned on: use the level even if bl_power still
	 * says off, drm_hwcomposer only unblanks it after the display is up. */
	s6e8fc01_write_brightness(ctx, ctx->bl->props.brightness);
	msleep(60);
	s6e8fc01_write_seq(ctx, 0x29);

	s6e8fc01_debug_reads(ctx, "after display-on");

	/* Read the brightness back, so a silent write failure shows up as a
	 * mismatch instead of a dark screen.
	 */
	if (ctx->dcs_readback)
		s6e8fc01_debug_read(ctx, MIPI_DCS_GET_DISPLAY_BRIGHTNESS, 2,
				    "brightness");

	return ctx->error;
}

static int s6e8fc01_prepare_locked(struct s6e8fc01_atom *ctx)
{
	int ret;

	if (ctx->prepared)
		return 0;

	gpiod_set_value_cansleep(ctx->pm_enable, 1);
	msleep(10);
	ret = regulator_set_voltage(ctx->vibr, 3000000, 3000000);
	if (ret)
		goto err_pm_enable;
	ret = regulator_enable(ctx->vibr);
	if (ret)
		goto err_pm_enable;

	ctx->error = 0;
	ret = s6e8fc01_init(ctx);
	if (ret) {
		gpiod_set_value_cansleep(ctx->reset, 0);
		gpiod_set_value_cansleep(ctx->pm_enable, 0);
		regulator_disable(ctx->vibr);
		return ret;
	}

	ctx->prepared = true;
	dev_info(&ctx->dsi->dev, "S6E8FC01 panel initialized\n");
	return 0;

err_pm_enable:
	gpiod_set_value_cansleep(ctx->pm_enable, 0);
	return ret;
}

static int s6e8fc01_prepare(struct drm_panel *panel)
{
	struct s6e8fc01_atom *ctx = to_s6e8fc01_atom(panel);
	int ret;

	mutex_lock(&ctx->lock);
	ret = s6e8fc01_prepare_locked(ctx);
	mutex_unlock(&ctx->lock);

	return ret;
}

static int s6e8fc01_unprepare_locked(struct s6e8fc01_atom *ctx)
{
	if (!ctx->prepared)
		return 0;

	ctx->error = 0;
	s6e8fc01_write_seq(ctx, 0x28);
	msleep(10);
	s6e8fc01_write_seq(ctx, 0x10);
	msleep(150);
	gpiod_set_value_cansleep(ctx->reset, 0);
	gpiod_set_value_cansleep(ctx->pm_enable, 0);
	regulator_disable(ctx->vibr);
	ctx->prepared = false;
	return ctx->error;
}

static int s6e8fc01_unprepare(struct drm_panel *panel)
{
	struct s6e8fc01_atom *ctx = to_s6e8fc01_atom(panel);
	int ret;

	mutex_lock(&ctx->lock);
	ret = s6e8fc01_unprepare_locked(ctx);
	mutex_unlock(&ctx->lock);

	return ret;
}

static int s6e8fc01_enable(struct drm_panel *panel)
{
	struct s6e8fc01_atom *ctx = to_s6e8fc01_atom(panel);

	ctx->enabled = true;
	return 0;
}

static int s6e8fc01_disable(struct drm_panel *panel)
{
	struct s6e8fc01_atom *ctx = to_s6e8fc01_atom(panel);

	ctx->enabled = false;
	return 0;
}

/*
 * The vendor mode says 179222 kHz (63.3 Hz), but the refresh rate is set by
 * the DSI link: 55.98 Hz at the vendor 1098 Mb/s per lane, and at the
 * 1188 Mb/s the atom DT uses about 59.86 Hz (vblank period 16.705 ms).
 * Advertise the measured rate, so userspace (SurfaceFlinger) schedules
 * frames on the real vsync instead of drifting against it.
 */
static const struct drm_display_mode s6e8fc01_mode = {
	.clock = 169461,
	.hdisplay = 1080,
	.hsync_start = 1128,
	.hsync_end = 1142,
	.htotal = 1164,
	.vdisplay = 2400,
	.vsync_start = 2421,
	.vsync_end = 2423,
	.vtotal = 2432,
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
};

static int s6e8fc01_get_modes(struct drm_panel *panel,
			      struct drm_connector *connector)
{
	return drm_connector_helper_get_modes_fixed(connector, &s6e8fc01_mode);
}

static const struct drm_panel_funcs s6e8fc01_funcs = {
	.prepare = s6e8fc01_prepare,
	.unprepare = s6e8fc01_unprepare,
	.enable = s6e8fc01_enable,
	.disable = s6e8fc01_disable,
	.get_modes = s6e8fc01_get_modes,
};

static int s6e8fc01_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct s6e8fc01_atom *ctx;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct s6e8fc01_atom, panel,
				   &s6e8fc01_funcs, DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->vibr = devm_regulator_get(dev, "vibr");
	if (IS_ERR(ctx->vibr))
		return dev_err_probe(dev, PTR_ERR(ctx->vibr), "Failed to get panel supply\n");
	ctx->pm_enable = devm_gpiod_get(dev, "pm-enable", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->pm_enable))
		return dev_err_probe(dev, PTR_ERR(ctx->pm_enable), "Failed to get panel enable GPIO\n");
	ctx->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset))
		return dev_err_probe(dev, PTR_ERR(ctx->reset), "Failed to get panel reset GPIO\n");

	ctx->dcs_readback = of_property_read_bool(dev->of_node,
						  "mediatek,debug-dcs-readback");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	ret = devm_mutex_init(dev, &ctx->lock);
	if (ret)
		return ret;

	ctx->bl = devm_backlight_device_register(dev, dev_name(dev), dev, ctx,
						 &s6e8fc01_bl_ops,
						 &(const struct backlight_properties) {
		.type = BACKLIGHT_RAW,
		/*
		 * Non-linear: drm_hwcomposer then applies the HLG OETF to
		 * Android's linear brightness, which undoes the slider's
		 * perceptual curve, so slider position matches the DCS level.
		 */
		.scale = BACKLIGHT_SCALE_NON_LINEAR,
		.brightness = S6E8FC01_BRIGHTNESS_MAX,
		.max_brightness = S6E8FC01_BRIGHTNESS_MAX,
	});
	if (IS_ERR(ctx->bl))
		return dev_err_probe(dev, PTR_ERR(ctx->bl),
				     "failed to register backlight\n");

	ret = device_create_file(dev, &dev_attr_panel_power);
	if (ret)
		return dev_err_probe(dev, ret, "failed to create panel_power\n");
	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	/*
	 * The vendor driver (panel-samsung-s6e8fc01.c lcm_probe) sets
	 * MIPI_DSI_CLOCK_NON_CONTINUOUS in addition to these flags.  Without it
	 * mtk_dsi leaves the clock lane in continuous HS mode, so the panel
	 * never sees the low power state it needs to accept LP commands (DCS
	 * writes/reads) and its video receiver never syncs.
	 */
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_SYNC_PULSE |
			  MIPI_DSI_MODE_LPM | MIPI_DSI_CLOCK_NON_CONTINUOUS;

	drm_panel_add(&ctx->panel);
	ret = mipi_dsi_attach(dsi);
	if (ret) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "Failed to attach DSI panel\n");
	}

	return 0;
}

static void s6e8fc01_remove(struct mipi_dsi_device *dsi)
{
	struct s6e8fc01_atom *ctx = mipi_dsi_get_drvdata(dsi);

	device_remove_file(&dsi->dev, &dev_attr_panel_power);
	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id s6e8fc01_of_match[] = {
	{ .compatible = "samsung,s6e8fc01-atom" },
	{ }
};
MODULE_DEVICE_TABLE(of, s6e8fc01_of_match);

static struct mipi_dsi_driver s6e8fc01_driver = {
	.probe = s6e8fc01_probe,
	.remove = s6e8fc01_remove,
	.driver = {
		.name = "panel-samsung-s6e8fc01-atom",
		.of_match_table = s6e8fc01_of_match,
	},
};
module_mipi_dsi_driver(s6e8fc01_driver);

MODULE_DESCRIPTION("Samsung S6E8FC01 panel for Xiaomi Redmi 10X 5G");
MODULE_LICENSE("GPL");
