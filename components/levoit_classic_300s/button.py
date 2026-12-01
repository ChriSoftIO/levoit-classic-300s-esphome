import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button

from . import CONF_LEVOIT_CLASSIC_300S_ID, LevoitClassic300S

DEPENDENCIES = ["levoit_classic_300s"]

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300SButton = levoit_classic_300s_ns.class_(
    "LevoitClassic300SButton", button.Button
)
ButtonType = levoit_classic_300s_ns.enum("ButtonType")

CONF_TYPE = "type"

BUTTON_TYPES = {
    "reset_maintenance": ButtonType.RESET_MAINTENANCE,
    "query_status": ButtonType.QUERY_STATUS,
}

CONFIG_SCHEMA = button.button_schema(LevoitClassic300SButton).extend(
    {
        cv.GenerateID(CONF_LEVOIT_CLASSIC_300S_ID): cv.use_id(LevoitClassic300S),
        cv.Required(CONF_TYPE): cv.enum(BUTTON_TYPES, lower=True),
    }
)


async def to_code(config):
    var = await button.new_button(config)
    parent = await cg.get_variable(config[CONF_LEVOIT_CLASSIC_300S_ID])
    cg.add(var.set_parent(parent))
    cg.add(var.set_type(config[CONF_TYPE]))
