// SPDX-License-Identifier: GPL-2.0-only
/* PM8909 linear charger control and smoothed battery gauge for Nokia 8110 4G. */

#include <linux/batterydata-lib.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/extcon.h>
#include <linux/interrupt.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of_batterydata.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/power_supply.h>
#include <linux/qpnp/qpnp-adc.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/timekeeping.h>
#include <linux/workqueue.h>

/* PM8909 LBC peripheral bases */
#define PM8909_CHG_BASE			0x1000
#define PM8909_BATT_BASE		0x1200
#define PM8909_USB_BASE			0x1300
#define PM8909_MISC_BASE		0x1600

/* CHG registers (0x1000) */
#define PM8909_CHG_STATUS		0x1009
#define PM8909_CHG_ON			BIT(0)
#define PM8909_CHG_VDD_MAX		0x1040
#define PM8909_CHG_VDD_SAFE		0x1041
#define PM8909_CHG_IBAT_MAX		0x1044
#define PM8909_CHG_IBAT_SAFE		0x1045
#define PM8909_CHG_VIN_MIN		0x1047
#define PM8909_CHG_CTRL			0x1049
#define PM8909_CHG_ENABLE		BIT(7)
#define PM8909_CHG_FORCE_BATT_ON	BIT(0)
#define PM8909_CHG_EN_MASK		(PM8909_CHG_ENABLE | PM8909_CHG_FORCE_BATT_ON)
#define PM8909_CHG_FAILED		0x104A
#define PM8909_CHG_FAILED_BIT		BIT(7)
#define PM8909_CHG_IBATTERM_EN		0x105B
#define PM8909_CHG_IBATTERM_EN_BIT	BIT(3)
#define PM8909_CHG_TCHG_MAX_EN		0x1060
#define PM8909_CHG_TCHG_MAX_EN_BIT	BIT(7)
#define PM8909_CHG_TCHG_MAX		0x1061
#define PM8909_CHG_TCHG_MAX_MASK	0x7F
#define PM8909_CHG_WDOG_EN		0x1065
#define PM8909_CHG_SEC_ACCESS		0x10D0
#define PM8909_CHG_COMP_OVR1		0x10EE
#define PM8909_CHG_VBAT_DET_OVR_MASK	0x03
#define PM8909_CHG_OVERRIDE_0		0x02

/* BATT_IF registers (0x1200) */
#define PM8909_BATT_PRES_STATUS		0x1208
#define PM8909_BATT_PRESENT		BIT(7)
#define PM8909_BATT_TEMP_STATUS		0x1209
#define PM8909_BATT_TEMP_OK		BIT(7)
#define PM8909_BATT_TEMP_HOT		BIT(6)

/* USB_CHGPTH registers (0x1300) */
#define PM8909_USB_INT_RT_STS		0x1310
#define PM8909_USB_IN_VALID		BIT(1)
#define PM8909_USB_ENUM_T_STOP		0x134E

/* MISC registers (0x1600) */
#define PM8909_MISC_BOOT_DONE		0x1642
#define PM8909_MISC_BOOT_DONE_BIT	BIT(7)

#define PM8909_SEC_UNLOCK_VAL		0xA5

/* LBC register conversion limits (from qpnp-linear-charger) */
#define LBC_VBAT_MIN_MV			4000
#define LBC_VBAT_MAX_MV			4775
#define LBC_VBAT_STEP_MV		25
#define LBC_VINMIN_MIN_MV		4200
#define LBC_VINMIN_MAX_MV		5037
#define LBC_VINMIN_STEP_MV		27
#define LBC_IBAT_MIN_MA			90
#define LBC_IBAT_MAX_MA			1440
#define LBC_IBAT_STEP_MA		90

/* Safe charging defaults for Nokia 8110 4G FIH1500/FIH1540 (4.40V 1500mAh) */
#define ARGON_VDD_MAX_MV		4400
#define ARGON_VDD_SAFE_MV		4400
#define ARGON_VDD_JEITA_MV		4100
#define ARGON_VIN_MIN_MV		4308
#define ARGON_IBAT_MAX_MA		540
#define ARGON_IBAT_SAFE_MA		720
#define ARGON_IBAT_JEITA_MA		360
#define ARGON_TCHG_MAX_MINS		240
#define ARGON_TEMP_COOL_DECIC		100	/* 10.0 C */
#define ARGON_TEMP_WARM_DECIC		450	/* 45.0 C */
#define ARGON_RECHARGE_SOC		97
#define ARGON_RECHARGE_MV		4280
#define ARGON_FULL_OCV_MV		4355
#define ARGON_FULL_DELTA_MV		55
#define ARGON_OCV_PROBE_MIN_UV		3500000
#define ARGON_CUTOFF_UV			3400000

