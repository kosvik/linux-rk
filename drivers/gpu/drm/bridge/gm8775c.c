

// SPDX-License-Identifier: GPL-2.0
/*
 * GM8775C driver
 *
 * Copyright (C) 2025
 *
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/media-bus-format.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/of_graph.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_of.h>
#include <drm/drm_panel.h>

#include <video/display_timing.h>

/* ID registers */
#define REG_ID(n)				(0x00 + (n))
#define REG_PASS				REG_ID(0)
/*Dispay timings registers*/
#define REG_DISP_HACTIVE_LSB		0x01
#define VAL_DISP_HACTIVE_LSB(n)  ((n) & 0xff)
#define REG_DISP_VACTIVE_LSB		0x02
#define VAL_DISP_VACTIVE_LSB(n)  ((n) & 0xff)
#define REG_DISP_HVACTIVE_MSB		0x03
#define VAL_DISP_HACTIVE_MSB(n)  (((n) & 0xf00) >> 8)
#define VAL_DISP_VACTIVE_MSB(n)  (((n) & 0xf00) >> 4)
#define VAL_DISP_HVACTIVE_MSB(h,v)  (VAL_DISP_HACTIVE_MSB(h) | VAL_DISP_VACTIVE_MSB(v))
#define REG_DISP_HFRONT_PORCH		0x04
//#define VAL_DISP_H_FRONT_PORCH_LSB(n)  ((n) & 0xff)
#define REG_DISP_HSYNC_WIDTH		0x05
//#define VAL_DISP_H_SYNC_WIDTH_LSB(n)  ((n) & 0xff)
#define REG_DISP_HBACK_PORCH		0x06
//#define VAL_DISP_H_BACK_PORCH_LSB(n)  ((n) & 0xff)
#define REG_DISP_POLARITY           0x07
#define VAL_DISP_POLARITY_VSYNC  BIT(7)
#define VAL_DISP_POLARITY_HSYNC  BIT(6)
#define REG_DISP_VFRONT_PORCH		0x08
#define REG_DISP_VSYNC_WIDTH		0x09
#define REG_DISP_VBACK_PORCH		0x0a
/* PLL registers */
#define REG_PLL_REF_SEL_DIV         0x0b
#define VAL_PLL_REF_SEL_MIPI_CLK    0x80
#define VAL_PLL_REF_DIV_2           0x02
#define REG_PLL_INT_LSB             0xc
#define REG_PLL_POST_DIV            0xd
#define VAL_PLL_POST_DIV_2          0x01
/* Misc registers */
#define REG_RD_FIFO_DLY             0x0e
#define REG_MIN_HSYNC_WIDTH		    0x0f
#define REG_MIN_VSYNC_WIDTH		    0x10
/* MIPI registers*/
#define REG_MIPI_CFG                0x11
#define VAL_MIPI_LANE_NUM(n)        ((n-1) & 0x3)
#define REG_MIPI_LANE_SEL           0x12
#define VAL_MIPI_LANE_IDENTICAL     0x1b
/* LVDS registers*/
#define REG_LVDS_CFG               0x13
#define VAL_LVDS_DUAL_LINK     BIT(6)
#define VAL_LVDS_LINK1_ODD BIT(5)
#define VAL_LVDS_LINK0_ODD BIT(4)
#define VAL_LVDS_LINK1_JEIDA BIT(3)
#define VAL_LVDS_LINK0_JEIDA BIT(2)
#define VAL_LVDS_LINK1_8_BIT    BIT(1)
#define VAL_LVDS_LINK0_8_BIT    BIT(0)
#define REG_LVDS_LINK0_LANE01_SEL   0x14
#define REG_LVDS_LINK0_LANE23_SEL   0x15
#define REG_LVDS_LINK0_LANECK_SEL   0x16
#define REG_LVDS_LINK0_PN_SWAP      0x17
#define REG_LVDS_LINK1_LANE01_SEL   0x18
#define REG_LVDS_LINK1_LANE23_SEL   0x19
#define REG_LVDS_LINK1_LANECK_SEL   0x1a
#define REG_LVDS_LINK1_PN_SWAP      0x1b
/* Misc registers */
#define REG_MISC_CFG                0x1e
#define VAL_MISC_CFG                0x46 /* I2C_TYPE, MIPI_XOR, LVDS_XOR, DSM_XOR, RST_FIFO_ADDR, VSW_MODE, HSW_MODE */
#define REG_SOFT_RESET              0x1f
#define REG_BIST_CFG                0x2a
#define VAL_DE_POL                  BIT(0)
#define REG_PLL_VCO_ISEL            0x51
/* Error registers*/
#define REG_ERR_STATUS0             0x80
#define REG_ERR_STATUS1             0x81
#define REG_ERR_CLR                 0x88
#define VAL_ERR_CLR_ALL             BIT(7)
#define REG_PWM_REFSEL                 0xD8


