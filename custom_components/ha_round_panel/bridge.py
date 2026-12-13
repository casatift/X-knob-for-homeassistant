"""Bidirectional state/event bridge between Home Assistant and ESP32-2424S012C round panel."""

from __future__ import annotations

import logging
from typing import Any

from .const import (
    CAT_AIR,
    CAT_COVERS,
    CAT_LIGHTS,
    CAT_SCENES,
    CONF_BRIGHTNESS,
    CONF_CLOCK_SENSORS,
    CONF_DEVICE_NAME,
    CONF_IDLE_TIMEOUT,
    CONF_ROOMS,
    CONF_SLEEP_TIMEOUT,
    CTRL_CLIMATE,
    CTRL_COVER,
    CTRL_DIMMER,
    CTRL_DIMMER_CT,
    CTRL_FAN,
    CTRL_SCENE,
    CTRL_TOGGLE,
    DEFAULT_BRIGHTNESS,
    DEFAULT_DEVICE_NAME,
    DEFAULT_IDLE_TIMEOUT,
    DEFAULT_SLEEP_TIMEOUT,
    EVENT_PANEL,
    HVAC_MODE_ZH,
    MAX_ITEMS_PER_CAT,
    ROOM_AIR,
    ROOM_COVERS,
    ROOM_ID,
    ROOM_LIGHTS,
    ROOM_NAME,
    ROOM_SCENES,
)

_LOGGER = logging.getLogger(__name__)


def normalize_service_prefix(device_name: str) -> str:
    """Convert ESPHome device_name (e.g. 'round-panel') to HA service prefix ('round_panel')."""
    return device_name.strip().lower().replace("-", "_").replace(" ", "_")


def shorten_entity_name(friendly_name: str, room_name: str, max_len: int = 8) -> str:
    """Strip leading room name prefix so labels fit cleanly on a 1.28-inch round screen."""
    name = (friendly_name or "").strip()
    room = (room_name or "").strip()
    if room and name.startswith(room) and len(name) > len(room):
        stripped = name[len(room) :].lstrip(" _-·的")
        if stripped:
            name = stripped
    if len(name) > max_len:
        name = name[:max_len]
    return name or friendly_name or "设备"


def infer_scene_icon(name: str) -> str:
    """Pick an appropriate MDI icon key from scene/script name."""
    if any(k in name for k in ("睡", "晚安", "就寝", "夜")):
        return "sleep"
    if any(k in name for k in ("影", "电影", "观影")):
        return "movie"
    if any(k in name for k in ("离家", "外出", "布防")):
        return "away"
    if any(k in name for k in ("回家", "迎宾")):
        return "home"
    return "scene"