/* Polling and fuel-gauge smoothing parameters */
#define ARGON_BATT_POLL_MS		10000
#define ARGON_BATT_IRQ_DEBOUNCE_MS	150
#define ARGON_SOC_STEP_MIN_MS		30000
#define ARGON_CHG_OCV_PROBE_MS		60000
#define ARGON_CHG_OCV_SETTLE_MS		500
#define ARGON_CHG_PROBE_LOAD_COMP_MV	30
#define ARGON_VBAT_MEDIAN_SAMPLES	5
#define ARGON_EMA_MAX_STEP_UV		35000
#define ARGON_CHG_IR_COMP_MV		180
#define ARGON_DISCHG_IR_COMP_MV		45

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
	struct mutex lock;
	int wake_irqs[2];
	int wake_irq_count;
	int last_usb_online;
	int last_chg_on;
	int last_status;
	int vbat_avg_uv;
	int last_vbat_uv;
	int last_temp_decic;
	int last_chg_delta_mv;
	int soc;
	int low_vbat_count;
	bool jeita_throttled;
	bool probing_ocv;
	unsigned long last_soc_step_jiffies;
	unsigned long last_chg_ocv_jiffies;
	time64_t suspend_time;
};

static int argon_read_bit(struct argon_battery *battery, unsigned int reg,
			  unsigned int mask)
{
	unsigned int value;
	int ret = regmap_read(battery->regmap, reg, &value);

	return ret < 0 ? ret : !!(value & mask);
}

static int argon_lbc_secure_update(struct argon_battery *battery,
				   unsigned int reg, unsigned int mask,
				   unsigned int val)
{
	unsigned int cur;
	int ret;

	ret = regmap_read(battery->regmap, reg, &cur);
	if (ret)
		return ret;
	cur = (cur & ~mask) | (val & mask);

	ret = regmap_write(battery->regmap, PM8909_CHG_SEC_ACCESS,
			   PM8909_SEC_UNLOCK_VAL);
	if (ret)
		return ret;
	return regmap_write(battery->regmap, reg, cur);
}

static int argon_lbc_set_vddmax(struct argon_battery *battery, int mv)
{
	u8 reg_val;

	mv = clamp(mv, LBC_VBAT_MIN_MV, LBC_VBAT_MAX_MV);
	reg_val = (mv - LBC_VBAT_MIN_MV) / LBC_VBAT_STEP_MV;
	return regmap_write(battery->regmap, PM8909_CHG_VDD_MAX, reg_val);
}

static int argon_lbc_set_vddsafe(struct argon_battery *battery, int mv)
{
	u8 reg_val;

	mv = clamp(mv, LBC_VBAT_MIN_MV, LBC_VBAT_MAX_MV);
	reg_val = (mv - LBC_VBAT_MIN_MV) / LBC_VBAT_STEP_MV;
	return regmap_write(battery->regmap, PM8909_CHG_VDD_SAFE, reg_val);
}

static int argon_lbc_set_ibatmax(struct argon_battery *battery, int ma)
{
	u8 reg_val;

	ma = clamp(ma, LBC_IBAT_MIN_MA, LBC_IBAT_MAX_MA);
	reg_val = (ma - LBC_IBAT_MIN_MA) / LBC_IBAT_STEP_MA;
	return regmap_write(battery->regmap, PM8909_CHG_IBAT_MAX, reg_val);
}

static int argon_lbc_set_ibatsafe(struct argon_battery *battery, int ma)
{
	u8 reg_val;

	ma = clamp(ma, LBC_IBAT_MIN_MA, LBC_IBAT_MAX_MA);
	reg_val = (ma - LBC_IBAT_MIN_MA) / LBC_IBAT_STEP_MA;
	return regmap_write(battery->regmap, PM8909_CHG_IBAT_SAFE, reg_val);
}

static int argon_lbc_set_vinmin(struct argon_battery *battery, int mv)
{
	u8 reg_val;

	mv = clamp(mv, LBC_VINMIN_MIN_MV, LBC_VINMIN_MAX_MV);
	reg_val = (mv - LBC_VINMIN_MIN_MV) / LBC_VINMIN_STEP_MV;
	return regmap_write(battery->regmap, PM8909_CHG_VIN_MIN, reg_val);
}

