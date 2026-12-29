// SPDX-License-Identifier: GPL-2.0
// T811M 8.4" BOE TV084WUMS0, HX83102E. LK hands over an active panel.
// GPIO 152 is shared with the touch controller, owned by SPI.
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/gpio.h>
#include <drm/drm_panel.h>
#include <drm/drm_modes.h>
#include <drm/drm_connector.h>
#include <drm/drm_mipi_dsi.h>
#define CONFIG_MTK_PANEL_EXT
#include <drivers/gpu/drm/mediatek/mediatek_v2/mtk_panel_ext.h>

enum rail { VDD, POS, NEG, RST, BIAS, N };
static const char * const pins[] = {"gpio_lcm_1v8","gpio_bias_pos","gpio_bias_neg",
				    "gpio_lcm_rst","gpio_bias_en"};
struct boe {
	struct drm_panel panel;
	struct gpio_desc *pin[N];
	bool ready, on;
};
#define to_boe(p) container_of(p,struct boe,panel)
static const struct { u8 delay, len, data[64]; } commands[] = {
#include "sequence.h"
};
static void power_down(struct boe *b)
{
	int i;
	static const int seq[]={RST,NEG,POS,BIAS,VDD};
	for (i=0;i<ARRAY_SIZE(seq);i++) {
		gpiod_direction_output(b->pin[seq[i]],0);
		usleep_range(5000,5500);
	}
	msleep(5);
	b->ready=false;
}
static int prepare(struct drm_panel *p)
{
	struct boe *b=to_boe(p);
	int i,rc;
	if (b->ready) return 0;
	#define SET(which,value,ms) do { rc=gpiod_direction_output(b->pin[which],value); \
	if (rc) goto failed; usleep_range(ms*1000,ms*1000+500); } while(0)
	SET(VDD,1,20); SET(POS,1,2); SET(NEG,1,20);
	SET(RST,1,10); SET(RST,0,2); SET(RST,1,5);
	for (i=0;i<ARRAY_SIZE(commands);i++) {
		if (commands[i].delay) { msleep(commands[i].data[0]); continue; }
		rc=mipi_dsi_dcs_write_buffer(to_mipi_dsi_device(p->dev),commands[i].data,commands[i].len);
		if (rc<0) goto failed;
	}
	mtk_panel_tch_rst(p);
	SET(BIAS,1,1);
	b->ready=true;
	return 0;
failed:
	power_down(b);
	return rc;
}
static int unprepare(struct drm_panel *p)
{
	struct mipi_dsi_device *dsi=to_mipi_dsi_device(p->dev);
	if (!to_boe(p)->ready) return 0;
	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;
	mipi_dsi_dcs_set_display_off(dsi);
	mipi_dsi_dcs_enter_sleep_mode(dsi);
	dsi->mode_flags |= MIPI_DSI_MODE_LPM;
	usleep_range(1000,1500);
	power_down(to_boe(p));
	return 0;
}
static int enable(struct drm_panel *p)
{
	if (!to_boe(p)->on) msleep(130);
	to_boe(p)->on=true;
	return 0;
}
static int disable(struct drm_panel *p) { to_boe(p)->on=false; return 0; }
static const struct drm_display_mode mode={
	.clock=159674,.hdisplay=1200,.hsync_start=1304,.hsync_end=1314,.htotal=1324,
	.vdisplay=1920,.vsync_start=1988,.vsync_end=1992,.vtotal=2010,
	.type=DRM_MODE_TYPE_DRIVER|DRM_MODE_TYPE_PREFERRED,
};
static int modes(struct drm_panel *p,struct drm_connector *c)
{
	struct drm_display_mode *m=drm_mode_duplicate(c->dev,&mode);
	if (!m) return -ENOMEM;
	drm_mode_set_name(m);
	drm_mode_probed_add(c,m);
	c->display_info.width_mm=113;
	c->display_info.height_mm=181;
	c->display_info.bpc=8;
	return 1;
}
static const struct drm_panel_funcs funcs={
	.prepare=prepare,.unprepare=unprepare,.enable=enable,.disable=disable,.get_modes=modes
};
static struct mtk_panel_params params={.pll_clk=500,.data_rate=1000};
static struct mtk_panel_funcs ext;
/* The T811M bootloader drives all five active-high rails. Claim
 * their legacy, nonstandard DT properties without toggling the outputs. */
static void free_panel_pin(void *arg)
{
	gpio_free(desc_to_gpio(arg));
}
static struct gpio_desc *claim_panel_pin(struct device *dev,
	struct device_node *node, const char *property)
{
	int gpio = of_get_named_gpio(node, property, 0);
	struct gpio_desc *desc;
	int rc;

	if (gpio < 0) return ERR_PTR(gpio);
	desc = gpio_to_desc(gpio);
	if (!desc) return ERR_PTR(-ENODEV);
	rc = gpio_request(gpio, property);
	if (rc) return ERR_PTR(rc);
	rc = devm_add_action_or_reset(dev, free_panel_pin, desc);
	return rc ? ERR_PTR(rc) : desc;
}
static int bind_panel(struct mipi_dsi_device *d)
{
	struct device *dev=&d->dev;
	struct device_node *node;
	struct boe *b=devm_kzalloc(dev,sizeof(*b),GFP_KERNEL);
	int i,rc;
	if (!b) return -ENOMEM;
	node=of_find_node_by_path("/cust_gpios@0");
	if (!node) return -ENODEV;
	for(i=0;i<N;i++) {
		b->pin[i]=claim_panel_pin(dev,node,pins[i]);
		if (IS_ERR(b->pin[i])) {
			of_node_put(node);
			return dev_err_probe(dev,PTR_ERR(b->pin[i]),"%s\n",pins[i]);
		}
	}
	of_node_put(node);
	mipi_dsi_set_drvdata(d,b);
	d->lanes=4;
	d->format=MIPI_DSI_FMT_RGB888;
	d->mode_flags=MIPI_DSI_MODE_VIDEO|MIPI_DSI_MODE_VIDEO_BURST|MIPI_DSI_MODE_LPM;
	b->ready=b->on=true;
	drm_panel_init(&b->panel,dev,&funcs,DRM_MODE_CONNECTOR_DSI);
	/* LK left the panel running. Sync DRM state without toggling rails. */
	drm_panel_prepare(&b->panel);
	drm_panel_enable(&b->panel);
	drm_panel_add(&b->panel);
	rc=mipi_dsi_attach(d);
	if (rc) goto fail;
	mtk_panel_tch_handle_reg(&b->panel);
	rc=mtk_panel_ext_create(dev,&params,&ext,&b->panel);
	if (!rc) { dev_info(dev,"T811M HX83102E 1200x1920 attached\n"); return 0; }
	mipi_dsi_detach(d);
fail:
	drm_panel_remove(&b->panel);
	return rc;
}
static void unbind_panel(struct mipi_dsi_device *d)
{
	struct boe *b=mipi_dsi_get_drvdata(d);
	struct mtk_panel_ctx *ctx=find_panel_ctx(&b->panel);
	mipi_dsi_detach(d);
	drm_panel_remove(&b->panel);
	if (ctx) { mtk_panel_detach(ctx); mtk_panel_remove(ctx); }
}
static const struct of_device_id match[]={ {.compatible="wb,drm_lcm"},{} };
MODULE_DEVICE_TABLE(of,match);
static struct mipi_dsi_driver boe_driver={
	.driver={.name="t811m-boe",.of_match_table=match},
	.probe=bind_panel,.remove=unbind_panel,
};
module_mipi_dsi_driver(boe_driver);
MODULE_LICENSE("GPL");
