// SPDX-License-Identifier: GPL-2.0-only
/* Read the PM8909 battery and charger state on the Nokia 8110 4G. */

#include <linux/batterydata-lib.h>
#include <linux/bitops.h>
#include <linux/extcon.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of_batterydata.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/qpnp/qpnp-adc.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

#define PM8909_CHG_STATUS	0x1009
#define PM8909_CHG_ON		BIT(0)
#define PM8909_BATT_PRES_STATUS	0x1208
#define PM8909_BATT_PRESENT	BIT(7)
#define PM8909_BATT_TEMP_STATUS	0x1209
#define PM8909_BATT_TEMP_OK	BIT(7)
#define PM8909_BATT_TEMP_HOT	BIT(6)
#define PM8909_USB_INT_RT_STS	0x1310
#define PM8909_USB_IN_VALID	BIT(1)

#define ARGON_BATT_POLL_MS		30000
#define ARGON_BATT_IRQ_DEBOUNCE_MS	100

static const unsigned int argon_battery_extcon_cables[] = {
	EXTCON_USB,
	EXTCON_USB_HOST,
	EXTCON_NONE,
};

struct argon_battery {
	struct device *dev;
	struct qpnp_vadc_chip *vadc;
	struct regmap *regmap;
	struct power_supply *batt_psy;
	struct power_supply *usb_psy;
	struct extcon_dev *extcon;
	struct delayed_work poll_work;
	struct bms_battery_data profile;
	struct pc_temp_ocv_lut ocv;
	int wake_irqs[2];
	int wake_irq_count;
	int last_usb_online;
	int last_chg_on;
	int last_capacity;
};

static int argon_read_bit(struct argon_battery *battery, unsigned int reg,
			  unsigned int mask)
{
	unsigned int value;
	int ret = regmap_read(battery->regmap, reg, &value);

	return ret < 0 ? ret : !!(value & mask);
}

static int argon_battery_read_capacity(struct argon_battery *battery)
{
	struct qpnp_vadc_result sample;
	int ret, temperature;

	ret = qpnp_vadc_read(battery->vadc, LR_MUX1_BATT_THERM, &sample);
	if (ret)
		return ret;
	temperature = sample.physical;
	ret = qpnp_vadc_read(battery->vadc, VBAT_SNS, &sample);
	if (ret)
		return ret;
	if (sample.physical < 2500000 || sample.physical > 4800000)
		return -ENODATA;
	/* Estimate state of charge from voltage and the stock pack curve. */
	return interpolate_pc_bms(&battery->ocv, temperature,
				  (int)sample.physical / 1000);
}

static void argon_battery_poll_work(struct work_struct *work)
{
	struct argon_battery *battery = container_of(work, struct argon_battery,
						     poll_work.work);
	int usb_online, chg_on, capacity;
	bool usb_changed = false;
	bool batt_changed = false;

	usb_online = argon_read_bit(battery, PM8909_USB_INT_RT_STS,
				    PM8909_USB_IN_VALID);
	chg_on = argon_read_bit(battery, PM8909_CHG_STATUS, PM8909_CHG_ON);
	capacity = argon_battery_read_capacity(battery);

	if (usb_online >= 0 && usb_online != battery->last_usb_online) {
		battery->last_usb_online = usb_online;
		usb_changed = true;
		batt_changed = true;
		if (battery->extcon)
			extcon_set_state_sync(battery->extcon, EXTCON_USB,
					      usb_online > 0);
	}
	if (chg_on >= 0 && chg_on != battery->last_chg_on) {
		battery->last_chg_on = chg_on;
		batt_changed = true;
	}
	if (capacity >= 0 && capacity != battery->last_capacity) {
		battery->last_capacity = capacity;
		batt_changed = true;
	}

	if (usb_changed && battery->usb_psy)
		power_supply_changed(battery->usb_psy);
	if (batt_changed && battery->batt_psy)
		power_supply_changed(battery->batt_psy);

	schedule_delayed_work(&battery->poll_work,
			      msecs_to_jiffies(ARGON_BATT_POLL_MS));
}

static irqreturn_t argon_battery_irq(int irq, void *data)
{
	struct argon_battery *battery = data;

	mod_delayed_work(system_wq, &battery->poll_work,
			 msecs_to_jiffies(ARGON_BATT_IRQ_DEBOUNCE_MS));
	return IRQ_HANDLED;
}

static enum power_supply_property argon_battery_properties[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_TECHNOLOGY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN,
};

