import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import light
from esphome.const import CONF_ID, CONF_OUTPUT_ID

from . import CONF_LEVOIT_CLASSIC_300S_ID, LevoitClassic300S

DEPENDENCIES = ["levoit_classic_300s"]

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300SLight = levoit_classic_300s_ns.class_(
    "LevoitClassic300SLight", light.LightOutput, cg.Component
)

CONFIG_SCHEMA = light.light_schema(
    LevoitClassic300SLight, light.LightType.BRIGHTNESS_ONLY
).extend(
    {
        cv.GenerateID(CONF_LEVOIT_CLASSIC_300S_ID): cv.use_id(LevoitClassic300S),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_OUTPUT_ID])
    await light.register_light(var, config)
    await cg.register_component(var, config)

    parent = await cg.get_variable(config[CONF_LEVOIT_CLASSIC_300S_ID])
    cg.add(var.set_parent(parent))

    light_state = await cg.get_variable(config[CONF_ID])
    cg.add(var.set_state(light_state))
