"""The HA Round Panel integration."""

from __future__ import annotations

import logging
from typing import Any

from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant, ServiceCall

from .bridge import RoundPanelBridge
from .const import DOMAIN, SERVICE_SYNC_NOW

_LOGGER = logging.getLogger(__name__)


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Set up HA Round Panel from a config entry."""
    merged: dict[str, Any] = {**entry.data, **entry.options}
    bridge = RoundPanelBridge(hass, merged)
    hass.data.setdefault(DOMAIN, {})[entry.entry_id] = bridge

    await bridge.async_start()
    entry.async_on_unload(entry.add_update_listener(_async_reload_entry))

    if not hass.services.has_service(DOMAIN, SERVICE_SYNC_NOW):

        async def _handle_sync_now(call: ServiceCall) -> None:
            for active_bridge in list(hass.data.get(DOMAIN, {}).values()):
                await active_bridge.async_sync_all(keep_position=True)

        hass.services.async_register(DOMAIN, SERVICE_SYNC_NOW, _handle_sync_now)

    return True


async def _async_reload_entry(hass: HomeAssistant, entry: ConfigEntry) -> None:
    """Reload bridge immediately when user saves options."""
    await hass.config_entries.async_reload(entry.entry_id)


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Unload a config entry."""
    bridge: RoundPanelBridge | None = hass.data.get(DOMAIN, {}).pop(entry.entry_id, None)
    if bridge is not None:
        await bridge.async_stop()
    return True