static int argon_lbc_set_tchg_max(struct argon_battery *battery, int mins)
{
	u8 reg_val;
	int ret;

	ret = regmap_update_bits(battery->regmap, PM8909_CHG_TCHG_MAX_EN,
				 PM8909_CHG_TCHG_MAX_EN_BIT, 0);
	if (ret)
		return ret;
	if (mins <= 0)
		return 0;

	mins = clamp(mins, 4, 512);
	reg_val = (mins / 4) - 1;
	ret = regmap_update_bits(battery->regmap, PM8909_CHG_TCHG_MAX,
				 PM8909_CHG_TCHG_MAX_MASK, reg_val);
	if (ret)
		return ret;
	return regmap_update_bits(battery->regmap, PM8909_CHG_TCHG_MAX_EN,
				  PM8909_CHG_TCHG_MAX_EN_BIT,
				  PM8909_CHG_TCHG_MAX_EN_BIT);
}

static void argon_lbc_kick_charging(struct argon_battery *battery)
{
	/* Stop SBL1 USB enum timer and clear any latched safety-timer fault. */
	regmap_write(battery->regmap, PM8909_USB_ENUM_T_STOP, 0x00);
	regmap_write(battery->regmap, PM8909_CHG_FAILED, PM8909_CHG_FAILED_BIT);
	argon_lbc_set_tchg_max(battery, ARGON_TCHG_MAX_MINS);
	argon_lbc_secure_update(battery, PM8909_CHG_COMP_OVR1,
				PM8909_CHG_VBAT_DET_OVR_MASK,
				PM8909_CHG_OVERRIDE_0);
	regmap_update_bits(battery->regmap, PM8909_CHG_CTRL,
			   PM8909_CHG_EN_MASK, PM8909_CHG_ENABLE);
}

static void argon_lbc_apply_jeita(struct argon_battery *battery, int temp_decic)
{
	bool throttle = (temp_decic <= ARGON_TEMP_COOL_DECIC ||
			 temp_decic >= ARGON_TEMP_WARM_DECIC);

	if (throttle == battery->jeita_throttled)
		return;

	battery->jeita_throttled = throttle;
	if (throttle) {
		argon_lbc_set_vddmax(battery, ARGON_VDD_JEITA_MV);
		argon_lbc_set_ibatmax(battery, ARGON_IBAT_JEITA_MA);
	} else {
		argon_lbc_set_vddmax(battery, ARGON_VDD_MAX_MV);
		argon_lbc_set_ibatmax(battery, ARGON_IBAT_MAX_MA);
	}
}

static int argon_lbc_init(struct argon_battery *battery)
{
	int vdd_safe_mv = ARGON_VDD_SAFE_MV;
	int vdd_max_mv = ARGON_VDD_MAX_MV;
	int ret;

	if (battery->profile.max_voltage_uv >= 4000000 &&
	    battery->profile.max_voltage_uv <= 4400000) {
		vdd_safe_mv = battery->profile.max_voltage_uv / 1000;
		vdd_max_mv = min(vdd_safe_mv, ARGON_VDD_MAX_MV);
	}

	ret = argon_lbc_set_vinmin(battery, ARGON_VIN_MIN_MV);
	if (ret)
		dev_warn(battery->dev, "set VIN_MIN failed: %d\n", ret);

	ret = argon_lbc_set_vddsafe(battery, vdd_safe_mv);
	if (ret)
		dev_warn(battery->dev, "set VDD_SAFE failed: %d\n", ret);

	ret = argon_lbc_set_vddmax(battery, vdd_max_mv);
	if (ret)
		dev_warn(battery->dev, "set VDD_MAX failed: %d\n", ret);

	ret = argon_lbc_set_ibatsafe(battery, ARGON_IBAT_SAFE_MA);
	if (ret)
		dev_warn(battery->dev, "set IBAT_SAFE failed: %d\n", ret);

	ret = argon_lbc_set_ibatmax(battery, ARGON_IBAT_MAX_MA);
	if (ret)
		dev_warn(battery->dev, "set IBAT_MAX failed: %d\n", ret);

	/* Disable charger watchdog and use float-CV termination with safety timer. */
	regmap_write(battery->regmap, PM8909_CHG_WDOG_EN, 0x00);
	regmap_update_bits(battery->regmap, PM8909_CHG_IBATTERM_EN,
			   PM8909_CHG_IBATTERM_EN_BIT, 0);

	/* Mark kernel boot done so SBL1's 45-min enum timer does not halt charging. */
	ret = regmap_write(battery->regmap, PM8909_MISC_BOOT_DONE,
			   PM8909_MISC_BOOT_DONE_BIT);
	if (ret)
		dev_warn(battery->dev, "set MISC_BOOT_DONE failed: %d\n", ret);

	argon_lbc_kick_charging(battery);
	return 0;
}

