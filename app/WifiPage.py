"""Wi-Fi: the controller's own network and MQTT server, sent over Bluetooth.

The app never connects over Wi-Fi: this page only shows and sets the network
the controller joins and the MQTT broker it publishes its metrics to (publish
only: the server never sends orders back). Automatic Wi-Fi shutdown and
restart depend on the firmware's power-transition policy.
"""

import flet as ft

import Theme
from Protocol import (MQTT_DEFAULT_PORT, MQTT_DEFAULT_PREFIX, mqtt_device_valid, mqtt_host_valid,
                      mqtt_prefix_valid)

STATE_TEXT = {
    "connected": ("Connected", Theme.GOOD),
    "connecting": ("Connecting…", Theme.WARN),
    "failed": ("Could not connect", Theme.BAD),
    "unconfigured": ("Not set up", Theme.NEUTRAL),
}

MQTT_TEXT = {
    "connected": ("Publishing", Theme.GOOD),
    "connecting": ("Connecting to server…", Theme.WARN),
    "waiting_wifi": ("Waiting for Wi-Fi", Theme.WARN),
    "failed": ("Server unreachable", Theme.BAD),
    "off": ("No server set", Theme.NEUTRAL),
}


class WifiPage:
    name = "Wi-Fi"

    def __init__(self, app):
        self.app = app
        self.ssid = ft.TextField(label="Network name (SSID)", width=380, max_length=32)
        self.password = ft.TextField(label="Password", password=True, can_reveal_password=True, width=380,
                                     max_length=63, on_submit=lambda e: self.app.run(self._send))
        self.status = ft.Column(spacing=6)
        self.banner = ft.Column([])
        self.send = ft.FilledButton("Send to controller", icon=ft.Icons.SEND_ROUNDED,
                                    on_click=lambda e: self.app.run(self._send))
        self.forget = ft.OutlinedButton("Forget Wi-Fi", icon=ft.Icons.WIFI_OFF_ROUNDED,
                                        on_click=lambda e: self.app.run(self._forget))
        self.mqtt_status = ft.Column(spacing=6)
        self.host = ft.TextField(label="Server address (IP or host name)", hint_text="192.168.1.10",
                                 width=380, max_length=63)
        self.port = ft.TextField(label="Port", value=str(MQTT_DEFAULT_PORT), width=120, max_length=5,
                                 input_filter=ft.NumbersOnlyInputFilter())
        self.prefix = ft.TextField(label="Topic prefix", value=MQTT_DEFAULT_PREFIX, width=250, max_length=48)
        self.device = ft.TextField(label="Device name (optional)", hint_text="hydro-<MAC>", width=250,
                                   max_length=32)
        self.mqtt_send = ft.FilledButton("Save server", icon=ft.Icons.CLOUD_UPLOAD_ROUNDED,
                                         on_click=lambda e: self.app.run(self._send_mqtt))
        self.mqtt_forget = ft.OutlinedButton("Stop publishing", icon=ft.Icons.CLOUD_OFF_ROUNDED,
                                             on_click=lambda e: self.app.run(self._forget_mqtt))
        self.prefilled = False
        self.busy = False
        self.root = None

    def build(self) -> ft.Control:
        self.root = ft.Column([
            Theme.title("Wi-Fi"),
            self.banner,
            Theme.card([Theme.title("Controller network", 17), self.status]),
            Theme.card([
                Theme.title("Set up Wi-Fi", 17),
                Theme.caption("The password is sent over unencrypted Bluetooth and stored only on the controller."),
                self.ssid, self.password,
                ft.Row([self.send, self.forget], spacing=10, wrap=True),
            ]),
            Theme.card([
                Theme.title("Server (MQTT)", 17),
                Theme.caption("The controller publishes its metrics to this broker over Wi-Fi, one message per "
                              "metric on <prefix>/<device>/<metric>, every 10 s. It never receives orders."),
                self.mqtt_status,
                self.host, ft.Row([self.port], spacing=10),
                ft.Row([self.prefix, self.device], spacing=10, wrap=True),
                ft.Row([self.mqtt_send, self.mqtt_forget], spacing=10, wrap=True),
            ]),
        ], spacing=16)
        self.refresh("all")
        return self.root

    def needs_rebuild(self) -> bool:
        return False

    def refresh(self, kind: str) -> list:
        if self.root is None:
            return []
        s = self.app.session
        wifi = (s.state or {}).get("wifi", {})
        label, color = STATE_TEXT.get(wifi.get("state", ""), ("Unknown", Theme.NEUTRAL))
        rows = [ft.Row([Theme.chip(label, color, ft.Icons.WIFI_ROUNDED)], spacing=8)]
        if wifi.get("ssid"):
            rows.append(Theme.caption(f"Network: {wifi['ssid']}"))
        if wifi.get("ip"):
            rssi = f" · signal {wifi['rssi']} dBm" if wifi.get("rssi") is not None else ""
            rows.append(Theme.caption(f"Address: {wifi['ip']}{rssi}"))
        if s.power_mode in ("low_power", "transition_to_low"):
            rows.append(Theme.caption("In low power, automatic Wi-Fi shutdown depends on the firmware configuration."))
        if not s.state:
            rows = [Theme.caption("Connect to a controller to see its network status.")]
        self.status.controls = rows

        mqtt = (s.state or {}).get("mqtt", {})
        label, color = MQTT_TEXT.get(mqtt.get("state", "off"), ("Unknown", Theme.NEUTRAL))
        mrows = [ft.Row([Theme.chip(label, color, ft.Icons.CLOUD_ROUNDED)], spacing=8)]
        if mqtt.get("host"):
            mrows.append(Theme.caption(f"Broker: {mqtt['host']}:{mqtt.get('port') or MQTT_DEFAULT_PORT}"))
            if mqtt.get("topic"):
                mrows.append(Theme.caption(f"Topics: {mqtt['topic']}/<metric> · {mqtt.get('sent', 0)} sent"))
            if not self.prefilled:  # show the stored setting once, never overwrite what the user is typing
                self.prefilled = True
                self.host.value = mqtt["host"]
                self.port.value = str(mqtt.get("port") or MQTT_DEFAULT_PORT)
                topic = mqtt.get("topic") or ""
                if "/" in topic:
                    self.prefix.value, self.device.value = topic.rsplit("/", 1)
        if not s.state:
            mrows = [Theme.caption("Connect to a controller to see its server status.")]
        self.mqtt_status.controls = mrows
        blocked = not s.can_command
        self.banner.controls = [Theme.banner("Changing Wi-Fi settings needs a current Bluetooth connection.")] \
            if blocked else []
        for control in (self.send, self.forget, self.ssid, self.password, self.host, self.port, self.prefix,
                        self.device, self.mqtt_send, self.mqtt_forget):
            control.disabled = blocked or self.busy
        self.forget.disabled = self.forget.disabled or wifi.get("state") == "unconfigured"
        self.mqtt_forget.disabled = self.mqtt_forget.disabled or not mqtt.get("host")
        return [self.root]

    async def _run(self, action, done: str) -> None:
        self.busy = True
        self.app.refresh_page()
        try:
            await action()
            self.app.notice(done)
        except Exception as error:
            self.app.notice(self.app.explain(error))
        finally:
            self.busy = False
            self.app.refresh_page()

    async def _send(self) -> None:
        ssid, password = (self.ssid.value or "").strip(), self.password.value or ""
        if not ssid or len(ssid.encode("utf-8")) > 32:
            self.app.notice("Enter a network name of up to 32 bytes.")
            return
        if not 8 <= len(password) <= 63 or not password.isascii() or not password.isprintable():
            self.app.notice("The password must be 8–63 printable ASCII characters.")
            return
        self.password.value = ""
        await self._run(lambda: self.app.session.set_wifi(ssid, password),
                        "Wi-Fi settings saved on the controller. Watch the status above.")

    async def _forget(self) -> None:
        await self._run(self.app.session.forget_wifi, "The controller forgot its Wi-Fi network.")

    async def _send_mqtt(self) -> None:
        host = (self.host.value or "").strip()
        prefix = (self.prefix.value or "").strip().strip("/") or MQTT_DEFAULT_PREFIX
        device = (self.device.value or "").strip()
        if not mqtt_host_valid(host):
            self.app.notice("Enter the server's IP address or host name only (no mqtt://, no :port).")
            return
        try:
            port = int(self.port.value or MQTT_DEFAULT_PORT)
        except ValueError:
            port = 0
        if not 1 <= port <= 65535:
            self.app.notice("The port must be between 1 and 65535 (MQTT is usually 1883).")
            return
        if not mqtt_prefix_valid(prefix):
            self.app.notice("The topic prefix takes letters, digits, _ . - and / between levels, no + or #.")
            return
        if not mqtt_device_valid(device):
            self.app.notice("The device name takes letters, digits, _ . - only (up to 32).")
            return
        await self._run(lambda: self.app.session.set_mqtt(host, port, prefix, device),
                        "Server saved on the controller. Watch the server status above.")

    async def _forget_mqtt(self) -> None:
        await self._run(self.app.session.forget_mqtt, "The controller stopped publishing to the server.")