#define MODEL_GM8775C 0

struct gm8775c_ctx {
	struct device			*dev;
	struct regmap			*regmap;
	struct drm_panel		*panel;
	struct drm_panel_funcs	proxy_funcs;
	const struct drm_panel_funcs	*origin_funcs;
	struct display_timing	timing;
	bool				lvds_dual_link;
	bool				lvds_dual_link_even_odd_swap;
	int bus_format;
	int dsi_lanes;
	struct list_head list;
};


static const struct regmap_range gm8775c_rw_ranges[] = {
	regmap_reg_range(REG_PASS, REG_PWM_REFSEL),
};

static const struct regmap_access_table gm8775c_rw_table = {
	.yes_ranges = gm8775c_rw_ranges,
	.n_yes_ranges = ARRAY_SIZE(gm8775c_rw_ranges),
};

static const struct regmap_config gm8775c_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.rd_table = &gm8775c_rw_table,
	.wr_table = &gm8775c_rw_table,
	.volatile_table = &gm8775c_rw_table,
	.cache_type = REGCACHE_RBTREE,
	.max_register = REG_PWM_REFSEL,
};


static void gm8775c_configure_timings(struct gm8775c_ctx *ctx,
                 const struct display_timing *timing)
{
	/* Set display timings */
    regmap_write(ctx->regmap, REG_DISP_HACTIVE_LSB, VAL_DISP_HACTIVE_LSB(timing->hactive.typ));
    regmap_write(ctx->regmap, REG_DISP_VACTIVE_LSB, VAL_DISP_VACTIVE_LSB(timing->vactive.typ));
    regmap_write(ctx->regmap, REG_DISP_HVACTIVE_MSB, VAL_DISP_HVACTIVE_MSB(timing->hactive.typ, timing->vactive.typ));
    regmap_write(ctx->regmap, REG_DISP_HFRONT_PORCH, timing->hfront_porch.typ);
    regmap_write(ctx->regmap, REG_DISP_HSYNC_WIDTH, timing->hsync_len.typ);
    regmap_write(ctx->regmap, REG_DISP_HBACK_PORCH, timing->hback_porch.typ);
    regmap_write(ctx->regmap, REG_DISP_VFRONT_PORCH, timing->vfront_porch.typ);
    regmap_write(ctx->regmap, REG_DISP_VSYNC_WIDTH, timing->vsync_len.typ);
    regmap_write(ctx->regmap, REG_DISP_VBACK_PORCH, timing->vback_porch.typ);
}

static void gm8775c_configure_pll(struct gm8775c_ctx *ctx,
                 const struct display_timing *timing)
{
    u32 pll_ref_div = VAL_PLL_REF_DIV_2;
    u32 pll_post_div = VAL_PLL_POST_DIV_2;
    u32 pll_int = 18; // mode->clock / 1000; // Convert kHz to MHz

    regmap_write(ctx->regmap, REG_PLL_REF_SEL_DIV, VAL_PLL_REF_SEL_MIPI_CLK | pll_ref_div);
    regmap_write(ctx->regmap, REG_PLL_INT_LSB, pll_int & 0xff);
    regmap_write(ctx->regmap, REG_PLL_POST_DIV, pll_post_div);
}

static void gm8775c_configure_mipi(struct gm8775c_ctx *ctx)
{
	u32 mipi_cfg = VAL_MIPI_LANE_NUM(ctx->dsi_lanes);

	regmap_write(ctx->regmap, REG_MIPI_CFG, mipi_cfg);
	regmap_write(ctx->regmap, REG_MIPI_LANE_SEL, VAL_MIPI_LANE_IDENTICAL);
}