static int argon_battery_get(struct power_supply *supply,
			     enum power_supply_property property,
			     union power_supply_propval *value)
{
	struct argon_battery *battery = power_supply_get_drvdata(supply);
	struct qpnp_vadc_result sample;
	unsigned int health;
	int ret;

	switch (property) {
	case POWER_SUPPLY_PROP_STATUS:
		ret = argon_read_bit(battery, PM8909_USB_INT_RT_STS,
				     PM8909_USB_IN_VALID);
		if (ret < 0)
			return ret;
		value->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		if (!ret)
			return 0;
		ret = argon_read_bit(battery, PM8909_CHG_STATUS, PM8909_CHG_ON);
		if (ret < 0)
			return ret;
		if (ret) {
			value->intval = POWER_SUPPLY_STATUS_CHARGING;
			return 0;
		}
		ret = argon_battery_read_capacity(battery);
		value->intval = (ret >= 100) ? POWER_SUPPLY_STATUS_FULL :
					       POWER_SUPPLY_STATUS_NOT_CHARGING;
		return 0;
	case POWER_SUPPLY_PROP_HEALTH:
		ret = regmap_read(battery->regmap, PM8909_BATT_TEMP_STATUS,
				  &health);
		if (ret)
			return ret;
		if (health & PM8909_BATT_TEMP_HOT)
			value->intval = POWER_SUPPLY_HEALTH_OVERHEAT;
		else if (!(health & PM8909_BATT_TEMP_OK))
			value->intval = POWER_SUPPLY_HEALTH_COLD;
		else
			value->intval = POWER_SUPPLY_HEALTH_GOOD;
		return 0;
	case POWER_SUPPLY_PROP_PRESENT:
		ret = argon_read_bit(battery, PM8909_BATT_PRES_STATUS,
				     PM8909_BATT_PRESENT);
		break;
	case POWER_SUPPLY_PROP_TECHNOLOGY:
		ret = POWER_SUPPLY_TECHNOLOGY_LION;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		ret = qpnp_vadc_read(battery->vadc, VBAT_SNS, &sample);
		if (!ret)
			ret = sample.physical;
		break;
	case POWER_SUPPLY_PROP_TEMP:
		ret = qpnp_vadc_read(battery->vadc, LR_MUX1_BATT_THERM, &sample);
		if (ret)
			return ret;
		value->intval = sample.physical;
		return 0;
	case POWER_SUPPLY_PROP_CAPACITY:
		ret = argon_battery_read_capacity(battery);
		break;
	case POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN:
		ret = battery->profile.fcc * 1000;
		break;
	default:
		return -EINVAL;
	}

	if (ret < 0)
		return ret;
	value->intval = ret;
	return 0;
}

static enum power_supply_property argon_usb_properties[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_REAL_TYPE,
};

static int argon_usb_get(struct power_supply *supply,
			 enum power_supply_property property,
			 union power_supply_propval *value)
{
	struct argon_battery *battery = power_supply_get_drvdata(supply);
	int ret;

	ret = argon_read_bit(battery, PM8909_USB_INT_RT_STS, PM8909_USB_IN_VALID);
	if (ret < 0)
		return ret;

	switch (property) {
	case POWER_SUPPLY_PROP_ONLINE:
	case POWER_SUPPLY_PROP_PRESENT:
		value->intval = ret;
		return 0;
	case POWER_SUPPLY_PROP_REAL_TYPE:
		value->intval = ret ? POWER_SUPPLY_TYPE_USB :
				      POWER_SUPPLY_TYPE_UNKNOWN;
		return 0;
	default:
		return -EINVAL;
	}
}

static const struct power_supply_desc argon_battery_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = argon_battery_properties,
	.num_properties = ARRAY_SIZE(argon_battery_properties),
	.get_property = argon_battery_get,
};

static const struct power_supply_desc argon_usb_desc = {
	.name = "usb",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = argon_usb_properties,
	.num_properties = ARRAY_SIZE(argon_usb_properties),
	.get_property = argon_usb_get,
};

static const char *const argon_battery_irqs[] = {
	"usbin-valid",
	"chg-gone",
	"fast-chg-on",
	"chg-done",
};