static int argon_read_temp_decic(struct argon_battery *battery, int *temp_out)
{
	struct qpnp_vadc_result sample;
	int ret;

	ret = qpnp_vadc_read(battery->vadc, LR_MUX1_BATT_THERM, &sample);
	if (ret)
		return ret;
	*temp_out = (int)sample.physical;
	return 0;
}

static int argon_read_vbat_median_uv(struct argon_battery *battery,
				     int *vbat_uv_out)
{
	int samples[ARGON_VBAT_MEDIAN_SAMPLES];
	struct qpnp_vadc_result sample;
	int i, j, ret, count = 0;

	for (i = 0; i < ARGON_VBAT_MEDIAN_SAMPLES; i++) {
		ret = qpnp_vadc_read(battery->vadc, VBAT_SNS, &sample);
		if (!ret && sample.physical >= 2500000 &&
		    sample.physical <= 4800000) {
			samples[count++] = (int)sample.physical;
		}
		if (i + 1 < ARGON_VBAT_MEDIAN_SAMPLES)
			usleep_range(1000, 2000);
	}
	if (!count)
		return -ENODATA;

	for (i = 1; i < count; i++) {
		int key = samples[i];

		for (j = i - 1; j >= 0 && samples[j] > key; j--)
			samples[j + 1] = samples[j];
		samples[j + 1] = key;
	}

	*vbat_uv_out = samples[count / 2];
	return 0;
}

static int argon_estimate_ocv_uv(int vbat_uv, int chg_on)
{
	int vbat_mv = vbat_uv / 1000;
	int comp_mv;

	if (chg_on > 0) {
		/* Subtract charge IR rise, tapering to 0 mV during CV phase. */
		if (vbat_mv <= 4250)
			comp_mv = ARGON_CHG_IR_COMP_MV;
		else if (vbat_mv >= ARGON_VDD_MAX_MV)
			comp_mv = 0;
		else
			comp_mv = (ARGON_CHG_IR_COMP_MV *
				   (ARGON_VDD_MAX_MV - vbat_mv)) /
				  (ARGON_VDD_MAX_MV - 4250);
		return (vbat_mv - comp_mv) * 1000;
	}

	/* Add modest active-load IR drop, tapering to 0 mV near cutoff. */
	if (vbat_mv <= 3400)
		comp_mv = 0;
	else if (vbat_mv >= 3550)
		comp_mv = ARGON_DISCHG_IR_COMP_MV;
	else
		comp_mv = (ARGON_DISCHG_IR_COMP_MV * (vbat_mv - 3400)) / 150;

	return (vbat_mv + comp_mv) * 1000;
}

static int argon_probe_charging_ocv_uv(struct argon_battery *battery,
				       int vbat_chg_uv, int *ocv_uv_out,
				       int *delta_mv_out)
{
	int batt_present, chg_still_on, vbat_relaxed_uv, ret;

	/* Never pause charging if battery is absent or critically low. */
	batt_present = argon_read_bit(battery, PM8909_BATT_PRES_STATUS,
				      PM8909_BATT_PRESENT);
	if (batt_present <= 0 || vbat_chg_uv < ARGON_OCV_PROBE_MIN_UV)
		return -EAGAIN;

	WRITE_ONCE(battery->probing_ocv, true);
	ret = regmap_update_bits(battery->regmap, PM8909_CHG_CTRL,
				 PM8909_CHG_EN_MASK, 0);
	if (ret) {
		WRITE_ONCE(battery->probing_ocv, false);
		return ret;
	}

	msleep(ARGON_CHG_OCV_SETTLE_MS);
	chg_still_on = argon_read_bit(battery, PM8909_CHG_STATUS, PM8909_CHG_ON);
	ret = argon_read_vbat_median_uv(battery, &vbat_relaxed_uv);

	/* Always re-enable charging immediately after sampling. */
	regmap_update_bits(battery->regmap, PM8909_CHG_CTRL,
			   PM8909_CHG_EN_MASK, PM8909_CHG_ENABLE);
	msleep(20);
	WRITE_ONCE(battery->probing_ocv, false);

	if (ret || chg_still_on > 0)
		return ret ? ret : -EAGAIN;

	*ocv_uv_out = vbat_relaxed_uv + ARGON_CHG_PROBE_LOAD_COMP_MV * 1000;
	*delta_mv_out = max(0, (vbat_chg_uv - vbat_relaxed_uv) / 1000);
	return 0;
}