static void gm8775c_configure_lvds(struct gm8775c_ctx *ctx,
				    bool dual_link, bool format_jeida, bool format_24bbp)
{
	u32 lvds_cfg = 0;

	if (dual_link)
		lvds_cfg |= VAL_LVDS_DUAL_LINK;

	lvds_cfg |= VAL_LVDS_LINK0_ODD;
	if (format_jeida)
		lvds_cfg |= VAL_LVDS_LINK0_JEIDA | VAL_LVDS_LINK1_JEIDA ;
	if (format_24bbp)
		lvds_cfg |= VAL_LVDS_LINK0_8_BIT | VAL_LVDS_LINK1_8_BIT;

	regmap_write(ctx->regmap, REG_LVDS_CFG, lvds_cfg);

	regmap_write(ctx->regmap, REG_LVDS_LINK0_LANE01_SEL, 0x01);
	regmap_write(ctx->regmap, REG_LVDS_LINK0_LANE23_SEL, 0x23);
	regmap_write(ctx->regmap, REG_LVDS_LINK0_LANECK_SEL, 0x40);
	regmap_write(ctx->regmap, REG_LVDS_LINK0_PN_SWAP, 0x00);
	regmap_write(ctx->regmap, REG_LVDS_LINK1_LANE01_SEL, 0x01);
	regmap_write(ctx->regmap, REG_LVDS_LINK1_LANE23_SEL, 0x23);
	regmap_write(ctx->regmap, REG_LVDS_LINK1_LANECK_SEL, 0x40);
	regmap_write(ctx->regmap, REG_LVDS_LINK1_PN_SWAP, 0x00);
}

static void gm8775c_bridge_configure(struct gm8775c_ctx *ctx)
{

	bool lvds_format_24bpp;
	bool lvds_format_jeida;

	switch (ctx->bus_format) {
	case MEDIA_BUS_FMT_RGB666_1X7X3_SPWG:
		lvds_format_24bpp = false;
		lvds_format_jeida = true;
		break;
	case MEDIA_BUS_FMT_RGB888_1X7X4_JEIDA:
		lvds_format_24bpp = true;
		lvds_format_jeida = true;
		break;
	case MEDIA_BUS_FMT_RGB888_1X7X4_SPWG:
		lvds_format_24bpp = true;
		lvds_format_jeida = false;
		break;
	default:
		/*
		 * Some bridges still don't set the correct
		 * LVDS bus pixel format, use SPWG24 default
		 * format until those are fixed.
		 */
		lvds_format_24bpp = true;
		lvds_format_jeida = false;
		dev_warn(ctx->dev,
			 "Unsupported LVDS bus format 0x%04x, please check output bridge driver. Falling back to SPWG24.\n",
			 ctx->bus_format);
		break;
	}


    regmap_write(ctx->regmap, REG_PASS, 0xAA);

	regmap_write(ctx->regmap, REG_ID(0x48), 0x02);
	regmap_write(ctx->regmap, REG_ID(0xB6), 0x20);

	gm8775c_configure_timings(ctx, &ctx->timing);
	gm8775c_configure_pll(ctx, &ctx->timing);

	regmap_write(ctx->regmap, REG_RD_FIFO_DLY, 0x80);
	regmap_write(ctx->regmap, REG_MIN_HSYNC_WIDTH, 0x10);
	regmap_write(ctx->regmap, REG_MIN_VSYNC_WIDTH, 0x10);
	/* Configure MIPI DSI */
	gm8775c_configure_mipi(ctx);
	/* Configure LVDS */
	gm8775c_configure_lvds(ctx, ctx->lvds_dual_link,
			       lvds_format_jeida, lvds_format_24bpp);
	/* Clear all errors that got asserted during initialization. */

	regmap_write(ctx->regmap, REG_MISC_CFG, VAL_MISC_CFG);
	regmap_write(ctx->regmap, REG_PLL_VCO_ISEL, 0x20);
	regmap_write(ctx->regmap, REG_SOFT_RESET, 0x10);

	regmap_write(ctx->regmap,REG_BIST_CFG, VAL_DE_POL);

	/* Clear all error status */
	//regmap_write(ctx->regmap, REG_ERR_CLR, VAL_ERR_CLR_ALL);
}


static DEFINE_MUTEX(ctx_lock);
static LIST_HEAD(ctx_list);

static struct gm8775c_ctx *gm8775c_ctx_find(struct drm_panel *panel)
{
	struct gm8775c_ctx *ctx;

	mutex_lock(&ctx_lock);
	list_for_each_entry(ctx, &ctx_list, list) {
		if (ctx->panel == panel) {
			mutex_unlock(&ctx_lock);
			return ctx;
		}
	}
	mutex_unlock(&ctx_lock);

