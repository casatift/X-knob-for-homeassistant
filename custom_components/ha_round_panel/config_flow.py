"""Wizard-style Config Flow and Options Flow for HA Round Panel."""

from __future__ import annotations

from copy import deepcopy
from typing import Any
import uuid

import voluptuous as vol

from homeassistant import config_entries
from homeassistant.core import callback
from homeassistant.helpers import area_registry as ar
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers import selector

from .const import (
    CONF_BRIGHTNESS,
    CONF_CLOCK_SENSORS,
    CONF_DEVICE_NAME,
    CONF_IDLE_TIMEOUT,
    CONF_NAME_OVERRIDES,
    CONF_PRESENCE_COOLDOWN,
    CONF_ROOMS,
    CONF_SLEEP_TIMEOUT,
    DEFAULT_BRIGHTNESS,
    DEFAULT_DEVICE_NAME,
    DEFAULT_IDLE_TIMEOUT,
    DEFAULT_PRESENCE_COOLDOWN,
    DEFAULT_SLEEP_TIMEOUT,
    DOMAIN,
    ROOM_AIR,
    ROOM_AREA_ID,
    ROOM_COVERS,
    ROOM_DEFAULT_ENTITY,
    ROOM_ID,
    ROOM_LIGHTS,
    ROOM_NAME,
    ROOM_PRESENCE,
    ROOM_SCENES,
)


def _discover_esphome_panel_devices(hass: Any) -> list[str]:
    """Auto-discover online X-Knob / Round Panel ESPHome devices by their set_clock_meta service."""
    suffix = "_set_clock_meta"
    found: set[str] = set()
    try:
        esphome_svcs = hass.services.async_services().get("esphome", {})
        for svc_name in esphome_svcs:
            if isinstance(svc_name, str) and svc_name.endswith(suffix):
                prefix = svc_name[: -len(suffix)]
                if prefix:
                    found.add(prefix.replace("_", "-"))
    except Exception:
        pass
    return sorted(found)


def _get_saved_wifis(hass: Any, device_name: str) -> list[str]:
    """Read saved Wi-Fi SSIDs published by the device's diagnostic text_sensor."""
    dev = (device_name or "").strip().lower()
    slug = dev.replace("-", "_")
    if not slug:
        return []
    tail = dev.rsplit("-", 1)[-1] if "-" in dev else ""
    mac_tail = tail if len(tail) == 6 and all(c in "0123456789abcdef" for c in tail) else ""

    candidate_entity_id: str | None = None
    for direct in (f"sensor.{slug}_saved_wi_fi_list", f"sensor.{slug}_saved_wifi_list"):
        if hass.states.get(direct) is not None:
            candidate_entity_id = direct
            break

    if candidate_entity_id is None:
        try:
            ent_reg = er.async_get(hass)
            for ent in ent_reg.entities.values():
                if ent.domain != "sensor" or ent.platform != "esphome":
                    continue
                uid = (ent.unique_id or "").lower()
                eid = (ent.entity_id or "").lower()
                if not ("saved_wi_fi_list" in eid or "saved_wifi" in eid or "saved wi-fi list" in uid or "saved_wifi" in uid):
                    continue
                # 1. Exact match via ESPHome config_entry device_name
                matched = False
                if ent.config_entry_id:
                    ce = hass.config_entries.async_get_entry(ent.config_entry_id)
                    if ce and str(ce.data.get("device_name", "")).strip().lower() == dev:
                        matched = True
                # 2. Fallback: match full slug or 6-hex MAC suffix
                if not matched:
                    uid_compact = uid.replace(":", "")
                    if dev in uid or slug in uid or slug in eid:
                        matched = True
                    elif mac_tail and (mac_tail in uid_compact or mac_tail in eid):
                        matched = True
                if matched:
                    candidate_entity_id = ent.entity_id
                    break
        except Exception:
            pass

    if not candidate_entity_id:
        return []
    st = hass.states.get(candidate_entity_id)
    if st is None or st.state in ("", "unknown", "unavailable", "none", "None"):
        return []
    return [s.strip() for s in str(st.state).split(",") if s.strip()]


