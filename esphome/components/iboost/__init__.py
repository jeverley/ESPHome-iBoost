import esphome.codegen as cg
from esphome.components import cc1101
import esphome.config_validation as cv
from esphome.const import CONF_FREQUENCY, CONF_ID

DEPENDENCIES = ["cc1101"]

CONF_IBOOST_ID = "iboost_id"
CONF_CC1101_ID = "cc1101_id"
CONF_AUTO_TUNE = "auto_tune"

iboost_ns = cg.esphome_ns.namespace("iboost")
IBoost = iboost_ns.class_("IBoost", cg.Component, cc1101.CC1101Listener)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(IBoost),
        cv.GenerateID(CONF_CC1101_ID): cv.use_id(cc1101.CC1101Component),
        # The iBoost component owns the radio frequency so that automatic tuning can
        # apply its correction on top of it.
        cv.Optional(CONF_FREQUENCY, default="868.3MHz"): cv.All(
            cv.frequency, cv.float_range(min=863.0e6, max=870.0e6)
        ),
        cv.Optional(CONF_AUTO_TUNE, default=True): cv.boolean,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    radio = await cg.get_variable(config[CONF_CC1101_ID])
    cg.add(var.set_radio(radio))
    cg.add(radio.register_listener(var))
    cg.add(var.set_frequency(config[CONF_FREQUENCY]))
    cg.add(var.set_auto_tune(config[CONF_AUTO_TUNE]))