static int argon_compute_status(int usb_online, int chg_on, int soc)
{
	if (usb_online <= 0)
		return POWER_SUPPLY_STATUS_DISCHARGING;
	if (soc >= 100)
		return POWER_SUPPLY_STATUS_FULL;
	if (chg_on > 0)
		return POWER_SUPPLY_STATUS_CHARGING;
	return POWER_SUPPLY_STATUS_NOT_CHARGING;
}

static void argon_battery_sample_locked(struct argon_battery *battery,
					bool initial, time64_t slept_sec)
{
	int usb_online, chg_on, temp_decic, vbat_uv, ocv_uv = 0, target_soc;
	int status;
	bool usb_just_plugged, usb_just_unplugged;
	bool ocv_updated = false;
	bool chg_probed = false;
	int chg_delta_mv = battery->last_chg_delta_mv;
	unsigned long now_jiffies = jiffies;

	usb_online = argon_read_bit(battery, PM8909_USB_INT_RT_STS,
				    PM8909_USB_IN_VALID);
	if (usb_online < 0)
		usb_online = max(battery->last_usb_online, 0);

	chg_on = argon_read_bit(battery, PM8909_CHG_STATUS, PM8909_CHG_ON);
	if (chg_on < 0)
		chg_on = 0;

	usb_just_plugged = (!initial && battery->last_usb_online <= 0 &&
			    usb_online > 0);
	usb_just_unplugged = (!initial && battery->last_usb_online > 0 &&
			      usb_online <= 0);

	if (argon_read_temp_decic(battery, &temp_decic) == 0) {
		battery->last_temp_decic = temp_decic;
		argon_lbc_apply_jeita(battery, temp_decic);
	} else {
		temp_decic = battery->last_temp_decic;
	}

	if (argon_read_vbat_median_uv(battery, &vbat_uv) < 0)
		vbat_uv = battery->last_vbat_uv;
	else
		battery->last_vbat_uv = vbat_uv;

	if (usb_just_plugged) {
		/* We already have a clean pre-plug OCV; wait one full interval. */
		battery->last_chg_ocv_jiffies = now_jiffies;
		battery->last_chg_delta_mv = 200;
	}

	if (vbat_uv > 0) {
		if (chg_on > 0) {
			bool probe_due = initial || battery->vbat_avg_uv <= 0 ||
					 time_after_eq(now_jiffies,
						battery->last_chg_ocv_jiffies +
						msecs_to_jiffies(ARGON_CHG_OCV_PROBE_MS));

			if (probe_due) {
				int delta_mv = 0;

				if (argon_probe_charging_ocv_uv(battery, vbat_uv,
								&ocv_uv,
								&delta_mv) == 0) {
					chg_probed = true;
					chg_delta_mv = delta_mv;
					battery->last_chg_delta_mv = delta_mv;
					battery->last_chg_ocv_jiffies = now_jiffies;
					ocv_updated = true;
				} else if (initial || battery->vbat_avg_uv <= 0 ||
					   vbat_uv < ARGON_OCV_PROBE_MIN_UV) {
					ocv_uv = argon_estimate_ocv_uv(vbat_uv, 1);
					chg_delta_mv = ARGON_CHG_IR_COMP_MV;
					battery->last_chg_delta_mv = chg_delta_mv;
					battery->last_chg_ocv_jiffies = now_jiffies;
					ocv_updated = true;
				}
			}
		} else {
			ocv_uv = argon_estimate_ocv_uv(vbat_uv, 0);
			ocv_updated = true;
		}
	}

	if (ocv_updated) {
		if (initial || battery->vbat_avg_uv <= 0) {
			battery->vbat_avg_uv = ocv_uv;
		} else if (chg_probed) {
			int delta = clamp(ocv_uv - battery->vbat_avg_uv,
					  -60000, 60000);
			battery->vbat_avg_uv += delta / 2;
		} else if (slept_sec >= 60) {
			/*
			 * Waking from suspend often coincides with a modem RIL
			 * burst; damp single-sample dips instead of snapping.
			 */
			int delta = clamp(ocv_uv - battery->vbat_avg_uv,
					  -50000, 50000);
			int div = slept_sec >= 600 ? 2 : 4;

			battery->vbat_avg_uv += delta / div;
		} else if (usb_just_unplugged) {
			int delta = clamp(ocv_uv - battery->vbat_avg_uv,
					  -40000, 40000);
			battery->vbat_avg_uv += delta / 4;
		} else {
			int delta = clamp(ocv_uv - battery->vbat_avg_uv,
					  -ARGON_EMA_MAX_STEP_UV,
					  ARGON_EMA_MAX_STEP_UV);
			battery->vbat_avg_uv += delta / 8;
		}

		target_soc = interpolate_pc_bms(&battery->ocv, temp_decic,
						battery->vbat_avg_uv / 1000);
		target_soc = clamp(target_soc, 0, 100);
		if (usb_online > 0 && chg_on > 0) {
			if (battery->vbat_avg_uv >= ARGON_FULL_OCV_MV * 1000 &&
			    chg_delta_mv <= ARGON_FULL_DELTA_MV)
				target_soc = 100;
			else if (chg_delta_mv > ARGON_FULL_DELTA_MV &&
				 target_soc >= 100)
				target_soc = 99;
		}

		if (chg_on == 0 && vbat_uv <= ARGON_CUTOFF_UV)
			battery->low_vbat_count++;
		else
			battery->low_vbat_count = 0;

		if (initial || battery->soc < 0) {
			battery->soc = target_soc;
			battery->last_soc_step_jiffies = now_jiffies;
		} else if (battery->low_vbat_count >= 3 && battery->soc > 0) {
			/* Sustained critical voltage: step down cleanly for safe shutdown. */
			battery->soc = max(0, battery->soc - 2);
			battery->last_soc_step_jiffies = now_jiffies;
		} else if (slept_sec >= 60 && target_soc < battery->soc && chg_on == 0) {
			/* Scale allowed standby step with actual sleep duration. */
			int slept = slept_sec > 3600 ? 3600 : (int)slept_sec;
			int max_drop = clamp(slept / 300, 1, 3);
			int drop = min(battery->soc - target_soc, max_drop);

			battery->soc -= drop;
			battery->last_soc_step_jiffies = now_jiffies;
		} else if (chg_on > 0) {
			if (target_soc > battery->soc) {
				int step = (target_soc - battery->soc >= 4) ? 2 : 1;

				battery->soc = min(target_soc, battery->soc + step);
				battery->last_soc_step_jiffies = now_jiffies;
			}
			if (chg_probed)
				dev_info(battery->dev,
					 "chg ocv probe: vchg=%dmV ocv=%dmV avg=%dmV dv=%dmV target=%d%% soc=%d%%\n",
					 vbat_uv / 1000, ocv_uv / 1000,
					 battery->vbat_avg_uv / 1000,
					 chg_delta_mv, target_soc,
					 battery->soc);
		} else if (time_after_eq(now_jiffies,
					 battery->last_soc_step_jiffies +
					 msecs_to_jiffies(ARGON_SOC_STEP_MIN_MS))) {
			if (target_soc < battery->soc) {
				battery->soc--;
				battery->last_soc_step_jiffies = now_jiffies;
			}
		}
	}

	/* Auto-kick charger on USB plug-in or if hardware timer stopped below full. */
	if (usb_online > 0) {
		bool needs_recharge = (!chg_on && battery->soc < ARGON_RECHARGE_SOC &&
				       battery->vbat_avg_uv < ARGON_RECHARGE_MV * 1000 &&
				       !battery->jeita_throttled);

		if (usb_just_plugged || needs_recharge) {
			argon_lbc_kick_charging(battery);
			chg_on = argon_read_bit(battery, PM8909_CHG_STATUS,
						PM8909_CHG_ON);
			if (chg_on < 0)
				chg_on = 0;
		}
	}

	status = argon_compute_status(usb_online, chg_on, battery->soc);
	battery->last_usb_online = usb_online;
	battery->last_chg_on = chg_on;
	battery->last_status = status;
}

