#!/usr/bin/env python3

import os
import sys
import urllib.request
import urllib.error
import xml.etree.ElementTree as ET

RENDERER = os.environ.get("RENDERER_URL", "").rstrip("/")
if not RENDERER:
    raise SystemExit("Set RENDERER_URL to the renderer base URL including port")
CONTROL = RENDERER + "/upnp/control/rendertransport1"

SERVICE = "urn:schemas-upnp-org:service:AVTransport:1"
SOAP = "http://schemas.xmlsoap.org/soap/envelope/"

ET.register_namespace("s", SOAP)
ET.register_namespace("u", SERVICE)


def call(action, **arguments):
    envelope = ET.Element(f"{{{SOAP}}}Envelope", {
        f"{{{SOAP}}}encodingStyle":
            "http://schemas.xmlsoap.org/soap/encoding/"
    })

    body = ET.SubElement(envelope, f"{{{SOAP}}}Body")
    command = ET.SubElement(body, f"{{{SERVICE}}}{action}")

    ET.SubElement(command, "InstanceID").text = "0"

    for name, value in arguments.items():
        ET.SubElement(command, name).text = str(value)

    request = urllib.request.Request(
        CONTROL,
        data=ET.tostring(envelope, encoding="utf-8"),
        headers={
            "Content-Type": 'text/xml; charset="utf-8"',
            "SOAPAction": f'"{SERVICE}#{action}"',
        },
        method="POST",
    )

    try:
        with urllib.request.urlopen(
            request, timeout=30
        ) as response:
            root = ET.fromstring(response.read())

    except urllib.error.HTTPError as error:
        print(error.read().decode(errors="replace"))
        raise SystemExit(
            f"FAIL: {action}: HTTP {error.code}"
        )

    result = {}

    for element in root.iter():
        if len(element) == 0:
            result[element.tag.split("}")[-1]] = (
                element.text or ""
            )

    print(f"PASS: {action}")

    for name, value in result.items():
        print(f"  {name}: {value}")

    return result


if len(sys.argv) < 2:
    raise SystemExit(
        "Usage: avtransport.py ACTION [Name=Value ...]"
    )

arguments = dict(
    argument.split("=", 1)
    for argument in sys.argv[2:]
)

call(sys.argv[1], **arguments)
