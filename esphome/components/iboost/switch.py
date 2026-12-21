import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv

from . import CONF_IBOOST_ID, IBoost, iboost_ns

DEPENDENCIES = ["iboost"]

InhibitSwitch = iboost_ns.class_(
    "InhibitSwitch", switch.Switch, cg.Component, cg.Parented.template(IBoost)
)

CONF_INHIBIT = "inhibit"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_IBOOST_ID): cv.use_id(IBoost),
        # Off after a restart unless asked otherwise, so a reboot never leaves diversion stopped
        cv.Optional(CONF_INHIBIT): switch.switch_schema(
            InhibitSwitch, icon="mdi:cancel", default_restore_mode="ALWAYS_OFF"
        ).extend(cv.COMPONENT_SCHEMA),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_IBOOST_ID])
    if conf := config.get(CONF_INHIBIT):
        sw = await switch.new_switch(conf)
        await cg.register_component(sw, conf)
        await cg.register_parented(sw, hub)
