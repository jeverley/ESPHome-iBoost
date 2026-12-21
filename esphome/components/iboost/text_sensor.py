import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv

from . import CONF_IBOOST_ID, IBoost

DEPENDENCIES = ["iboost"]

TEXT_SENSORS = {
    "heating_mode": text_sensor.text_sensor_schema(icon="mdi:solar-power"),
    "heating_warn": text_sensor.text_sensor_schema(icon="mdi:alert-outline"),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_IBOOST_ID): cv.use_id(IBoost),
        **{cv.Optional(key): schema for key, schema in TEXT_SENSORS.items()},
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_IBOOST_ID])
    for key in TEXT_SENSORS:
        if key in config:
            sens = await text_sensor.new_text_sensor(config[key])
            cg.add(getattr(hub, f"set_{key}_text_sensor")(sens))
