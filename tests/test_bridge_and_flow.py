"""Unit tests for HA Round Panel bridge logic (no live HA or hardware required)."""

from __future__ import annotations

import asyncio
import importlib.util
from pathlib import Path
import sys
import types
import unittest

COMP_DIR = Path(__file__).resolve().parent.parent / "custom_components" / "ha_round_panel"

# Provide lightweight stub for homeassistant.helpers.event so bridge.py can be imported standalone
ha_mod = types.ModuleType("homeassistant")
ha_helpers = types.ModuleType("homeassistant.helpers")
ha_event = types.ModuleType("homeassistant.helpers.event")


def _stub_track(hass, entity_ids, callback):
    hass._tracked.append((list(entity_ids), callback))
    return lambda: None


ha_event.async_track_state_change_event = _stub_track
sys.modules.setdefault("homeassistant", ha_mod)
sys.modules.setdefault("homeassistant.helpers", ha_helpers)
sys.modules.setdefault("homeassistant.helpers.event", ha_event)

pkg = types.ModuleType("ha_round_panel")
pkg.__path__ = [str(COMP_DIR)]
sys.modules["ha_round_panel"] = pkg

from ha_round_panel.bridge import (  # noqa: E402
    RoundPanelBridge,
    classify_entity_state,
    format_clock_sensor_line,
    normalize_service_prefix,
    shorten_entity_name,
)
from ha_round_panel.const import (  # noqa: E402
    CONF_CLOCK_SENSORS,
    CONF_DEVICE_NAME,
    CONF_PRESENCE_COOLDOWN,
    CONF_ROOMS,
    CTRL_CLIMATE,
    CTRL_COVER,
    CTRL_DIMMER_CT,
    CTRL_FAN,
    CTRL_HUMIDIFIER,
    CTRL_SCENE,
    CTRL_TOGGLE,
    EVENT_PANEL,
    ROOM_AIR,
    ROOM_COVERS,
    ROOM_DEFAULT_ENTITY,
    ROOM_ID,
    ROOM_LIGHTS,
    ROOM_NAME,
    ROOM_PRESENCE,
    ROOM_SCENES,
)


class FakeState:
    def __init__(self, state: str, attributes: dict | None = None) -> None:
        self.state = state
        self.attributes = attributes or {}


class FakeStates:
    def __init__(self, mapping: dict[str, FakeState]) -> None:
        self._map = mapping

    def get(self, entity_id: str):
        return self._map.get(entity_id)


class FakeServices:
    def __init__(self, available_esphome: set[str]) -> None:
        self.available_esphome = available_esphome
        self.calls: list[tuple[str, str, dict]] = []

    def has_service(self, domain: str, service: str) -> bool:
        if domain == "esphome":
            return service in self.available_esphome
        return True

    async def async_call(self, domain: str, service: str, data: dict, blocking: bool = False) -> None:
        self.calls.append((domain, service, dict(data)))


class FakeBus:
    def __init__(self) -> None:
        self.listeners: dict[str, list] = {}

    def async_listen(self, event_type: str, cb):
        self.listeners.setdefault(event_type, []).append(cb)
        return lambda: self.listeners[event_type].remove(cb)

    async def fire(self, event_type: str, data: dict) -> None:
        evt = types.SimpleNamespace(data=data)
        for cb in list(self.listeners.get(event_type, [])):
            await cb(evt)


class FakeHass:
    def __init__(self, states: dict[str, FakeState], esphome_services: set[str]) -> None:
        self.states = FakeStates(states)
        self.services = FakeServices(esphome_services)
        self.bus = FakeBus()
        self._tracked: list = []