static void argon_battery_poll_work(struct work_struct *work)
{
	struct argon_battery *battery = container_of(work, struct argon_battery,
						     poll_work.work);
	int prev_usb, prev_chg, prev_status, prev_soc;
	int cur_usb;
	bool usb_changed, batt_changed;

	mutex_lock(&battery->lock);
	prev_usb = battery->last_usb_online;
	prev_chg = battery->last_chg_on;
	prev_status = battery->last_status;
	prev_soc = battery->soc;

	argon_battery_sample_locked(battery, false, 0);

	cur_usb = battery->last_usb_online;
	usb_changed = (cur_usb != prev_usb);
	batt_changed = usb_changed ||
		       (battery->last_chg_on != prev_chg) ||
		       (battery->last_status != prev_status) ||
		       (battery->soc != prev_soc);
	mutex_unlock(&battery->lock);

	if (usb_changed && battery->extcon)
		extcon_set_state_sync(battery->extcon, EXTCON_USB, cur_usb > 0);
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

	if (READ_ONCE(battery->probing_ocv))
		return IRQ_HANDLED;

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
		mutex_lock(&battery->lock);
		value->intval = battery->last_status;
		mutex_unlock(&battery->lock);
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
		mutex_lock(&battery->lock);
		ret = battery->soc;
		mutex_unlock(&battery->lock);
		if (ret < 0)
			return -ENODATA;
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
	mutex_init(&battery->lock);
	battery->last_usb_online = -1;
	battery->last_chg_on = -1;
	battery->last_status = POWER_SUPPLY_STATUS_UNKNOWN;
	battery->last_temp_decic = 250;
	battery->soc = -1;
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

	/* Configure PM8909 LBC charger safely and clear SBL1 enum timeout. */
	argon_lbc_init(battery);

	battery->extcon = devm_extcon_dev_allocate(dev,
						   argon_battery_extcon_cables);
	if (IS_ERR(battery->extcon))
		return PTR_ERR(battery->extcon);
	ret = devm_extcon_dev_register(dev, battery->extcon);
	if (ret)
		return ret;

	mutex_lock(&battery->lock);
	argon_battery_sample_locked(battery, true, 0);
	usb_online = battery->last_usb_online;
	mutex_unlock(&battery->lock);

	if (usb_online >= 0) {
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
	dev_info(dev, "using %s profile (%d kOhm), usb=%d chg=%d vbat=%dmV ocv=%dmV dv=%dmV soc=%d%%\n",
		 battery->profile.battery_type, battery->profile.batt_id_kohm,
		 usb_online, battery->last_chg_on,
		 battery->last_vbat_uv / 1000, battery->vbat_avg_uv / 1000,
		 battery->last_chg_delta_mv, battery->soc);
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

static int argon_battery_suspend(struct device *dev)
{
	struct argon_battery *battery = dev_get_drvdata(dev);
	struct timespec64 ts;

	cancel_delayed_work_sync(&battery->poll_work);
	get_monotonic_boottime64(&ts);
	battery->suspend_time = ts.tv_sec;
	return 0;
}

static int argon_battery_resume(struct device *dev)
{
	struct argon_battery *battery = dev_get_drvdata(dev);
	struct timespec64 ts;
	time64_t slept;
	int prev_soc, prev_status;

	get_monotonic_boottime64(&ts);
	slept = ts.tv_sec - battery->suspend_time;

	if (slept >= 60) {
		mutex_lock(&battery->lock);
		prev_soc = battery->soc;
		prev_status = battery->last_status;
		argon_battery_sample_locked(battery, false, slept);
		mutex_unlock(&battery->lock);

		if (battery->batt_psy &&
		    (battery->soc != prev_soc || battery->last_status != prev_status))
			power_supply_changed(battery->batt_psy);
	}

	schedule_delayed_work(&battery->poll_work,
			      msecs_to_jiffies(ARGON_BATT_POLL_MS));
	return 0;
}

static const struct dev_pm_ops argon_battery_pm_ops = {
	.suspend = argon_battery_suspend,
	.resume = argon_battery_resume,
};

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
		.pm = &argon_battery_pm_ops,
	},
};
module_platform_driver(argon_battery_driver);

MODULE_DESCRIPTION("Nokia 8110 4G PM8909 charger and battery gauge");
MODULE_LICENSE("GPL v2");
