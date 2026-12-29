"""Exercise the native menu contract and the actual worker on loopback only."""
from pathlib import Path
import os
import select
import socket
import struct
import subprocess
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile

out = Path(sys.argv[1])
frame = struct.Struct("=" + "Qd" * 9)


def resources():
    menu = out / "host"
    manifest = ET.parse(menu / "SupraLink.manifest")
    assert manifest.findtext("name") == "SupraLink"
    assert manifest.findtext(".//pluginAppConnector/id") == "130"
    assert manifest.find(".//WidgetDBFile") is None
    doc = ET.parse(menu / "SupraLink.xml")
    assert doc.find(".//hmiState").get("id") == "100"
    assert {int(m.get("id")) for m in doc.findall(".//raDataModel")} == set(range(50, 59))
    assert {int(m.get("model")) for m in doc.findall(".//label[@model]")} == set(range(50, 59))
    for widget in doc.findall(".//components/*"):
        props = {p.get("id"): p.get("value") for p in widget.findall("properties/property")}
        assert int(props["20"]) + int(props["9"]) <= 1280
        assert int(props["21"]) + int(props["10"]) <= 480
    with ZipFile(menu / "SupraLink_ALL_Images.zip") as images:
        assert images.testzip() is None
        assert images.namelist() == [doc.find(".//imageIdModel").get("imageId") + ".png"]
    print("PASS: native connector, models, layout and image archive")


def receive(sock, count):
    data = bytearray()
    while len(data) < count:
        chunk = sock.recv(count-len(data))
        if not chunk:
            raise EOFError("worker closed early")
        data.extend(chunk)
    return data


def read_frame(worker):
    assert select.select([worker.stdout], [], [], 3)[0], "no worker output"
    data = os.read(worker.stdout.fileno(), frame.size)
    assert len(data) == frame.size
    return frame.unpack(data)


def request(conn):
    packet = receive(conn, 11)
    assert packet[:9] == bytes.fromhex("00 00 00 05 00 01 f4 12 22"), packet
    return packet[9:].hex()


def reply(conn, did, payload):
    uds = bytes.fromhex("62"+did+payload if payload else "7f 22 31")
    packet = struct.pack(">IHBB", len(uds)+2, 1, 0x12, 0xf4) + uds
    conn.sendall(packet[:4])
    conn.sendall(packet[4:])


def replay():
    assert subprocess.run([out / "worker", "127.0.0.1"], timeout=2).returncode == 2
    replies = {"4205": "6400", "4807": "07d0", "5889": "1000", "4436": "0bb8",
               "4402": "00b8", "4300": "0e2f", "580f": "68", "5512": "82", "4650": "ff"}
    with socket.socket() as server:
        server.bind(("127.0.0.1", 0))
        server.listen()
        server.settimeout(5)
        worker = subprocess.Popen([out / "loopback", str(server.getsockname()[1])],
                                  stdout=subprocess.PIPE, bufsize=0)
        try:
            with server.accept()[0] as conn:
                conn.settimeout(3)
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                for did, payload in replies.items():
                    assert request(conn) == did
                    reply(conn, did, payload)
                    values = read_frame(worker)
                assert all(values[0:16:2]) and not values[16]
                assert values[3] == 1000 and values[9] == 90 and values[13] == 30
                assert request(conn) == "4205"
                reply(conn, "4205", None)
                assert not read_frame(worker)[0]
                request(conn)  # drop the connection during a request
            assert not any(read_frame(worker)[::2])
            with server.accept()[0] as conn:
                conn.settimeout(3)
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                did = request(conn)
                reply(conn, did, replies[did])
                values = read_frame(worker)
                assert sum(bool(stamp) for stamp in values[::2]) == 1
                assert values[list(replies).index(did)*2]
        finally:
            worker.terminate()
            try:
                worker.wait(3)
            except subprocess.TimeoutExpired:
                worker.kill()
                worker.wait()
                raise
        assert worker.returncode == 0
    print("PASS: nine read-only channels, fragmented responses, rejection, disconnect and recovery")


resources()
replay()
