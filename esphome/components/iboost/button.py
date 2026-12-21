import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv

from . import CONF_IBOOST_ID, IBoost, iboost_ns

DEPENDENCIES = ["iboost"]

BoostButton = iboost_ns.class_("BoostButton", button.Button)
CancelBoostButton = iboost_ns.class_("CancelBoostButton", button.Button)

CONF_BOOST = "boost"
CONF_CANCEL_BOOST = "cancel_boost"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_IBOOST_ID): cv.use_id(IBoost),
        cv.Optional(CONF_BOOST): button.button_schema(BoostButton, icon="mdi:water-boiler"),
        cv.Optional(CONF_CANCEL_BOOST): button.button_schema(
            CancelBoostButton, icon="mdi:water-boiler-off"
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_IBOOST_ID])
    for key in (CONF_BOOST, CONF_CANCEL_BOOST):
        if key in config:
            btn = await button.new_button(config[key])
            await cg.register_parented(btn, hub)