def _device_name_selector(hass: Any, current_val: str | None = None) -> tuple[str, selector.SelectSelector]:
    """Build a dropdown selector of discovered X-Knobs while allowing manual entry."""
    discovered = _discover_esphome_panel_devices(hass)
    default_val = (current_val or "").strip() or (discovered[0] if discovered else DEFAULT_DEVICE_NAME)
    opts_list: list[str] = list(discovered)
    if default_val and default_val not in opts_list:
        opts_list.insert(0, default_val)
    sel = selector.SelectSelector(
        selector.SelectSelectorConfig(
            options=opts_list,
            mode=selector.SelectSelectorMode.DROPDOWN,
            custom_value=True,
        )
    )
    return default_val, sel


def _room_entities_schema(defaults: dict[str, Any]) -> vol.Schema:
    default_ent = (defaults.get(ROOM_DEFAULT_ENTITY) or "").strip()
    default_ent_key = (
        vol.Optional(ROOM_DEFAULT_ENTITY, description={"suggested_value": default_ent})
        if default_ent
        else vol.Optional(ROOM_DEFAULT_ENTITY)
    )
    return vol.Schema(
        {
            vol.Required(ROOM_NAME, default=defaults.get(ROOM_NAME, "")): selector.TextSelector(),
            vol.Optional(
                ROOM_SCENES, default=defaults.get(ROOM_SCENES, [])
            ): selector.EntitySelector(
                selector.EntitySelectorConfig(
                    domain=["scene", "script", "input_select", "select"], multiple=True
                )
            ),
            vol.Optional(
                ROOM_LIGHTS, default=defaults.get(ROOM_LIGHTS, [])
            ): selector.EntitySelector(
                selector.EntitySelectorConfig(domain=["light", "switch"], multiple=True)
            ),
            vol.Optional(
                ROOM_COVERS, default=defaults.get(ROOM_COVERS, [])
            ): selector.EntitySelector(
                selector.EntitySelectorConfig(domain=["cover"], multiple=True)
            ),
            vol.Optional(
                ROOM_AIR, default=defaults.get(ROOM_AIR, [])
            ): selector.EntitySelector(
                selector.EntitySelectorConfig(
                    domain=["climate", "fan", "humidifier"], multiple=True
                )
            ),
            vol.Optional(
                ROOM_PRESENCE, default=defaults.get(ROOM_PRESENCE, [])
            ): selector.EntitySelector(
                selector.EntitySelectorConfig(
                    domain=["binary_sensor", "input_boolean"], multiple=True
                )
            ),
            default_ent_key: selector.EntitySelector(
                selector.EntitySelectorConfig(
                    domain=["light", "switch", "cover", "climate", "fan", "humidifier"],
                    multiple=False,
                )
            ),
        }
    )


