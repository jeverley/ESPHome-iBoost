import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_FREQUENCY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_HERTZ,
    UNIT_MINUTE,
    UNIT_WATT,
    UNIT_WATT_HOURS,
)

from . import CONF_IBOOST_ID, IBoost

DEPENDENCIES = ["iboost"]


def _energy(state_class=None):
    # Yesterday and the rolling 7 and 28 day figures go down as well as up, so only today and
    # the lifetime total are marked as increasing totals for the energy statistics
    kwargs = {"state_class": state_class} if state_class else {}
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_WATT_HOURS,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_ENERGY,
        icon="mdi:solar-power",
        **kwargs,
    )


def _diagnostic(**kwargs):
    return sensor.sensor_schema(
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        **kwargs,
    )


SENSORS = {
    "heating_import": sensor.sensor_schema(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
    ),
    "heating_power": sensor.sensor_schema(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
        icon="mdi:solar-power",
    ),
    "heating_today": _energy(STATE_CLASS_TOTAL_INCREASING),
    "heating_yesterday": _energy(),
    "heating_last_7": _energy(),
    "heating_last_28": _energy(),
    "heating_last_gt": _energy(STATE_CLASS_TOTAL_INCREASING),
    "heating_boost_time": sensor.sensor_schema(
        unit_of_measurement=UNIT_MINUTE,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DURATION,
        icon="mdi:timer-outline",
    ),
    "signal_lqi": _diagnostic(icon="mdi:signal-cellular-outline"),
    "signal_rssi": _diagnostic(
        unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
        device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
    ),
    "frequency_offset": _diagnostic(
        unit_of_measurement=UNIT_HERTZ,
        device_class=DEVICE_CLASS_FREQUENCY,
        icon="mdi:sine-wave",
    ),
    "frequency_correction": _diagnostic(
        unit_of_measurement=UNIT_HERTZ,
        device_class=DEVICE_CLASS_FREQUENCY,
        icon="mdi:tune-variant",
    ),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_IBOOST_ID): cv.use_id(IBoost),
        **{cv.Optional(key): schema for key, schema in SENSORS.items()},
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_IBOOST_ID])
    for key in SENSORS:
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(getattr(hub, f"set_{key}_sensor")(sens))
