// SPDX-License-Identifier: GPL-2.0-only
/* Read the PM8909 battery and charger state on the Nokia 8110 4G. */

#include <linux/batterydata-lib.h>
#include <linux/bitops.h>
#include <linux/module.h>
#include <linux/of_batterydata.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/qpnp/qpnp-adc.h>
#include <linux/regmap.h>
#include <linux/slab.h>

#define PM8909_CHG_STATUS	0x1009
#define PM8909_CHG_ON		BIT(0)
#define PM8909_BATT_PRES_STATUS	0x1208
#define PM8909_BATT_PRESENT	BIT(7)
#define PM8909_BATT_TEMP_STATUS	0x1209
#define PM8909_BATT_TEMP_OK	BIT(7)
#define PM8909_BATT_TEMP_HOT	BIT(6)
#define PM8909_USB_INT_RT_STS	0x1310
#define PM8909_USB_IN_VALID	BIT(1)

struct argon_battery {
	struct qpnp_vadc_chip *vadc;
	struct regmap *regmap;
	struct bms_battery_data profile;
	struct pc_temp_ocv_lut ocv;
};

static int argon_read_bit(struct argon_battery *battery, unsigned int reg,
			  unsigned int mask)
{
	unsigned int value;
	int ret = regmap_read(battery->regmap, reg, &value);

	return ret < 0 ? ret : !!(value & mask);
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
	int ret, temperature;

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
		value->intval = ret ? POWER_SUPPLY_STATUS_CHARGING :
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
		ret = interpolate_pc_bms(&battery->ocv, temperature,
					 (int)sample.physical / 1000);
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
};

static int argon_usb_get(struct power_supply *supply,
			 enum power_supply_property property,
			 union power_supply_propval *value)
{
	struct argon_battery *battery = power_supply_get_drvdata(supply);
	int ret;

	if (property != POWER_SUPPLY_PROP_ONLINE)
		return -EINVAL;
	ret = argon_read_bit(battery, PM8909_USB_INT_RT_STS, PM8909_USB_IN_VALID);
	if (ret < 0)
		return ret;
	value->intval = ret;
	return 0;
}

static const struct power_supply_desc argon_battery_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = argon_battery_properties,
	.num_properties = ARRAY_SIZE(argon_battery_properties),
	.get_property = argon_battery_get,
};

static const struct power_supply_desc argon_usb_desc = {
	.name = "argon-usb",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = argon_usb_properties,
	.num_properties = ARRAY_SIZE(argon_usb_properties),
	.get_property = argon_usb_get,
};

static int argon_battery_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct power_supply_config config = {};
	struct argon_battery *battery;
	struct device_node *profile;
	struct power_supply *supply;
	struct qpnp_vadc_result id;
	int ret;

	battery = devm_kzalloc(dev, sizeof(*battery), GFP_KERNEL);
	if (!battery)
		return -ENOMEM;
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

	config.drv_data = battery;
	supply = devm_power_supply_register(dev, &argon_battery_desc, &config);
	if (IS_ERR(supply))
		return PTR_ERR(supply);
	supply = devm_power_supply_register(dev, &argon_usb_desc, &config);
	if (IS_ERR(supply))
		return PTR_ERR(supply);
	dev_info(dev, "using %s battery profile (%d kOhm)\n",
		 battery->profile.battery_type, battery->profile.batt_id_kohm);
	return 0;
}

static const struct of_device_id argon_battery_of_match[] = {
	{ .compatible = "nokia,argon-battery-monitor" },
	{ }
};
MODULE_DEVICE_TABLE(of, argon_battery_of_match);

static struct platform_driver argon_battery_driver = {
	.probe = argon_battery_probe,
	.driver = {
		.name = "argon-battery",
		.of_match_table = argon_battery_of_match,
	},
};
module_platform_driver(argon_battery_driver);

MODULE_DESCRIPTION("Nokia 8110 4G PM8909 battery monitor");
MODULE_LICENSE("GPL v2");
