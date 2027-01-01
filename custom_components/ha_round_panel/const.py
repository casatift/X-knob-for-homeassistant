"""Constants for the HA Round Panel integration."""

DOMAIN = "ha_round_panel"

EVENT_PANEL = "esphome.ha_round_panel_event"
SERVICE_SYNC_NOW = "sync_now"

CONF_DEVICE_NAME = "device_name"
CONF_CLOCK_SENSORS = "clock_sensors"
CONF_IDLE_TIMEOUT = "idle_timeout_s"
CONF_SLEEP_TIMEOUT = "sleep_timeout_s"
CONF_BRIGHTNESS = "brightness_pct"
CONF_ROOMS = "rooms"
CONF_NAME_OVERRIDES = "name_overrides"
CONF_PRESENCE_COOLDOWN = "presence_cooldown_s"

ROOM_ID = "id"
ROOM_NAME = "name"
ROOM_AREA_ID = "area_id"
ROOM_SCENES = "scenes"
ROOM_LIGHTS = "lights"
ROOM_COVERS = "covers"
ROOM_AIR = "air"
ROOM_PRESENCE = "presence"
ROOM_DEFAULT_ENTITY = "default_entity"

DEFAULT_DEVICE_NAME = "x-knob"
DEFAULT_IDLE_TIMEOUT = 20
DEFAULT_SLEEP_TIMEOUT = 60
DEFAULT_BRIGHTNESS = 85
DEFAULT_PRESENCE_COOLDOWN = 60

# Category indices (must match firmware/includes/round_panel_state.h)
CAT_SCENES = 1
CAT_LIGHTS = 2
CAT_COVERS = 3
CAT_AIR = 4

# Control types (must match firmware/includes/round_panel_state.h)
CTRL_SCENE = 0
CTRL_TOGGLE = 1
CTRL_DIMMER = 2
CTRL_DIMMER_CT = 3
CTRL_COVER = 4
CTRL_CLIMATE = 5
CTRL_FAN = 6
CTRL_DIMMER_RGB = 7
CTRL_DIMMER_CT_RGB = 8
CTRL_COVER_TILT = 9
CTRL_HUMIDIFIER = 10

MAX_ITEMS_PER_CAT = 12

HVAC_MODE_ZH = {
    "off": "关闭",
    "cool": "制冷",
    "heat": "制热",
    "auto": "自动",
    "heat_cool": "自动",
    "fan_only": "送风",
    "dry": "除湿",
}
