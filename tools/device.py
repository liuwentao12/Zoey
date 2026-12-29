"""One virtual device. Run with the system Python and python3-paho-mqtt."""
import os
import re
import time
import threading
import paho.mqtt.client as mqtt

device_id = os.getenv("ZOEY_DEVICE_ID", "node-01")
if not re.fullmatch(r"[a-zA-Z0-9_-]{1,32}", device_id):
    raise SystemExit("Invalid ZOEY_DEVICE_ID")
caps = os.getenv("ZOEY_VIRTUAL_CAPS", "state,switch")
if caps not in ("state", "state,switch"):
    raise SystemExit("Invalid ZOEY_VIRTUAL_CAPS")
ROOT = f"zoey/v1/{device_id}/"
client = mqtt.Client(client_id=f"zoey-virtual-{device_id}")
if os.getenv("ZOEY_MQTT_USER"):
    client.username_pw_set(os.environ["ZOEY_MQTT_USER"], os.getenv("ZOEY_MQTT_PASSWORD"))
client.will_set(ROOT+"state", "OFFLINE", 1)
value = b"OFF"
lock = threading.Lock()


def connected(c, userdata, flags, rc):
    if rc == 0:
        if caps == "state,switch":
            c.subscribe(ROOT+"set", qos=1)
        c.publish(ROOT+"capabilities", caps)
        c.publish(ROOT+"state", value)


def command(c, userdata, message):
    global value
    if message.retain or not re.fullmatch(rb"[a-f0-9]{32}:(ON|OFF)", message.payload):
        return
    with lock:
        if os.getenv("ZOEY_FAULT_TEST") and value == b"ON" and message.payload.endswith(b":ON"):
            c.publish(ROOT+"ack", b"0"*32+b":ON")
            return
        value = message.payload[33:]
        print("Virtual device", value.decode(), flush=True)
        c.publish(ROOT+"state", value)
        c.publish(ROOT+"ack", message.payload, qos=1)


client.on_connect = connected
client.on_message = command
client.connect_async(os.getenv("ZOEY_MQTT_HOST","127.0.0.1"), int(os.getenv("ZOEY_MQTT_PORT","1883")))
client.loop_start()
try:
    while True:
        time.sleep(2)
        with lock:
            if client.is_connected():
                client.publish(ROOT+"capabilities", caps)
                client.publish(ROOT+"state", value)
finally:
    client.disconnect()
    client.loop_stop()
