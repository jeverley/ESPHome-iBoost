import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import CONF_INITIAL_VALUE, ENTITY_CATEGORY_CONFIG, UNIT_MINUTE

from . import CONF_IBOOST_ID, IBoost, iboost_ns

DEPENDENCIES = ["iboost"]

BoostTimeNumber = iboost_ns.class_(
    "BoostTimeNumber", number.Number, cg.Component, cg.Parented.template(IBoost)
)

CONF_BOOST_TIME = "boost_time"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_IBOOST_ID): cv.use_id(IBoost),
        cv.Optional(CONF_BOOST_TIME): number.number_schema(
            BoostTimeNumber,
            unit_of_measurement=UNIT_MINUTE,
            icon="mdi:timer-cog-outline",
            entity_category=ENTITY_CATEGORY_CONFIG,
        )
        .extend(
            {
                cv.Optional(CONF_INITIAL_VALUE, default=15): cv.int_range(min=0, max=120),
            }
        )
        .extend(cv.COMPONENT_SCHEMA),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_IBOOST_ID])
    if conf := config.get(CONF_BOOST_TIME):
        num = await number.new_number(conf, min_value=0, max_value=120, step=15)
        await cg.register_component(num, conf)
        await cg.register_parented(num, hub)
        cg.add(num.set_initial_value(conf[CONF_INITIAL_VALUE]))
