"""ESPHome external component for the Levoit Classic 300S humidifier.

The appliance is controlled by a small SinOne SC92F84A MCU that talks to the
ESP32 module over a 9600 8N1 UART using the proprietary "A5" frame format.
This hub component owns the UART link and exposes the decoded state.  The
writable entities (switch, number, select, light, button) are separate
platforms that call back into this hub.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import binary_sensor, sensor, text_sensor, uart
from esphome.const import (
    CONF_DISABLED_BY_DEFAULT,
    CONF_ID,
    CONF_NAME,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_CELSIUS,
    UNIT_HOUR,
    UNIT_PERCENT,
)

CODEOWNERS = ["@chrisoft"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor", "binary_sensor", "text_sensor"]

CONF_LEVOIT_CLASSIC_300S_ID = "levoit_classic_300s_id"

# Hub options.
CONF_STATUS_INTERVAL = "status_interval"
CONF_COMMAND_TIMEOUT = "command_timeout"
CONF_MAX_RETRIES = "max_retries"
CONF_STATUS_TIMEOUT = "status_timeout"
CONF_PASSIVE_MODE = "passive_mode"
CONF_DEBUG_FRAMES = "debug_frames"
CONF_FAIL_SAFE = "fail_safe"
CONF_BLOCK_ON_WATER_EMPTY = "block_on_water_empty"
CONF_BLOCK_MIST_WITHOUT_WATER = "block_mist_without_water"

# Read-only entities nested under the hub.
CONF_CURRENT_HUMIDITY = "current_humidity"
CONF_TARGET_HUMIDITY = "target_humidity"
CONF_TEMPERATURE = "temperature"
CONF_NIGHT_LIGHT = "night_light"
CONF_OUTPUT_LEVEL = "output_level"
CONF_RUN_HOURS = "run_hours"

CONF_POWER = "power"
CONF_TANK_REMOVED = "tank_removed"
CONF_WATER_EMPTY = "water_empty"
CONF_MIST_ACTIVE = "mist_active"
CONF_DISPLAY = "display"
CONF_TARGET_STOP_ACTIVE = "target_stop_active"
CONF_ERROR = "error"
CONF_COMM_OK = "comm_ok"

CONF_MODE = "mode"
CONF_ERROR_TEXT = "error_text"
CONF_COMM_STATE = "comm_state"
CONF_COMPONENT_VERSION = "component_version"
CONF_LAST_RX_FRAME = "last_rx_frame"
CONF_LAST_TX_FRAME = "last_tx_frame"

CONF_TX_FRAMES = "tx_frames"
CONF_RX_FRAMES = "rx_frames"
CONF_CHECKSUM_ERRORS = "checksum_errors"
CONF_RX_TIMEOUTS = "rx_timeouts"
CONF_UNKNOWN_FRAMES = "unknown_frames"
CONF_NACKS = "nacks"
CONF_RETRIES = "retries"
CONF_COMMAND_TIMEOUTS = "command_timeouts"

CONF_ON_POWER_BUTTON_HOLD_5S = "on_power_button_hold_5s"
CONF_ON_POWER_BUTTON_HOLD_15S = "on_power_button_hold_15s"

levoit_classic_300s_ns = cg.esphome_ns.namespace("levoit_classic_300s")
LevoitClassic300S = levoit_classic_300s_ns.class_(
    "LevoitClassic300S", cg.Component, uart.UARTDevice
)

# Sensor helpers with the units and classes used by the appliance.
def _hidden_by_default(schema):
    """Disable the entity in Home Assistant until the user enables it."""
    return schema.extend(
        {cv.Optional(CONF_DISABLED_BY_DEFAULT, default=True): cv.boolean}
    )


CURRENT_HUMIDITY_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_PERCENT,
    accuracy_decimals=0,
    device_class="humidity",
    state_class=STATE_CLASS_MEASUREMENT,
    icon="mdi:water-percent",
)
TARGET_HUMIDITY_SCHEMA = _hidden_by_default(
    sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category="diagnostic",
        icon="mdi:water-percent",
    )
)
TEMPERATURE_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_CELSIUS,
    accuracy_decimals=0,
    device_class="temperature",
    state_class=STATE_CLASS_MEASUREMENT,
)
NIGHT_LIGHT_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_PERCENT,
    accuracy_decimals=0,
    state_class=STATE_CLASS_MEASUREMENT,
    icon="mdi:brightness-percent",
)
OUTPUT_LEVEL_SCHEMA = sensor.sensor_schema(
    accuracy_decimals=0,
    state_class=STATE_CLASS_MEASUREMENT,
    icon="mdi:weather-fog",
)
RUN_HOURS_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_HOUR,
    accuracy_decimals=2,
    state_class=STATE_CLASS_TOTAL_INCREASING,
    icon="mdi:clock-outline",
)
DIAGNOSTIC_COUNTER_SCHEMA = _hidden_by_default(
    sensor.sensor_schema(
        accuracy_decimals=0,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        entity_category="diagnostic",
        icon="mdi:counter",
    )
)

POWER_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class="power", icon="mdi:power"
)
TANK_REMOVED_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class="problem", icon="mdi:water-off"
)
WATER_EMPTY_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class="problem", icon="mdi:water-alert"
)
MIST_ACTIVE_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class="running", icon="mdi:weather-fog"
)
DISPLAY_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(icon="mdi:television")
TARGET_STOP_ACTIVE_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    icon="mdi:target"
)
ERROR_BINARY_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class="problem", icon="mdi:alert-circle"
)
COMM_OK_BINARY_SCHEMA = _hidden_by_default(
    binary_sensor.binary_sensor_schema(
        device_class="connectivity",
        entity_category="diagnostic",
        icon="mdi:lan-connect",
    )
)

MODE_TEXT_SCHEMA = _hidden_by_default(
    text_sensor.text_sensor_schema(entity_category="diagnostic", icon="mdi:cog")
)
ERROR_TEXT_SCHEMA = _hidden_by_default(
    text_sensor.text_sensor_schema(entity_category="diagnostic", icon="mdi:alert-circle")
)
COMM_STATE_TEXT_SCHEMA = _hidden_by_default(
    text_sensor.text_sensor_schema(
        entity_category="diagnostic", icon="mdi:lan-connect"
    )
)
COMPONENT_VERSION_TEXT_SCHEMA = _hidden_by_default(
    text_sensor.text_sensor_schema(entity_category="diagnostic", icon="mdi:tag")
)
FRAME_TEXT_SCHEMA = _hidden_by_default(
    text_sensor.text_sensor_schema(
        entity_category="diagnostic", icon="mdi:code-braces"
    )
)

CONFIG_SCHEMA = cv.All(
    uart.UART_DEVICE_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(LevoitClassic300S),
            cv.Optional(
                CONF_STATUS_INTERVAL, default="15s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(
                CONF_COMMAND_TIMEOUT, default="1500ms"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_MAX_RETRIES, default=2): cv.int_range(min=0, max=10),
            cv.Optional(
                CONF_STATUS_TIMEOUT, default="45s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_PASSIVE_MODE, default=False): cv.boolean,
            cv.Optional(CONF_DEBUG_FRAMES, default=False): cv.boolean,
            cv.Optional(CONF_FAIL_SAFE, default=True): cv.boolean,
            cv.Optional(CONF_BLOCK_ON_WATER_EMPTY, default=True): cv.boolean,
            cv.Optional(CONF_BLOCK_MIST_WITHOUT_WATER, default=True): cv.boolean,
            cv.Optional(CONF_CURRENT_HUMIDITY): CURRENT_HUMIDITY_SCHEMA,
            cv.Optional(CONF_TARGET_HUMIDITY): TARGET_HUMIDITY_SCHEMA,
            cv.Optional(CONF_TEMPERATURE): TEMPERATURE_SCHEMA,
            cv.Optional(CONF_NIGHT_LIGHT): NIGHT_LIGHT_SCHEMA,
            cv.Optional(CONF_OUTPUT_LEVEL): OUTPUT_LEVEL_SCHEMA,
            cv.Optional(CONF_RUN_HOURS): RUN_HOURS_SCHEMA,
            cv.Optional(CONF_POWER): POWER_BINARY_SCHEMA,
            cv.Optional(CONF_TANK_REMOVED): TANK_REMOVED_BINARY_SCHEMA,
            cv.Optional(CONF_WATER_EMPTY): WATER_EMPTY_BINARY_SCHEMA,
            cv.Optional(CONF_MIST_ACTIVE): MIST_ACTIVE_BINARY_SCHEMA,
            cv.Optional(CONF_DISPLAY): DISPLAY_BINARY_SCHEMA,
            cv.Optional(CONF_TARGET_STOP_ACTIVE): TARGET_STOP_ACTIVE_BINARY_SCHEMA,
            cv.Optional(CONF_ERROR): ERROR_BINARY_SCHEMA,
            cv.Optional(CONF_COMM_OK): COMM_OK_BINARY_SCHEMA,
            cv.Optional(CONF_MODE): MODE_TEXT_SCHEMA,
            cv.Optional(CONF_ERROR_TEXT): ERROR_TEXT_SCHEMA,
            cv.Optional(CONF_COMM_STATE): COMM_STATE_TEXT_SCHEMA,
            cv.Optional(CONF_COMPONENT_VERSION): COMPONENT_VERSION_TEXT_SCHEMA,
            cv.Optional(CONF_LAST_RX_FRAME): FRAME_TEXT_SCHEMA,
            cv.Optional(CONF_LAST_TX_FRAME): FRAME_TEXT_SCHEMA,
            cv.Optional(CONF_TX_FRAMES): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_RX_FRAMES): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_CHECKSUM_ERRORS): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_RX_TIMEOUTS): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_UNKNOWN_FRAMES): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_NACKS): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_RETRIES): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(CONF_COMMAND_TIMEOUTS): DIAGNOSTIC_COUNTER_SCHEMA,
            cv.Optional(
                CONF_ON_POWER_BUTTON_HOLD_5S
            ): automation.validate_automation(single=True),
            cv.Optional(
                CONF_ON_POWER_BUTTON_HOLD_15S
            ): automation.validate_automation(single=True),
        }
    ).extend(cv.COMPONENT_SCHEMA),
)


async def to_code(config):
    cg.add_global(levoit_classic_300s_ns.using)
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    cg.add(var.set_status_interval(config[CONF_STATUS_INTERVAL]))
    cg.add(var.set_command_timeout(config[CONF_COMMAND_TIMEOUT]))
    cg.add(var.set_max_retries(config[CONF_MAX_RETRIES]))
    cg.add(var.set_status_timeout(config[CONF_STATUS_TIMEOUT]))
    cg.add(var.set_passive_mode(config[CONF_PASSIVE_MODE]))
    cg.add(var.set_debug_frames(config[CONF_DEBUG_FRAMES]))
    cg.add(var.set_fail_safe(config[CONF_FAIL_SAFE]))
    cg.add(var.set_block_on_water_empty(config[CONF_BLOCK_ON_WATER_EMPTY]))
    cg.add(var.set_block_mist_without_water(config[CONF_BLOCK_MIST_WITHOUT_WATER]))

    if CONF_CURRENT_HUMIDITY in config:
        sens = await sensor.new_sensor(config[CONF_CURRENT_HUMIDITY])
        cg.add(var.set_current_humidity_sensor(sens))
    if CONF_TARGET_HUMIDITY in config:
        sens = await sensor.new_sensor(config[CONF_TARGET_HUMIDITY])
        cg.add(var.set_target_humidity_sensor(sens))
    if CONF_TEMPERATURE in config:
        sens = await sensor.new_sensor(config[CONF_TEMPERATURE])
        cg.add(var.set_temperature_sensor(sens))
    if CONF_NIGHT_LIGHT in config:
        sens = await sensor.new_sensor(config[CONF_NIGHT_LIGHT])
        cg.add(var.set_night_light_sensor(sens))
    if CONF_OUTPUT_LEVEL in config:
        sens = await sensor.new_sensor(config[CONF_OUTPUT_LEVEL])
        cg.add(var.set_output_level_sensor(sens))
    if CONF_RUN_HOURS in config:
        sens = await sensor.new_sensor(config[CONF_RUN_HOURS])
        cg.add(var.set_run_hours_sensor(sens))

    if CONF_POWER in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_POWER])
        cg.add(var.set_power_binary_sensor(sens))
    if CONF_TANK_REMOVED in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_TANK_REMOVED])
        cg.add(var.set_tank_removed_binary_sensor(sens))
    if CONF_WATER_EMPTY in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_WATER_EMPTY])
        cg.add(var.set_water_empty_binary_sensor(sens))
    if CONF_MIST_ACTIVE in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_MIST_ACTIVE])
        cg.add(var.set_mist_active_binary_sensor(sens))
    if CONF_DISPLAY in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_DISPLAY])
        cg.add(var.set_display_binary_sensor(sens))
    if CONF_TARGET_STOP_ACTIVE in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_TARGET_STOP_ACTIVE])
        cg.add(var.set_target_stop_active_binary_sensor(sens))
    if CONF_ERROR in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_ERROR])
        cg.add(var.set_error_binary_sensor(sens))
    if CONF_COMM_OK in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_COMM_OK])
        cg.add(var.set_comm_ok_binary_sensor(sens))

    if CONF_MODE in config:
        sens = await text_sensor.new_text_sensor(config[CONF_MODE])
        cg.add(var.set_mode_text_sensor(sens))
    if CONF_ERROR_TEXT in config:
        sens = await text_sensor.new_text_sensor(config[CONF_ERROR_TEXT])
        cg.add(var.set_error_text_sensor(sens))
    if CONF_COMM_STATE in config:
        sens = await text_sensor.new_text_sensor(config[CONF_COMM_STATE])
        cg.add(var.set_comm_state_text_sensor(sens))
    if CONF_COMPONENT_VERSION in config:
        sens = await text_sensor.new_text_sensor(config[CONF_COMPONENT_VERSION])
        cg.add(var.set_component_version_text_sensor(sens))
    if CONF_LAST_RX_FRAME in config:
        sens = await text_sensor.new_text_sensor(config[CONF_LAST_RX_FRAME])
        cg.add(var.set_last_rx_frame_text_sensor(sens))
    if CONF_LAST_TX_FRAME in config:
        sens = await text_sensor.new_text_sensor(config[CONF_LAST_TX_FRAME])
        cg.add(var.set_last_tx_frame_text_sensor(sens))

    if CONF_TX_FRAMES in config:
        sens = await sensor.new_sensor(config[CONF_TX_FRAMES])
        cg.add(var.set_tx_frames_sensor(sens))
    if CONF_RX_FRAMES in config:
        sens = await sensor.new_sensor(config[CONF_RX_FRAMES])
        cg.add(var.set_rx_frames_sensor(sens))
    if CONF_CHECKSUM_ERRORS in config:
        sens = await sensor.new_sensor(config[CONF_CHECKSUM_ERRORS])
        cg.add(var.set_checksum_errors_sensor(sens))
    if CONF_RX_TIMEOUTS in config:
        sens = await sensor.new_sensor(config[CONF_RX_TIMEOUTS])
        cg.add(var.set_rx_timeouts_sensor(sens))
    if CONF_UNKNOWN_FRAMES in config:
        sens = await sensor.new_sensor(config[CONF_UNKNOWN_FRAMES])
        cg.add(var.set_unknown_frames_sensor(sens))
    if CONF_NACKS in config:
        sens = await sensor.new_sensor(config[CONF_NACKS])
        cg.add(var.set_nacks_sensor(sens))
    if CONF_RETRIES in config:
        sens = await sensor.new_sensor(config[CONF_RETRIES])
        cg.add(var.set_retries_sensor(sens))
    if CONF_COMMAND_TIMEOUTS in config:
        sens = await sensor.new_sensor(config[CONF_COMMAND_TIMEOUTS])
        cg.add(var.set_command_timeouts_sensor(sens))

    if CONF_ON_POWER_BUTTON_HOLD_5S in config:
        await automation.build_automation(
            var.get_power_hold_5s_trigger(),
            [],
            config[CONF_ON_POWER_BUTTON_HOLD_5S],
        )
    if CONF_ON_POWER_BUTTON_HOLD_15S in config:
        await automation.build_automation(
            var.get_power_hold_15s_trigger(),
            [],
            config[CONF_ON_POWER_BUTTON_HOLD_15S],
        )