def classify_entity_state(
    entity_id: str,
    state_str: str | None,
    attributes: dict[str, Any] | None,
    room_name: str,
) -> dict[str, Any]:
    """Convert a Home Assistant entity state into the compact firmware item payload."""
    attrs = attributes or {}
    domain = entity_id.split(".", 1)[0] if "." in entity_id else ""
    friendly = attrs.get("friendly_name") or entity_id
    short_name = shorten_entity_name(str(friendly), room_name)
    st = (state_str or "off").lower()

    if domain in ("scene", "script"):
        return {
            "item_id": entity_id,
            "name": short_name,
            "icon": infer_scene_icon(short_name),
            "ctrl_type": CTRL_SCENE,
            "is_on": False,
            "value": 0,
            "aux_value": 0,
            "mode_text": "点击执行",
        }

    if domain == "light":
        color_modes = {str(m).lower() for m in (attrs.get("supported_color_modes") or [])}
        if "color_temp" in color_modes:
            ctrl_type = CTRL_DIMMER_CT
        elif color_modes - {"onoff", "unknown"}:
            ctrl_type = CTRL_DIMMER
        else:
            ctrl_type = CTRL_TOGGLE

        is_on = st == "on"
        raw_bri = attrs.get("brightness")
        bri_pct = int(round((float(raw_bri) / 255.0) * 100)) if raw_bri is not None else (100 if is_on else 0)
        bri_pct = max(0, min(100, bri_pct))

        min_k = int(round(float(attrs.get("min_color_temp_kelvin") or 2700)))
        max_k = int(round(float(attrs.get("max_color_temp_kelvin") or 6500)))
        cur_k = attrs.get("color_temp_kelvin")
        if cur_k is not None:
            ct_kelvin = max(min_k, min(max_k, int(round(float(cur_k)))))
        else:
            ct_kelvin = 4000

        return {
            "item_id": entity_id,
            "name": short_name,
            "icon": "light",
            "ctrl_type": ctrl_type,
            "is_on": is_on,
            "value": bri_pct,
            "aux_value": ct_kelvin,
            "mode_text": "开启" if is_on else "关闭",
        }

    if domain == "cover":
        pos = attrs.get("current_position")
        if pos is None:
            pos_int = 100 if st in ("open", "opening") else 0
        else:
            pos_int = max(0, min(100, int(round(float(pos)))))
        is_on = pos_int > 0 or st == "open"
        if pos_int >= 98:
            mode_text = "全开"
        elif pos_int <= 2:
            mode_text = "全关"
        else:
            mode_text = "半开"
        return {
            "item_id": entity_id,
            "name": short_name,
            "icon": "curtain",
            "ctrl_type": CTRL_COVER,
            "is_on": is_on,
            "value": pos_int,
            "aux_value": 0,
            "mode_text": mode_text,
        }

    if domain == "climate":
        is_on = st not in ("off", "unavailable", "unknown")
        target_t = attrs.get("temperature")
        cur_t = attrs.get("current_temperature")
        val_x10 = int(round(float(target_t) * 10)) if target_t is not None else 240
        val_x10 = max(160, min(300, val_x10))
        aux_x10 = int(round(float(cur_t) * 10)) if cur_t is not None else 0
        return {
            "item_id": entity_id,
            "name": short_name,
            "icon": "ac",
            "ctrl_type": CTRL_CLIMATE,
            "is_on": is_on,
            "value": val_x10,
            "aux_value": aux_x10,
            "mode_text": HVAC_MODE_ZH.get(st, "运行" if is_on else "关闭"),
        }

    if domain in ("fan", "humidifier"):
        is_on = st == "on"
        pct = attrs.get("percentage")
        val = max(0, min(100, int(round(float(pct))))) if pct is not None else (100 if is_on else 0)
        icon = "fresh_air" if any(k in short_name for k in ("新风", "净化", "空气")) else "fan"
        return {
            "item_id": entity_id,
            "name": short_name,
            "icon": icon,
            "ctrl_type": CTRL_FAN,
            "is_on": is_on,
            "value": val,
            "aux_value": 0,
            "mode_text": "开启" if is_on else "关闭",
        }

    # Default: switch / input_boolean / generic toggle
    is_on = st == "on"
    return {
        "item_id": entity_id,
        "name": short_name,
        "icon": "switch",
        "ctrl_type": CTRL_TOGGLE,
        "is_on": is_on,
        "value": 100 if is_on else 0,
        "aux_value": 0,
        "mode_text": "开启" if is_on else "关闭",
    }


def format_clock_sensor_line(hass: Any, sensor_ids: list[str]) -> str:
    """Format up to 2 sensor states for the standby clock footer."""
    parts: list[str] = []
    for eid in sensor_ids[:2]:
        st = hass.states.get(eid)
        if st is None or st.state in ("unknown", "unavailable"):
            continue
        unit = st.attributes.get("unit_of_measurement", "")
        val = st.state
        try:
            num = float(val)
            val = f"{num:.1f}" if abs(num - round(num)) >= 0.05 else f"{int(round(num))}"
        except (TypeError, ValueError):
            pass
        parts.append(f"{val}{unit}")
    return "  ".join(parts) if parts else "已连接 HA"


