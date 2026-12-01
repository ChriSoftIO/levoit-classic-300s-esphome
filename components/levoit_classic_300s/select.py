import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import select
from esphome.const import CONF_ID

from . import CONF_LEVOIT_CLASSIC_300S_ID, LevoitClassic300S

DEPENDENCIES = ["levoit_classic_300s"]

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300SSelect = levoit_classic_300s_ns.class_(
    "LevoitClassic300SSelect", select.Select, cg.Component
)
SelectType = levoit_classic_300s_ns.enum("SelectType")

CONF_TYPE = "type"

SELECT_TYPES = {
    "mode": SelectType.MODE,
    "mist_level": SelectType.MIST_LEVEL,
    "night_light_mode": SelectType.NIGHT_LIGHT_MODE,
}

CONFIG_SCHEMA = select.select_schema(LevoitClassic300SSelect).extend(
    {
        cv.GenerateID(CONF_LEVOIT_CLASSIC_300S_ID): cv.use_id(LevoitClassic300S),
        cv.Required(CONF_TYPE): cv.enum(SELECT_TYPES, lower=True),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    if config[CONF_TYPE] == "mode":
        options = ["AUTO", "MANUAL", "SLEEP"]
    elif config[CONF_TYPE] == "night_light_mode":
        options = ["Apagada", "Media", "Alta"]
    else:
        options = [str(level) for level in range(1, 10)]

    await select.register_select(var, config, options=options)

    parent = await cg.get_variable(config[CONF_LEVOIT_CLASSIC_300S_ID])
    cg.add(var.set_parent(parent))
    cg.add(var.set_type(config[CONF_TYPE]))