class HARoundPanelConfigFlow(config_entries.ConfigFlow, domain=DOMAIN):
    """Handle initial setup of an HA Round Panel."""

    VERSION = 1

    async def async_step_user(self, user_input: dict[str, Any] | None = None):
        if user_input is not None:
            device_name = user_input[CONF_DEVICE_NAME].strip()
            await self.async_set_unique_id(f"{DOMAIN}_{device_name}")
            self._abort_if_unique_id_configured()

            title = user_input.pop("title", "").strip() or f"圆屏 ({device_name})"
            data = {
                CONF_DEVICE_NAME: device_name,
                CONF_CLOCK_SENSORS: user_input.get(CONF_CLOCK_SENSORS, []),
                CONF_IDLE_TIMEOUT: int(user_input.get(CONF_IDLE_TIMEOUT, DEFAULT_IDLE_TIMEOUT)),
                CONF_SLEEP_TIMEOUT: int(user_input.get(CONF_SLEEP_TIMEOUT, DEFAULT_SLEEP_TIMEOUT)),
                CONF_BRIGHTNESS: int(user_input.get(CONF_BRIGHTNESS, DEFAULT_BRIGHTNESS)),
                CONF_ROOMS: [],
            }
            return self.async_create_entry(title=title, data=data)

        default_dev, dev_selector = _device_name_selector(self.hass)
        schema = vol.Schema(
            {
                vol.Required("title", default="工作室圆屏"): selector.TextSelector(),
                vol.Required(CONF_DEVICE_NAME, default=default_dev): dev_selector,
                vol.Optional(CONF_CLOCK_SENSORS, default=[]): selector.EntitySelector(
                    selector.EntitySelectorConfig(domain=["sensor"], multiple=True)
                ),
                vol.Optional(CONF_IDLE_TIMEOUT, default=DEFAULT_IDLE_TIMEOUT): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=5, max=120, step=5, unit_of_measurement="s")
                ),
                vol.Optional(CONF_SLEEP_TIMEOUT, default=DEFAULT_SLEEP_TIMEOUT): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=15, max=600, step=15, unit_of_measurement="s")
                ),
                vol.Optional(CONF_BRIGHTNESS, default=DEFAULT_BRIGHTNESS): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=10, max=100, step=5, unit_of_measurement="%")
                ),
            }
        )
        return self.async_show_form(step_id="user", data_schema=schema)

    @staticmethod
    @callback
    def async_get_options_flow(config_entry: config_entries.ConfigEntry):
        return HARoundPanelOptionsFlow(config_entry)


