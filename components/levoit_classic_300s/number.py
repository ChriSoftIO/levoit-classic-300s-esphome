import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number
from esphome.const import CONF_ID, CONF_MODE

from . import CONF_LEVOIT_CLASSIC_300S_ID, LevoitClassic300S

DEPENDENCIES = ["levoit_classic_300s"]

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300SNumber = levoit_classic_300s_ns.class_(
    "LevoitClassic300SNumber", number.Number, cg.Component
)
NumberType = levoit_classic_300s_ns.enum("NumberType")

CONF_TYPE = "type"

NUMBER_TYPES = {
    "target_humidity": NumberType.TARGET_HUMIDITY,
    "timer": NumberType.TIMER_MINUTES,
}

CONFIG_SCHEMA = number.number_schema(LevoitClassic300SNumber).extend(
    {
        cv.GenerateID(CONF_LEVOIT_CLASSIC_300S_ID): cv.use_id(LevoitClassic300S),
        cv.Required(CONF_TYPE): cv.enum(NUMBER_TYPES, lower=True),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    if config[CONF_TYPE] == "target_humidity":
        min_value, max_value, step = 30.0, 80.0, 1.0
    else:
        min_value, max_value, step = 0.0, 720.0, 1.0

    await number.register_number(
        var, config, min_value=min_value, max_value=max_value, step=step
    )

    # The target humidity is easier to use as a slider; keep BOX if the user
    # explicitly selected it.  The timer keeps the default AUTO mode.
    if config[CONF_TYPE] == "target_humidity" and config[CONF_MODE] == "AUTO":
        cg.add(var.traits.set_mode(number.NUMBER_MODES["SLIDER"]))

    parent = await cg.get_variable(config[CONF_LEVOIT_CLASSIC_300S_ID])
    cg.add(var.set_parent(parent))
    cg.add(var.set_type(config[CONF_TYPE]))
