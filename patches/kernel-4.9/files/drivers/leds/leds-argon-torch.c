// SPDX-License-Identifier: GPL-2.0-only
/* Nokia 8110 4G rear SY7807 LED in continuous torch mode. */

#include <linux/clk.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/pinctrl/consumer.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#define ARGON_TORCH_RATE 150000

struct argon_torch {
	struct led_classdev led;
	struct clk *source;
	struct clk *gate;
	struct pinctrl *pins;
	struct pinctrl_state *off;
	struct pinctrl_state *on;
	struct mutex lock;
	bool enabled;
};

static int argon_torch_set(struct led_classdev *led, enum led_brightness value)
{
	struct argon_torch *torch = container_of(led, struct argon_torch, led);
	bool enable = value != LED_OFF;
	int ret = 0;

	mutex_lock(&torch->lock);
	if (torch->enabled == enable)
		goto out;

	if (!enable) {
		ret = pinctrl_select_state(torch->pins, torch->off);
		clk_disable_unprepare(torch->gate);
		torch->enabled = false;
		goto out;
	}

	ret = clk_set_rate(torch->source, ARGON_TORCH_RATE);
	if (ret)
		goto out;
	if (clk_get_rate(torch->source) != ARGON_TORCH_RATE) {
		ret = -ERANGE;
		goto out;
	}
	ret = clk_prepare_enable(torch->gate);
	if (ret)
		goto out;
	ret = pinctrl_select_state(torch->pins, torch->on);
	if (ret)
		clk_disable_unprepare(torch->gate);
	else
		torch->enabled = true;
out:
	mutex_unlock(&torch->lock);
	return ret;
}

static enum led_brightness argon_torch_get(struct led_classdev *led)
{
	struct argon_torch *torch = container_of(led, struct argon_torch, led);

	return READ_ONCE(torch->enabled) ? 1 : LED_OFF;
}

static int argon_torch_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct argon_torch *torch;
	int ret;

	torch = devm_kzalloc(dev, sizeof(*torch), GFP_KERNEL);
	if (!torch)
		return -ENOMEM;
	torch->source = devm_clk_get(dev, "source");
	if (IS_ERR(torch->source))
		return PTR_ERR(torch->source);
	torch->gate = devm_clk_get(dev, "gate");
	if (IS_ERR(torch->gate))
		return PTR_ERR(torch->gate);
	torch->pins = devm_pinctrl_get(dev);
	if (IS_ERR(torch->pins))
		return PTR_ERR(torch->pins);
	torch->off = pinctrl_lookup_state(torch->pins, PINCTRL_STATE_DEFAULT);
	if (IS_ERR(torch->off))
		return PTR_ERR(torch->off);
	torch->on = pinctrl_lookup_state(torch->pins, "torch");
	if (IS_ERR(torch->on))
		return PTR_ERR(torch->on);
	ret = pinctrl_select_state(torch->pins, torch->off);
	if (ret)
		return ret;

	mutex_init(&torch->lock);
	torch->led.name = "flashlight";
	torch->led.max_brightness = 1;
	torch->led.flags = LED_CORE_SUSPENDRESUME;
	torch->led.brightness_get = argon_torch_get;
	torch->led.brightness_set_blocking = argon_torch_set;
	platform_set_drvdata(pdev, torch);
	return devm_led_classdev_register(dev, &torch->led);
}

static void argon_torch_shutdown(struct platform_device *pdev)
{
	struct argon_torch *torch = platform_get_drvdata(pdev);

	argon_torch_set(&torch->led, LED_OFF);
}

static const struct of_device_id argon_torch_match[] = {
	{ .compatible = "nokia,argon-torch" },
	{ }
};
MODULE_DEVICE_TABLE(of, argon_torch_match);

static struct platform_driver argon_torch_driver = {
	.probe = argon_torch_probe,
	.shutdown = argon_torch_shutdown,
	.driver = {
		.name = "argon-torch",
		.of_match_table = argon_torch_match,
	},
};
module_platform_driver(argon_torch_driver);

MODULE_DESCRIPTION("Nokia 8110 4G rear torch");
MODULE_LICENSE("GPL v2");
