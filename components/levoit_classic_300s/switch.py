import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import switch

from . import CONF_LEVOIT_CLASSIC_300S_ID, LevoitClassic300S

DEPENDENCIES = ["levoit_classic_300s"]

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300SSwitch = levoit_classic_300s_ns.class_(
    "LevoitClassic300SSwitch", switch.Switch, cg.Component
)
SwitchType = levoit_classic_300s_ns.enum("SwitchType")

CONF_TYPE = "type"

SWITCH_TYPES = {
    "power": SwitchType.POWER,
    "display": SwitchType.DISPLAY,
    "stop_at_target": SwitchType.STOP_AT_TARGET,
}

CONFIG_SCHEMA = switch.switch_schema(LevoitClassic300SSwitch).extend(
    {
        cv.GenerateID(CONF_LEVOIT_CLASSIC_300S_ID): cv.use_id(LevoitClassic300S),
        cv.Required(CONF_TYPE): cv.enum(SWITCH_TYPES, lower=True),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = await switch.new_switch(config)
    await cg.register_component(var, config)
    parent = await cg.get_variable(config[CONF_LEVOIT_CLASSIC_300S_ID])
    cg.add(var.set_parent(parent))
    cg.add(var.set_type(config[CONF_TYPE]))