	return NULL;
}

static void gm8775c_ctx_add(struct gm8775c_ctx *ctx)
{
	mutex_lock(&ctx_lock);
	ctx->panel->funcs = &ctx->proxy_funcs;
	list_add_tail(&ctx->list, &ctx_list);
	mutex_unlock(&ctx_lock);
}

static void gm8775c_ctx_remove(struct gm8775c_ctx *ctx)
{
	mutex_lock(&ctx_lock);
	list_del(&ctx->list);
	/* Restore original panel functions */
	if (ctx->panel && ctx->panel->funcs == &ctx->proxy_funcs)
		ctx->panel->funcs = ctx->origin_funcs;
	mutex_unlock(&ctx_lock);
}

static int gm9775c_get_timings(struct gm8775c_ctx *ctx)
{

	/* Get the timing from the panel */
	if (ctx->panel->funcs->get_timings && ctx->panel->funcs->get_timings(ctx->panel, 1, &ctx->timing) == 1) 
		return 0;

	/* TODO: get timings from panel device node*/
	return -ENODATA;
}

static int gm8775c_prepare(struct drm_panel *panel)
{
	struct gm8775c_ctx *ctx = gm8775c_ctx_find(panel);
	int ret;
	if (!ctx) {
		dev_err(panel->dev, "Failed to find gm8775c context\n");
		return -ENODEV;
	}


	/* Call original panel prepare  */
	if (ctx->origin_funcs->prepare) {
		ret = ctx->origin_funcs->prepare(ctx->panel);
		if (ret) {
			dev_err(panel->dev, "Failed to prepare panel: %d\n", ret);
			return ret;
		}
	}

	gm8775c_bridge_configure(ctx);

	return 0;
}

#if 0
static void gm8775c_unprepare(struct drm_panel *panel)
{
	struct gm8775c_ctx *ctx = gm8775c_ctx_find(panel);
	if (!ctx) {
		dev_err(panel->dev, "Failed to find gm8775c context\n");
		return;
	}

	/* Call original panel unprepare */
	if (ctx->origin_funcs->unprepare)
		ctx->origin_funcs->unprepare(ctx->panel);

	regcache_mark_dirty(ctx->regmap);
}
#endif

static int gm8775c_panel_attach(struct gm8775c_ctx *ctx)
{
	struct device *dev = ctx->dev;
//	struct device_node *host_node;
//	struct device_node *endpoint;

	int ret;

	ret = gm9775c_get_timings(ctx);
	if (ret) {
		dev_err(dev, "Failed to get timing from panel: %d\n", ret);
		return ret;
	}
	gm8775c_bridge_configure(ctx);

	ctx->origin_funcs = ctx->panel->funcs;
	ctx->proxy_funcs = *(ctx->origin_funcs);
	ctx->proxy_funcs.prepare = gm8775c_prepare;
	gm8775c_ctx_add(ctx);

	return 0;
}

static int gm8775c_parse_dt(struct gm8775c_ctx *ctx)
{
	struct device *dev = ctx->dev;
	struct device_node *panel_node;
	struct drm_panel *panel;
    int ret;

	ctx->lvds_dual_link = true;
	ctx->lvds_dual_link_even_odd_swap = true;

	ctx->dsi_lanes = 4; // drm_of_get_data_lanes_count(endpoint, 1, 4);

	panel_node = of_parse_phandle(dev->of_node, "panel", 0);
	if (!panel_node) {
		dev_err(dev, "Failed to find panel node\n");
		return -ENODEV;
	}

	panel = of_drm_find_panel(panel_node);
	of_node_put(panel_node);
	if (IS_ERR(panel))
	{
		ret = PTR_ERR(panel);

		return dev_err_probe(dev, ret, "Failed to find panel\n");
	}
	ctx->panel = panel;
	/* Get lvds bus format*/
	ret = drm_of_lvds_get_data_mapping(dev->of_node);
	if (ret < 0) {
		dev_warn(dev, "Failed to get LVDS bus format\n");
		// Default to VESA 24 bbp format
		ret=MEDIA_BUS_FMT_RGB888_1X7X4_SPWG;
	}

	ctx->bus_format = ret;

	return 0;
}