class HARoundPanelOptionsFlow(config_entries.OptionsFlow):
    """Wizard-style per-room entity configuration flow."""

    def __init__(self, config_entry: config_entries.ConfigEntry) -> None:
        self._entry = config_entry
        self._merged: dict[str, Any] = deepcopy({**config_entry.data, **config_entry.options})
        self._draft_room_area_id: str | None = None
        self._draft_room_name: str = ""
        self._editing_room_id: str | None = None

    def _rooms(self) -> list[dict[str, Any]]:
        return list(self._merged.get(CONF_ROOMS, []))

    def _save_options(self):
        return self.async_create_entry(title="", data=self._merged)

    async def async_step_init(self, user_input: dict[str, Any] | None = None):
        """Top-level options menu."""
        menu_options = ["add_room"]
        if self._rooms():
            menu_options.append("manage_rooms")
            menu_options.append("rename_entities")
        menu_options.append("manage_wifi")
        menu_options.append("global_settings")
        return self.async_show_menu(step_id="init", menu_options=menu_options)

    # -------- Wizard: Add Room (Step 1: Pick Area or Custom Name -> Step 2: Pick Entities) --------
    async def async_step_add_room(self, user_input: dict[str, Any] | None = None):
        if user_input is not None:
            area_id = user_input.get(ROOM_AREA_ID) or None
            custom_name = (user_input.get(ROOM_NAME) or "").strip()
            resolved_name = custom_name
            if not resolved_name and area_id:
                area_reg = ar.async_get(self.hass)
                area = area_reg.async_get_area(area_id)
                if area:
                    resolved_name = area.name
            self._draft_room_area_id = area_id
            self._draft_room_name = resolved_name or f"房间{len(self._rooms()) + 1}"
            return await self.async_step_add_room_entities()

        schema = vol.Schema(
            {
                vol.Optional(ROOM_AREA_ID): selector.AreaSelector(),
                vol.Optional(ROOM_NAME, default=""): selector.TextSelector(),
            }
        )
        return self.async_show_form(step_id="add_room", data_schema=schema)

    async def async_step_add_room_entities(self, user_input: dict[str, Any] | None = None):
        if user_input is not None:
            rooms = self._rooms()
            rooms.append(
                {
                    ROOM_ID: uuid.uuid4().hex[:8],
                    ROOM_NAME: user_input[ROOM_NAME].strip() or self._draft_room_name,
                    ROOM_AREA_ID: self._draft_room_area_id,
                    ROOM_SCENES: list(user_input.get(ROOM_SCENES, [])),
                    ROOM_LIGHTS: list(user_input.get(ROOM_LIGHTS, [])),
                    ROOM_COVERS: list(user_input.get(ROOM_COVERS, [])),
                    ROOM_AIR: list(user_input.get(ROOM_AIR, [])),
                    ROOM_PRESENCE: list(user_input.get(ROOM_PRESENCE, [])),
                    ROOM_DEFAULT_ENTITY: (user_input.get(ROOM_DEFAULT_ENTITY) or "").strip(),
                }
            )
            self._merged[CONF_ROOMS] = rooms
            return self._save_options()

        return self.async_show_form(
            step_id="add_room_entities",
            data_schema=_room_entities_schema({ROOM_NAME: self._draft_room_name}),
        )

    # -------- Wizard: Manage Existing Rooms (Edit / Move Up / Delete) --------
    async def async_step_manage_rooms(self, user_input: dict[str, Any] | None = None):
        rooms = self._rooms()
        if not rooms:
            return await self.async_step_init()

        if user_input is not None:
            self._editing_room_id = user_input["room_id"]
            action = user_input.get("room_action", "edit")
            if action == "delete":
                self._merged[CONF_ROOMS] = [r for r in rooms if r.get(ROOM_ID) != self._editing_room_id]
                return self._save_options()
            if action == "move_up":
                idx = next((i for i, r in enumerate(rooms) if r.get(ROOM_ID) == self._editing_room_id), 0)
                if idx > 0:
                    rooms[idx - 1], rooms[idx] = rooms[idx], rooms[idx - 1]
                    self._merged[CONF_ROOMS] = rooms
                return self._save_options()
            return await self.async_step_edit_room_entities()

        room_opts = [
            selector.SelectOptionDict(
                value=str(r[ROOM_ID]),
                label=(
                    f"{i + 1}. {r[ROOM_NAME]} "
                    f"(场景{len(r.get(ROOM_SCENES, []))} / 灯{len(r.get(ROOM_LIGHTS, []))} / "
                    f"帘{len(r.get(ROOM_COVERS, []))} / 环境{len(r.get(ROOM_AIR, []))}"
                    + (f" / 雷达{len(r.get(ROOM_PRESENCE, []))}" if r.get(ROOM_PRESENCE) else "")
                    + ")"
                ),
            )
            for i, r in enumerate(rooms)
        ]
        action_opts = [
            selector.SelectOptionDict(value="edit", label="编辑房间实体"),
            selector.SelectOptionDict(value="move_up", label="上移一位（调整房间顺序）"),
            selector.SelectOptionDict(value="delete", label="删除该房间"),
        ]
        schema = vol.Schema(
            {
                vol.Required("room_id", default=room_opts[0]["value"]): selector.SelectSelector(
                    selector.SelectSelectorConfig(options=room_opts, mode=selector.SelectSelectorMode.LIST)
                ),
                vol.Required("room_action", default="edit"): selector.SelectSelector(
                    selector.SelectSelectorConfig(options=action_opts, mode=selector.SelectSelectorMode.DROPDOWN)
                ),
            }
        )
        return self.async_show_form(step_id="manage_rooms", data_schema=schema)

    async def async_step_edit_room_entities(self, user_input: dict[str, Any] | None = None):
        rooms = self._rooms()
        target = next((r for r in rooms if r.get(ROOM_ID) == self._editing_room_id), None)
        if target is None:
            return await self.async_step_init()

        if user_input is not None:
            target[ROOM_NAME] = user_input[ROOM_NAME].strip() or target[ROOM_NAME]
            target[ROOM_SCENES] = list(user_input.get(ROOM_SCENES, []))
            target[ROOM_LIGHTS] = list(user_input.get(ROOM_LIGHTS, []))
            target[ROOM_COVERS] = list(user_input.get(ROOM_COVERS, []))
            target[ROOM_AIR] = list(user_input.get(ROOM_AIR, []))
            target[ROOM_PRESENCE] = list(user_input.get(ROOM_PRESENCE, []))
            target[ROOM_DEFAULT_ENTITY] = (user_input.get(ROOM_DEFAULT_ENTITY) or "").strip()
            self._merged[CONF_ROOMS] = rooms
            return self._save_options()

        return self.async_show_form(
            step_id="edit_room_entities",
            data_schema=_room_entities_schema(target),
        )

    # -------- Rename Entity Display Aliases (Panel-Only) --------
    async def async_step_rename_entities(self, user_input: dict[str, Any] | None = None):
        overrides: dict[str, str] = dict(self._merged.get(CONF_NAME_OVERRIDES, {}) or {})
        if user_input is not None:
            eid = str(user_input.get("entity_id", "")).strip()
            new_name = str(user_input.get("custom_name", "")).strip()
            if eid:
                if new_name:
                    overrides[eid] = new_name[:10]
                else:
                    overrides.pop(eid, None)
                self._merged[CONF_NAME_OVERRIDES] = overrides
            return self._save_options()

        opts: list[selector.SelectOptionDict] = []
        seen: set[str] = set()
        for r in self._rooms():
            rname = str(r.get(ROOM_NAME, "房间"))
            for key in (ROOM_SCENES, ROOM_LIGHTS, ROOM_COVERS, ROOM_AIR):
                for eid in r.get(key, []):
                    if eid in seen:
                        continue
                    seen.add(eid)
                    st = self.hass.states.get(eid)
                    friendly = (st.attributes.get("friendly_name") if st else None) or eid
                    cur_alias = overrides.get(eid, "")
                    suffix = f" [已改名: {cur_alias}]" if cur_alias else ""
                    opts.append(
                        selector.SelectOptionDict(
                            value=eid,
                            label=f"{rname} · {friendly}{suffix}",
                        )
                    )
        if not opts:
            return await self.async_step_init()

        schema = vol.Schema(
            {
                vol.Required("entity_id", default=opts[0]["value"]): selector.SelectSelector(
                    selector.SelectSelectorConfig(options=opts, mode=selector.SelectSelectorMode.DROPDOWN)
                ),
                vol.Optional("custom_name", default=""): selector.TextSelector(),
            }
        )
        return self.async_show_form(step_id="rename_entities", data_schema=schema)

    # -------- Manage Device Multi-Wi-Fi (NVS) --------
    async def async_step_manage_wifi(self, user_input: dict[str, Any] | None = None):
        device_name = str(self._merged.get(CONF_DEVICE_NAME, DEFAULT_DEVICE_NAME)).strip()
        slug = device_name.lower().replace("-", "_")
        saved_wifis = _get_saved_wifis(self.hass, device_name)
        errors: dict[str, str] = {}

        if user_input is not None:
            action = str(user_input.get("wifi_action", "add")).strip()
            add_ssid = str(user_input.get("add_ssid", "") or "").strip()
            add_password = str(user_input.get("add_password", "") or "")
            remove_ssid = str(user_input.get("remove_ssid", "") or "").strip()

            svc_map = {
                "add": f"{slug}_add_wifi",
                "remove": f"{slug}_remove_wifi",
                "clear": f"{slug}_clear_saved_wifis",
            }
            svc_name = svc_map.get(action, "")

            if not svc_name or not self.hass.services.has_service("esphome", svc_name):
                errors["base"] = "wifi_service_unavailable"
            elif action == "add":
                if not add_ssid:
                    errors["add_ssid"] = "ssid_required"
                else:
                    await self.hass.services.async_call(
                        "esphome",
                        svc_name,
                        {"ssid": add_ssid, "password": add_password},
                        blocking=True,
                    )
                    return self._save_options()
            elif action == "remove":
                if not remove_ssid:
                    errors["remove_ssid"] = "ssid_required"
                else:
                    await self.hass.services.async_call(
                        "esphome",
                        svc_name,
                        {"ssid": remove_ssid},
                        blocking=True,
                    )
                    return self._save_options()
            elif action == "clear":
                await self.hass.services.async_call(
                    "esphome",
                    svc_name,
                    {},
                    blocking=True,
                )
                return self._save_options()

        action_opts = [
            selector.SelectOptionDict(value="add", label="添加 / 更新 Wi-Fi（最多保留 5 组）"),
            selector.SelectOptionDict(value="remove", label="删除指定的已保存 Wi-Fi"),
            selector.SelectOptionDict(value="clear", label="清空全部已保存 Wi-Fi"),
        ]
        remove_selector = selector.SelectSelector(
            selector.SelectSelectorConfig(
                options=saved_wifis,
                mode=selector.SelectSelectorMode.DROPDOWN,
                custom_value=True,
            )
        )
        schema_dict: dict[Any, Any] = {
            vol.Required("wifi_action", default="add"): selector.SelectSelector(
                selector.SelectSelectorConfig(
                    options=action_opts,
                    mode=selector.SelectSelectorMode.DROPDOWN,
                )
            ),
            vol.Optional("add_ssid", default=""): selector.TextSelector(),
            vol.Optional("add_password", default=""): selector.TextSelector(
                selector.TextSelectorConfig(type=selector.TextSelectorType.PASSWORD)
            ),
            vol.Optional(
                "remove_ssid",
                default=saved_wifis[0] if saved_wifis else "",
            ): remove_selector,
        }
        saved_text = "、".join(saved_wifis) if saved_wifis else "暂无记录（或设备未在线 / 未升级固件）"
        return self.async_show_form(
            step_id="manage_wifi",
            data_schema=vol.Schema(schema_dict),
            errors=errors,
            description_placeholders={
                "device_name": device_name,
                "saved_list": saved_text,
            },
        )

    # -------- Global Panel Settings --------
    async def async_step_global_settings(self, user_input: dict[str, Any] | None = None):
        if user_input is not None:
            self._merged[CONF_DEVICE_NAME] = user_input[CONF_DEVICE_NAME].strip()
            self._merged[CONF_CLOCK_SENSORS] = list(user_input.get(CONF_CLOCK_SENSORS, []))
            self._merged[CONF_IDLE_TIMEOUT] = int(user_input[CONF_IDLE_TIMEOUT])
            self._merged[CONF_SLEEP_TIMEOUT] = int(user_input[CONF_SLEEP_TIMEOUT])
            self._merged[CONF_BRIGHTNESS] = int(user_input[CONF_BRIGHTNESS])
            self._merged[CONF_PRESENCE_COOLDOWN] = int(
                user_input.get(CONF_PRESENCE_COOLDOWN, DEFAULT_PRESENCE_COOLDOWN)
            )
            return self._save_options()

        cur_dev = self._merged.get(CONF_DEVICE_NAME, DEFAULT_DEVICE_NAME)
        default_dev, dev_selector = _device_name_selector(self.hass, cur_dev)
        schema = vol.Schema(
            {
                vol.Required(CONF_DEVICE_NAME, default=default_dev): dev_selector,
                vol.Optional(
                    CONF_CLOCK_SENSORS, default=self._merged.get(CONF_CLOCK_SENSORS, [])
                ): selector.EntitySelector(
                    selector.EntitySelectorConfig(domain=["sensor"], multiple=True)
                ),
                vol.Required(
                    CONF_IDLE_TIMEOUT, default=self._merged.get(CONF_IDLE_TIMEOUT, DEFAULT_IDLE_TIMEOUT)
                ): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=5, max=120, step=5, unit_of_measurement="s")
                ),
                vol.Required(
                    CONF_SLEEP_TIMEOUT, default=self._merged.get(CONF_SLEEP_TIMEOUT, DEFAULT_SLEEP_TIMEOUT)
                ): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=15, max=600, step=15, unit_of_measurement="s")
                ),
                vol.Required(
                    CONF_BRIGHTNESS, default=self._merged.get(CONF_BRIGHTNESS, DEFAULT_BRIGHTNESS)
                ): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=10, max=100, step=5, unit_of_measurement="%")
                ),
                vol.Optional(
                    CONF_PRESENCE_COOLDOWN,
                    default=self._merged.get(CONF_PRESENCE_COOLDOWN, DEFAULT_PRESENCE_COOLDOWN),
                ): selector.NumberSelector(
                    selector.NumberSelectorConfig(min=0, max=600, step=10, unit_of_measurement="s")
                ),
            }
        )
        return self.async_show_form(step_id="global_settings", data_schema=schema)