static int argon_battery_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct power_supply_config config = {};
	struct argon_battery *battery;
	struct device_node *profile;
	struct qpnp_vadc_result id;
	int i, irq, usb_online, ret;

	battery = devm_kzalloc(dev, sizeof(*battery), GFP_KERNEL);
	if (!battery)
		return -ENOMEM;
	battery->dev = dev;
	battery->last_usb_online = -1;
	battery->last_chg_on = -1;
	battery->last_capacity = -1;
	battery->regmap = dev_get_regmap(dev->parent, NULL);
	if (!battery->regmap)
		return -EPROBE_DEFER;
	battery->vadc = qpnp_get_vadc(dev, "battery");
	if (IS_ERR(battery->vadc))
		return PTR_ERR(battery->vadc);

	ret = qpnp_vadc_read(battery->vadc, LR_MUX2_BAT_ID, &id);
	if (ret)
		return ret;
	profile = of_parse_phandle(dev->of_node, "qcom,battery-data", 0);
	if (!profile)
		return -EINVAL;
	battery->profile.pc_temp_ocv_lut = &battery->ocv;
	ret = of_batterydata_read_data(profile, &battery->profile, id.physical);
	of_node_put(profile);
	if (ret)
		return ret;
	if (!battery->ocv.rows || !battery->ocv.cols)
		return -EINVAL;

	battery->extcon = devm_extcon_dev_allocate(dev,
						   argon_battery_extcon_cables);
	if (IS_ERR(battery->extcon))
		return PTR_ERR(battery->extcon);
	ret = devm_extcon_dev_register(dev, battery->extcon);
	if (ret)
		return ret;

	usb_online = argon_read_bit(battery, PM8909_USB_INT_RT_STS,
				    PM8909_USB_IN_VALID);
	if (usb_online >= 0) {
		battery->last_usb_online = usb_online;
		extcon_set_state_sync(battery->extcon, EXTCON_USB,
				      usb_online > 0);
		extcon_set_state_sync(battery->extcon, EXTCON_USB_HOST, false);
	}

	INIT_DELAYED_WORK(&battery->poll_work, argon_battery_poll_work);
	platform_set_drvdata(pdev, battery);

	config.drv_data = battery;
	battery->batt_psy = devm_power_supply_register(dev, &argon_battery_desc,
						       &config);
	if (IS_ERR(battery->batt_psy))
		return PTR_ERR(battery->batt_psy);
	battery->usb_psy = devm_power_supply_register(dev, &argon_usb_desc,
						      &config);
	if (IS_ERR(battery->usb_psy))
		return PTR_ERR(battery->usb_psy);

	for (i = 0; i < ARRAY_SIZE(argon_battery_irqs); i++) {
		irq = platform_get_irq_byname(pdev, argon_battery_irqs[i]);
		if (irq < 0)
			continue;
		ret = devm_request_threaded_irq(dev, irq, NULL,
						argon_battery_irq,
						IRQF_ONESHOT,
						argon_battery_irqs[i], battery);
		if (ret) {
			dev_warn(dev, "failed to request irq %s (%d): %d\n",
				 argon_battery_irqs[i], irq, ret);
			continue;
		}
		if (i < 2 && enable_irq_wake(irq) == 0)
			battery->wake_irqs[battery->wake_irq_count++] = irq;
	}

	/* Notify msm_otg immediately so it binds extcon and sees initial VBUS. */
	power_supply_changed(battery->usb_psy);
	schedule_delayed_work(&battery->poll_work, msecs_to_jiffies(1000));
	dev_info(dev, "using %s battery profile (%d kOhm), usb_online=%d\n",
		 battery->profile.battery_type, battery->profile.batt_id_kohm,
		 usb_online);
	return 0;
}

static int argon_battery_remove(struct platform_device *pdev)
{
	struct argon_battery *battery = platform_get_drvdata(pdev);
	int i;

	for (i = 0; i < battery->wake_irq_count; i++)
		disable_irq_wake(battery->wake_irqs[i]);
	cancel_delayed_work_sync(&battery->poll_work);
	return 0;
}

static const struct of_device_id argon_battery_of_match[] = {
	{ .compatible = "nokia,argon-battery-monitor" },
	{ }
};
MODULE_DEVICE_TABLE(of, argon_battery_of_match);

static struct platform_driver argon_battery_driver = {
	.probe = argon_battery_probe,
	.remove = argon_battery_remove,
	.driver = {
		.name = "argon-battery",
		.of_match_table = argon_battery_of_match,
	},
};
module_platform_driver(argon_battery_driver);

MODULE_DESCRIPTION("Nokia 8110 4G PM8909 battery monitor");
MODULE_LICENSE("GPL v2");