static ssize_t gm8775c_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int val = 0, flag = 0;
    u8 i = 0, reg, num, value_w;
	unsigned int value_r;
    struct gm8775c_ctx *ctx = dev_get_drvdata(dev);
    val = simple_strtol(buf, NULL, 16);
    flag = (val >> 16) & 0xFF;
    if (flag)
    {
        reg = (val >> 8) & 0xFF;
        value_w = val & 0xFF;
        printk("\nWrite: start REG:0x%02x,val:0x%02x,count:0x%02x\n", reg, value_w, flag);
        while (flag--)
        {
            regmap_write(ctx->regmap,reg, value_w);
            printk("Write 0x%02x to REG:0x%02x\n", value_w, reg);
            reg++;
        }
    }
    else
    {
        reg = (val >> 8) & 0xFF;
        num = val & 0xff;
        printk("\nRead: start REG:0x%02x,count:0x%02x\n", reg, num);
        do
        {
            value_r = 0;
			regmap_read(ctx->regmap, reg, &value_r);
            printk("REG[0x%02x]: 0x%02x; ", reg, value_r);
            reg++;
            i++;
            if ((i == num) || (i % 4 == 0))
                printk("\n");
        } while (i < num);
    }
    return count;
}

static ssize_t gm8775c_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    printk("echo flag|reg|val > gm8775c\n");
    printk("eg read star addres=0x06,count 0x10:echo 0610 >gm8775c\n");
    printk("eg write star addres=0x90,value=0x3c,count=4:echo 4903c >gm8775c\n");
    return 0;
}

static DEVICE_ATTR(gm8775c, 0644, gm8775c_show, gm8775c_store);

static struct attribute *egm8775c_debug_attrs[] = {
    &dev_attr_gm8775c.attr,
    NULL,
};

static struct attribute_group gm8775c_debug_attr_group = {
    .name = "gm8775c_debug",
    .attrs = egm8775c_debug_attrs,
};

static int gm8775c_probe(struct i2c_client *client,
			   const struct i2c_device_id *id)
{
	struct device *dev = &client->dev;
	struct gm8775c_ctx *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->dev = dev;
	INIT_LIST_HEAD(&ctx->list);

	ret = gm8775c_parse_dt(ctx);
	if (ret)
		return ret;

	ctx->regmap = devm_regmap_init_i2c(client, &gm8775c_regmap_config);
	if (IS_ERR(ctx->regmap))
		return dev_err_probe(dev, PTR_ERR(ctx->regmap), "failed to get regmap\n");

	dev_set_drvdata(dev, ctx);
	i2c_set_clientdata(client, ctx);

	ret = devm_regulator_get_enable_optional(dev, "vcc");
	if (ret < 0 && ret != -ENODEV) {
		dev_err(dev, "Failed to get vcc regulator: %d\n", ret);
		return ret;
	}

	ret = gm8775c_panel_attach(ctx);
	if (ret) {
		dev_err(dev, "failed to attach to panel: %d\n", ret);
		return ret;
	}

	ret = sysfs_create_group(&client->dev.kobj, &gm8775c_debug_attr_group);
    if (ret)
    {
        dev_err(dev,"failed to create attr group\n");
    }
	dev_info(dev, "GM8775C DSI to LVDS bridge probed successfully\n");
	return 0;

}

static void gm8775c_remove(struct i2c_client *client)
{
	struct gm8775c_ctx *ctx = i2c_get_clientdata(client);

	gm8775c_ctx_remove(ctx);
	sysfs_remove_group(&client->dev.kobj, &gm8775c_debug_attr_group);

}


static struct i2c_device_id gm8775c_id[] = {
	{ "GM8775C_MTL", MODEL_GM8775C },
	{},
};
MODULE_DEVICE_TABLE(i2c, gm8775c_id);

static const struct of_device_id gm8775c_match_table[] = {
	{ .compatible = "bridge,gm8775c", .data = (void *)MODEL_GM8775C },
	{},
};
MODULE_DEVICE_TABLE(of, gm8775c_match_table);


static struct i2c_driver gm8775c_driver = {
	.probe = gm8775c_probe,
	.remove = gm8775c_remove,
	.id_table = gm8775c_id,
	.driver = {
		.name = "gm8775c",
		.of_match_table = gm8775c_match_table,
	},
};
module_i2c_driver(gm8775c_driver);

MODULE_AUTHOR("Konstantin Evseenko <konstatnin@it-screen.net>");
MODULE_DESCRIPTION("GM8775C DSI to LVDS bridge driver");
MODULE_LICENSE("GPL v2");