class RoundPanelBridge:
    """Manages state sync and event handling for one ESP32-2424S012C panel."""

    def __init__(self, hass: Any, config: dict[str, Any]) -> None:
        self.hass = hass
        self.config = config
        self.device_name: str = config.get(CONF_DEVICE_NAME, DEFAULT_DEVICE_NAME)
        self.service_prefix: str = normalize_service_prefix(self.device_name)
        self.rooms: list[dict[str, Any]] = list(config.get(CONF_ROOMS, []))
        self.clock_sensors: list[str] = list(config.get(CONF_CLOCK_SENSORS, []))
        self.current_room_idx: int = 0
        self._unsubs: list[Any] = []

    def _all_tracked_entities(self) -> list[str]:
        entities: set[str] = set(self.clock_sensors)
        for room in self.rooms:
            for key in (ROOM_SCENES, ROOM_LIGHTS, ROOM_COVERS, ROOM_AIR):
                entities.update(room.get(key, []))
        return sorted(entities)

    def _current_room(self) -> dict[str, Any] | None:
        if not self.rooms:
            return None
        self.current_room_idx %= len(self.rooms)
        return self.rooms[self.current_room_idx]

    def _room_entity_set(self, room: dict[str, Any]) -> set[str]:
        out: set[str] = set()
        for key in (ROOM_SCENES, ROOM_LIGHTS, ROOM_COVERS, ROOM_AIR):
            out.update(room.get(key, []))
        return out

    async def async_start(self) -> None:
        """Register state and ESPHome event listeners, then push initial state if online."""
        from homeassistant.helpers.event import async_track_state_change_event

        tracked = self._all_tracked_entities()
        if tracked:
            self._unsubs.append(
                async_track_state_change_event(self.hass, tracked, self._async_on_state_change)
            )
        self._unsubs.append(
            self.hass.bus.async_listen(EVENT_PANEL, self._async_on_panel_event)
        )
        await self.async_sync_all(keep_position=True)

    async def async_stop(self) -> None:
        """Detach all listeners."""
        for unsub in self._unsubs:
            unsub()
        self._unsubs.clear()

    async def _async_call_esphome(
        self, action_suffix: str, data: dict[str, Any], blocking: bool = False
    ) -> bool:
        service_name = f"{self.service_prefix}_{action_suffix}"
        if not self.hass.services.has_service("esphome", service_name):
            _LOGGER.debug("ESPHome service esphome.%s not available (panel offline)", service_name)
            return False
        await self.hass.services.async_call("esphome", service_name, data, blocking=blocking)
        return True

    async def async_push_clock_meta(self) -> None:
        room = self._current_room()
        room_name = room.get(ROOM_NAME, "未配置") if room else "未配置"
        line1 = format_clock_sensor_line(self.hass, self.clock_sensors)
        await self._async_call_esphome(
            "set_clock_meta",
            {
                "line1": line1,
                "room_name": room_name,
                "room_index": self.current_room_idx,
                "room_count": max(1, len(self.rooms)),
                "idle_timeout_s": int(self.config.get(CONF_IDLE_TIMEOUT, DEFAULT_IDLE_TIMEOUT)),
                "sleep_timeout_s": int(self.config.get(CONF_SLEEP_TIMEOUT, DEFAULT_SLEEP_TIMEOUT)),
                "brightness_pct": int(self.config.get(CONF_BRIGHTNESS, DEFAULT_BRIGHTNESS)),
            },
        )

    async def async_push_current_room(self, keep_position: bool = True) -> None:
        room = self._current_room()
        if room is None:
            await self._async_call_esphome(
                "set_room_begin",
                {"room_id": "", "room_name": "请配置房间", "room_index": 0, "room_count": 1},
            )
            await self._async_call_esphome("set_room_commit", {"keep_position": False})
            return

        room_id = str(room.get(ROOM_ID, "room_0"))
        room_name = str(room.get(ROOM_NAME, "房间"))
        ok = await self._async_call_esphome(
            "set_room_begin",
            {
                "room_id": room_id,
                "room_name": room_name,
                "room_index": self.current_room_idx,
                "room_count": len(self.rooms),
            },
            blocking=True,
        )
        if not ok:
            return

        cat_map = [
            (CAT_SCENES, room.get(ROOM_SCENES, [])),
            (CAT_LIGHTS, room.get(ROOM_LIGHTS, [])),
            (CAT_COVERS, room.get(ROOM_COVERS, [])),
            (CAT_AIR, room.get(ROOM_AIR, [])),
        ]
        for cat_num, entity_ids in cat_map:
            idx = 0
            for entity_id in entity_ids:
                if idx >= MAX_ITEMS_PER_CAT:
                    break
                st = self.hass.states.get(entity_id)
                domain = entity_id.split(".", 1)[0] if "." in entity_id else ""
                if cat_num == CAT_SCENES and domain in ("input_select", "select"):
                    options = list((st.attributes or {}).get("options") or []) if st else []
                    cur_opt = str(st.state) if st else ""
                    for opt in options:
                        if idx >= MAX_ITEMS_PER_CAT:
                            break
                        opt_str = str(opt)
                        is_active = (opt_str == cur_opt)
                        await self._async_call_esphome(
                            "set_room_item",
                            {
                                "cat": cat_num,
                                "idx": idx,
                                "item_id": f"select_opt::{entity_id}::{opt_str}",
                                "name": shorten_entity_name(opt_str, room_name),
                                "icon": infer_scene_icon(opt_str),
                                "ctrl_type": CTRL_SCENE,
                                "is_on": is_active,
                                "value": 0,
                                "aux_value": 0,
                                "mode_text": "当前场景" if is_active else "按下执行",
                            },
                            blocking=True,
                        )
                        idx += 1
                    continue

                payload = classify_entity_state(
                    entity_id,
                    st.state if st else None,
                    dict(st.attributes) if st else None,
                    room_name,
                )
                await self._async_call_esphome(
                    "set_room_item",
                    {
                        "cat": cat_num,
                        "idx": idx,
                        **payload,
                    },
                    blocking=True,
                )
                idx += 1

        await self._async_call_esphome("set_room_commit", {"keep_position": keep_position}, blocking=True)

    async def async_sync_all(self, keep_position: bool = True) -> None:
        await self.async_push_clock_meta()
        await self.async_push_current_room(keep_position=keep_position)

    async def _async_on_state_change(self, event: Any) -> None:
        entity_id = event.data.get("entity_id")
        new_state = event.data.get("new_state")
        if not entity_id:
            return

        if entity_id in self.clock_sensors:
            await self.async_push_clock_meta()

        room = self._current_room()
        if room and entity_id in self._room_entity_set(room):
            domain = entity_id.split(".", 1)[0] if "." in entity_id else ""
            if domain in ("input_select", "select") and entity_id in room.get(ROOM_SCENES, []):
                options = list((new_state.attributes or {}).get("options") or []) if new_state else []
                cur_opt = str(new_state.state) if new_state else ""
                for opt in options[:MAX_ITEMS_PER_CAT]:
                    opt_str = str(opt)
                    is_active = (opt_str == cur_opt)
                    await self._async_call_esphome(
                        "update_item_state",
                        {
                            "item_id": f"select_opt::{entity_id}::{opt_str}",
                            "is_on": is_active,
                            "value": 0,
                            "aux_value": 0,
                            "mode_text": "当前场景" if is_active else "按下执行",
                        },
                    )
                return

            room_name = str(room.get(ROOM_NAME, ""))
            payload = classify_entity_state(
                entity_id,
                new_state.state if new_state else None,
                dict(new_state.attributes) if new_state else None,
                room_name,
            )
            await self._async_call_esphome(
                "update_item_state",
                {
                    "item_id": entity_id,
                    "is_on": payload["is_on"],
                    "value": payload["value"],
                    "aux_value": payload["aux_value"],
                    "mode_text": payload["mode_text"],
                },
            )

    async def _async_on_panel_event(self, event: Any) -> None:
        data = event.data or {}
        if data.get("device") != self.device_name:
            return

        action = str(data.get("action", ""))
        item_id = str(data.get("item_id", ""))
        raw_val = str(data.get("value", ""))

        if action == "sync_request":
            await self.async_sync_all(keep_position=True)
            return

        if action == "room_step":
            if len(self.rooms) > 1:
                try:
                    delta = int(raw_val)
                except ValueError:
                    delta = 1
                self.current_room_idx = (self.current_room_idx + delta) % len(self.rooms)
                await self.async_push_clock_meta()
                await self.async_push_current_room(keep_position=False)
            return

        if not item_id or "." not in item_id:
            return

        domain = item_id.split(".", 1)[0]

        if action == "trigger":
            if item_id.startswith("select_opt::"):
                parts = item_id.split("::", 2)
                if len(parts) == 3:
                    sel_eid, opt_val = parts[1], parts[2]
                    sel_dom = sel_eid.split(".", 1)[0]
                    if sel_dom in ("input_select", "select"):
                        await self.hass.services.async_call(
                            sel_dom, "select_option", {"entity_id": sel_eid, "option": opt_val}
                        )
                return
            if domain == "scene":
                await self.hass.services.async_call("scene", "turn_on", {"entity_id": item_id})
            elif domain == "script":
                await self.hass.services.async_call("script", "turn_on", {"entity_id": item_id})
            return

        if action == "toggle":
            if domain == "climate":
                st = self.hass.states.get(item_id)
                cur = (st.state if st else "off").lower()
                if cur == "off":
                    await self.hass.services.async_call("climate", "turn_on", {"entity_id": item_id})
                else:
                    await self.hass.services.async_call("climate", "turn_off", {"entity_id": item_id})
            elif domain in ("light", "switch", "fan", "humidifier", "input_boolean"):
                await self.hass.services.async_call(domain, "toggle", {"entity_id": item_id})
            return

        if action == "set_value":
            try:
                val = int(raw_val)
            except ValueError:
                return
            if domain == "light":
                if val <= 0:
                    await self.hass.services.async_call("light", "turn_off", {"entity_id": item_id})
                else:
                    await self.hass.services.async_call(
                        "light", "turn_on", {"entity_id": item_id, "brightness_pct": max(1, min(100, val))}
                    )
            elif domain == "cover":
                await self.hass.services.async_call(
                    "cover", "set_cover_position", {"entity_id": item_id, "position": max(0, min(100, val))}
                )
            elif domain == "climate":
                temp_f = (val / 10.0) if val >= 100 else float(val)
                temp_f = max(16.0, min(30.0, round(temp_f * 2.0) / 2.0))
                await self.hass.services.async_call(
                    "climate", "set_temperature", {"entity_id": item_id, "temperature": temp_f}
                )
            elif domain in ("switch", "input_boolean"):
                await self.hass.services.async_call(
                    domain, "turn_off" if val <= 0 else "turn_on", {"entity_id": item_id}
                )
            elif domain == "fan":
                if val <= 0:
                    await self.hass.services.async_call("fan", "turn_off", {"entity_id": item_id})
                else:
                    await self.hass.services.async_call(
                        "fan", "set_percentage", {"entity_id": item_id, "percentage": max(1, min(100, val))}
                    )
            return

        if action == "set_aux" and domain == "light":
            try:
                raw_int = int(raw_val)
            except ValueError:
                return
            st = self.hass.states.get(item_id)
            attrs = st.attributes if st else {}
            min_k = int(round(float(attrs.get("min_color_temp_kelvin") or 2700)))
            max_k = int(round(float(attrs.get("max_color_temp_kelvin") or 6500)))
            if raw_int >= 1000:
                kelvin = max(min_k, min(max_k, raw_int))
            else:
                pct = max(0, min(100, raw_int))
                kelvin = int(round(min_k + (pct / 100.0) * (max_k - min_k)))
            await self.hass.services.async_call(
                "light", "turn_on", {"entity_id": item_id, "color_temp_kelvin": kelvin}
            )
            return

        if action == "cover_cmd" and domain == "cover":
            svc_map = {"open": "open_cover", "stop": "stop_cover", "close": "close_cover"}
            svc = svc_map.get(raw_val)
            if svc:
                await self.hass.services.async_call("cover", svc, {"entity_id": item_id})
            return

        if action == "climate_mode" and domain == "climate":
            if raw_val:
                await self.hass.services.async_call(
                    "climate", "set_hvac_mode", {"entity_id": item_id, "hvac_mode": raw_val}
                )
            return

        if action == "climate_fan" and domain == "climate":
            if not raw_val:
                return
            st = self.hass.states.get(item_id)
            modes = list((st.attributes or {}).get("fan_modes") or []) if st else []
            chosen = raw_val
            if modes:
                low_map = {str(m).lower(): str(m) for m in modes}
                if raw_val.lower() in low_map:
                    chosen = low_map[raw_val.lower()]
                else:
                    # Smart brand-agnostic mapping (auto / low / medium / high)
                    aliases = {
                        "auto": ("auto", "自动"),
                        "low": ("low", "quiet", "silent", "1", "低", "弱", "微", "静"),
                        "medium": ("med", "mid", "2", "3", "中"),
                        "high": ("high", "max", "strong", "turbo", "4", "5", "高", "强"),
                    }
                    keys = aliases.get(raw_val.lower(), (raw_val.lower(),))
                    matched = next(
                        (str(m) for m in modes if any(k in str(m).lower() for k in keys)),
                        None,
                    )
                    if matched is not None:
                        chosen = matched
                    else:
                        idx_ratio = {"auto": 0.0, "low": 0.25, "medium": 0.6, "high": 1.0}.get(
                            raw_val.lower(), 0.5
                        )
                        chosen = str(modes[min(len(modes) - 1, int(round(idx_ratio * (len(modes) - 1))))])
            await self.hass.services.async_call(
                "climate", "set_fan_mode", {"entity_id": item_id, "fan_mode": chosen}
            )