class TestRoundPanelBridge(unittest.TestCase):
    def test_shorten_entity_name(self) -> None:
        self.assertEqual(shorten_entity_name("书房吸顶灯", "书房"), "吸顶灯")
        self.assertEqual(shorten_entity_name("书房_氛围灯", "书房"), "氛围灯")
        self.assertEqual(shorten_entity_name("书房的台灯", "书房"), "台灯")
        self.assertEqual(shorten_entity_name("书房", "书房"), "书房")
        self.assertEqual(shorten_entity_name("客厅主灯", "书房"), "客厅主灯")

    def test_normalize_service_prefix(self) -> None:
        self.assertEqual(normalize_service_prefix("round-panel"), "round_panel")
        self.assertEqual(normalize_service_prefix(" Studio-Knob "), "studio_knob")

    def test_classify_entities(self) -> None:
        s1 = classify_entity_state("scene.study_sleep", "scening", {"friendly_name": "书房睡眠"}, "书房")
        self.assertEqual(s1["ctrl_type"], CTRL_SCENE)
        self.assertEqual(s1["icon"], "sleep")
        self.assertEqual(s1["name"], "睡眠")

        l1 = classify_entity_state(
            "light.study_main",
            "on",
            {
                "friendly_name": "书房主灯",
                "supported_color_modes": ["color_temp"],
                "brightness": 204,
                "min_color_temp_kelvin": 2700,
                "max_color_temp_kelvin": 6500,
                "color_temp_kelvin": 4600,
            },
            "书房",
        )
        self.assertEqual(l1["ctrl_type"], CTRL_DIMMER_CT)
        self.assertEqual(l1["value"], 80)
        self.assertEqual(l1["aux_value"], 4600)
        self.assertTrue(l1["is_on"])

        c1 = classify_entity_state(
            "cover.study_curtain", "open", {"friendly_name": "书房纱帘", "current_position": 60}, "书房"
        )
        self.assertEqual(c1["ctrl_type"], CTRL_COVER)
        self.assertEqual(c1["value"], 60)
        self.assertEqual(c1["mode_text"], "半开")

        ac = classify_entity_state(
            "climate.study_ac",
            "cool",
            {"friendly_name": "书房空调", "temperature": 25, "current_temperature": 26.4},
            "书房",
        )
        self.assertEqual(ac["ctrl_type"], CTRL_CLIMATE)
        self.assertEqual(ac["value"], 250)
        self.assertEqual(ac["aux_value"], 264)
        self.assertEqual(ac["mode_text"], "制冷")

        fan = classify_entity_state(
            "fan.study_fresh", "on", {"friendly_name": "书房新风", "percentage": 40}, "书房"
        )
        self.assertEqual(fan["ctrl_type"], CTRL_FAN)
        self.assertEqual(fan["icon"], "fresh_air")
        self.assertEqual(fan["value"], 40)

        dehum = classify_entity_state(
            "humidifier.xiaomi_13l",
            "off",
            {
                "friendly_name": "米家智能除湿机 13L",
                "device_class": "dehumidifier",
                "min_humidity": 30,
                "max_humidity": 70,
                "humidity": 60,
                "current_humidity": 64,
                "mode": "sleep",
                "available_modes": ["智能模式", "sleep", "干衣模式"],
            },
            "工作室",
        )
        self.assertEqual(dehum["ctrl_type"], CTRL_HUMIDIFIER)
        self.assertEqual(dehum["icon"], "dehumidifier")
        self.assertEqual(dehum["value"], 60)
        self.assertEqual(dehum["aux_value"], 64)
        self.assertEqual(dehum["mode_text"], "30,70|sleep|智能模式,sleep,干衣模式")
        self.assertFalse(dehum["is_on"])

        sw = classify_entity_state("switch.study_plug", "off", {"friendly_name": "书房插座"}, "书房")
        self.assertEqual(sw["ctrl_type"], CTRL_TOGGLE)
        self.assertFalse(sw["is_on"])

    def test_bridge_sync_room_switch_and_actions(self) -> None:
        states = {
            "sensor.study_temp": FakeState("24.6", {"unit_of_measurement": "°C"}),
            "sensor.study_hum": FakeState("52.0", {"unit_of_measurement": "%"}),
            "scene.study_work": FakeState("unknown", {"friendly_name": "书房办公"}),
            "input_select.study_scene": FakeState("观影", {"friendly_name": "书房场景", "options": ["明亮", "观影", "睡眠"]}),
            "light.study_main": FakeState(
                "on", {"friendly_name": "书房主灯", "supported_color_modes": ["brightness"], "brightness": 128}
            ),
            "climate.living_ac": FakeState(
                "cool",
                {
                    "friendly_name": "客厅空调",
                    "temperature": 24,
                    "current_temperature": 26,
                    "fan_modes": ["Auto", "Low", "Medium", "High"],
                },
            ),
        }
        esphome_svcs = {
            "round_panel_set_clock_meta",
            "round_panel_set_room_begin",
            "round_panel_set_room_item",
            "round_panel_set_room_commit",
            "round_panel_update_item_state",
        }
        hass = FakeHass(states, esphome_svcs)
        cfg = {
            CONF_DEVICE_NAME: "round-panel",
            CONF_CLOCK_SENSORS: ["sensor.study_temp", "sensor.study_hum"],
            CONF_ROOMS: [
                {
                    ROOM_ID: "r1",
                    ROOM_NAME: "书房",
                    ROOM_SCENES: ["scene.study_work", "input_select.study_scene"],
                    ROOM_LIGHTS: ["light.study_main"],
                    ROOM_COVERS: [],
                    ROOM_AIR: [],
                },
                {
                    ROOM_ID: "r2",
                    ROOM_NAME: "客厅",
                    ROOM_SCENES: [],
                    ROOM_LIGHTS: [],
                    ROOM_COVERS: [],
                    ROOM_AIR: ["climate.living_ac"],
                },
            ],
        }
        bridge = RoundPanelBridge(hass, cfg)

        async def _run():
            await bridge.async_start()
            # Initial sync pushed clock meta + room 0 ("书房")
            clock_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_clock_meta"]
            self.assertEqual(len(clock_calls), 1)
            self.assertEqual(clock_calls[0][2]["line1"], "24.6°C  52%")

            item_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_room_item"]
            self.assertEqual(len(item_calls), 5)
            self.assertEqual(item_calls[0][2]["name"], "办公")
            self.assertEqual(item_calls[1][2]["name"], "明亮")
            self.assertEqual(item_calls[2][2]["name"], "观影")
            self.assertTrue(item_calls[2][2]["is_on"])
            self.assertEqual(item_calls[3][2]["name"], "睡眠")
            self.assertEqual(item_calls[4][2]["name"], "主灯")

            # Simulate room swipe right -> switches to room 1 ("客厅")
            hass.services.calls.clear()
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "room_step", "item_id": "", "value": "1"}
            )
            begin_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_room_begin"]
            self.assertEqual(begin_calls[0][2]["room_name"], "客厅")

            # Simulate triggering scene, dimming light, setting AC temperature
            hass.services.calls.clear()
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "trigger", "item_id": "scene.study_work", "value": ""}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "trigger", "item_id": "select_opt::input_select.study_scene::睡眠", "value": ""}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "set_value", "item_id": "light.study_main", "value": "75"}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "set_value", "item_id": "climate.living_ac", "value": "235"}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "climate_mode", "item_id": "climate.living_ac", "value": "heat"}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "climate_fan", "item_id": "climate.living_ac", "value": "high"}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "set_value", "item_id": "switch.study_plug", "value": "100"}
            )
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "set_value", "item_id": "switch.study_plug", "value": "0"}
            )
            self.assertEqual(
                hass.services.calls,
                [
                    ("scene", "turn_on", {"entity_id": "scene.study_work"}),
                    ("input_select", "select_option", {"entity_id": "input_select.study_scene", "option": "睡眠"}),
                    ("light", "turn_on", {"entity_id": "light.study_main", "brightness_pct": 75}),
                    ("climate", "set_temperature", {"entity_id": "climate.living_ac", "temperature": 23.5}),
                    ("climate", "set_hvac_mode", {"entity_id": "climate.living_ac", "hvac_mode": "heat"}),
                    ("climate", "set_fan_mode", {"entity_id": "climate.living_ac", "fan_mode": "High"}),
                    ("switch", "turn_on", {"entity_id": "switch.study_plug"}),
                    ("switch", "turn_off", {"entity_id": "switch.study_plug"}),
                ],
            )

        asyncio.run(_run())

    def test_presence_auto_room_switch_and_cooldown(self) -> None:
        states = {
            "binary_sensor.study_radar": FakeState("off"),
            "binary_sensor.living_radar": FakeState("off"),
            "light.study_main": FakeState("on", {"friendly_name": "书房主灯", "supported_color_modes": ["onoff"]}),
            "light.living_main": FakeState("off", {"friendly_name": "客厅主灯", "supported_color_modes": ["onoff"]}),
        }
        esphome_svcs = {
            "round_panel_set_clock_meta",
            "round_panel_set_room_begin",
            "round_panel_set_room_item",
            "round_panel_set_room_commit",
            "round_panel_update_item_state",
        }
        hass = FakeHass(states, esphome_svcs)
        cfg = {
            CONF_DEVICE_NAME: "round-panel",
            CONF_PRESENCE_COOLDOWN: 60,
            CONF_ROOMS: [
                {
                    ROOM_ID: "r1",
                    ROOM_NAME: "书房",
                    ROOM_SCENES: [],
                    ROOM_LIGHTS: ["light.study_main"],
                    ROOM_COVERS: [],
                    ROOM_AIR: [],
                    ROOM_PRESENCE: ["binary_sensor.study_radar"],
                },
                {
                    ROOM_ID: "r2",
                    ROOM_NAME: "客厅",
                    ROOM_SCENES: [],
                    ROOM_LIGHTS: ["light.living_main"],
                    ROOM_COVERS: [],
                    ROOM_AIR: [],
                    ROOM_PRESENCE: ["binary_sensor.living_radar"],
                },
            ],
        }
        now = [1000.0]
        bridge = RoundPanelBridge(hass, cfg)
        bridge._monotonic = lambda: now[0]

        async def _fire_state(eid: str, old_val: str | None, new_val: str) -> None:
            evt = types.SimpleNamespace(
                data={
                    "entity_id": eid,
                    "old_state": None if old_val is None else FakeState(old_val),
                    "new_state": FakeState(new_val),
                }
            )
            await bridge._async_on_state_change(evt)

        async def _run():
            await bridge.async_start()
            self.assertIn("binary_sensor.living_radar", hass._tracked[0][0])
            self.assertEqual(bridge.current_room_idx, 0)

            # 1. Presence off -> on in 客厅 switches default room to 客厅
            hass.services.calls.clear()
            await _fire_state("binary_sensor.living_radar", "off", "on")
            self.assertEqual(bridge.current_room_idx, 1)
            begin_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_room_begin"]
            self.assertEqual(len(begin_calls), 1)
            self.assertEqual(begin_calls[0][2]["room_name"], "客厅")

            # 2. Presence on -> off or unavailable -> on does NOT switch room
            hass.services.calls.clear()
            await _fire_state("binary_sensor.living_radar", "on", "off")
            await _fire_state("binary_sensor.study_radar", "unavailable", "on")
            self.assertEqual(bridge.current_room_idx, 1)
            self.assertEqual(hass.services.calls, [])

            # 3. Manual room switch activates 60s cooldown -> blocks radar auto-switch
            await hass.bus.fire(
                EVENT_PANEL, {"device": "round-panel", "action": "room_select", "item_id": "", "value": "0"}
            )
            self.assertEqual(bridge.current_room_idx, 0)
            hass.services.calls.clear()
            now[0] += 30.0
            await _fire_state("binary_sensor.living_radar", "off", "on")
            self.assertEqual(bridge.current_room_idx, 0)
            self.assertEqual(hass.services.calls, [])

            # 4. After cooldown expires (t + 61s), presence off -> on switches again
            now[0] += 31.0
            await _fire_state("binary_sensor.living_radar", "off", "on")
            self.assertEqual(bridge.current_room_idx, 1)
            begin_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_room_begin"]
            self.assertEqual(begin_calls[0][2]["room_name"], "客厅")

        asyncio.run(_run())

    def test_four_clock_sensors_and_default_entity(self) -> None:
        states = {
            "sensor.s1": FakeState("24.6", {"unit_of_measurement": "°C"}),
            "sensor.s2": FakeState("52", {"unit_of_measurement": "%"}),
            "sensor.s3": FakeState("612", {"unit_of_measurement": "ppm"}),
            "sensor.s4": FakeState("18", {"unit_of_measurement": "µg/m³"}),
            "light.study_main": FakeState("on", {"friendly_name": "书房主灯", "supported_color_modes": ["brightness"], "brightness": 128}),
        }
        esphome_svcs = {
            "round_panel_set_clock_meta",
            "round_panel_set_room_begin",
            "round_panel_set_room_item",
            "round_panel_set_default_item",
            "round_panel_set_room_commit",
        }
        hass = FakeHass(states, esphome_svcs)
        self.assertEqual(
            format_clock_sensor_line(hass, ["sensor.s1", "sensor.s2", "sensor.s3", "sensor.s4"]),
            "24.6°C  52%|612ppm  18µg/m³",
        )
        self.assertEqual(
            format_clock_sensor_line(hass, ["sensor.s1", "sensor.s2", "sensor.s3"]),
            "24.6°C  52%|612ppm",
        )

        cfg = {
            CONF_DEVICE_NAME: "round-panel",
            CONF_CLOCK_SENSORS: ["sensor.s1", "sensor.s2", "sensor.s3", "sensor.s4"],
            CONF_ROOMS: [
                {
                    ROOM_ID: "r1",
                    ROOM_NAME: "书房",
                    ROOM_SCENES: [],
                    ROOM_LIGHTS: ["light.study_main"],
                    ROOM_COVERS: [],
                    ROOM_AIR: [],
                    ROOM_DEFAULT_ENTITY: "light.study_main",
                },
            ],
        }
        bridge = RoundPanelBridge(hass, cfg)

        async def _run():
            await bridge.async_start()
            clock_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_clock_meta"]
            self.assertEqual(clock_calls[0][2]["line1"], "24.6°C  52%|612ppm  18µg/m³")
            def_calls = [c for c in hass.services.calls if c[1] == "round_panel_set_default_item"]
            self.assertEqual(len(def_calls), 1)
            self.assertEqual(def_calls[0][2]["item_id"], "light.study_main")

        asyncio.run(_run())


if __name__ == "__main__":
    unittest.main()
