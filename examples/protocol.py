"""Reference binary framing for device adapters. No credentials or host addresses."""
import asyncio
import struct

HEADER = struct.Struct("!cI")
MAX_PAYLOAD = 16384
UI_STATES = ("offline", "ready", "listening", "speaking", "sleeping", "connecting", "thinking")

def pack(kind, payload=b""):
    if not isinstance(kind, bytes) or len(kind) != 1 or len(payload) > MAX_PAYLOAD:
        raise ValueError("invalid frame")
    return HEADER.pack(kind, len(payload)) + payload

async def receive(reader):
    kind, length = HEADER.unpack(await reader.readexactly(HEADER.size))
    if length > MAX_PAYLOAD:
        raise ValueError("oversized frame")
    return kind, await reader.readexactly(length)

async def send(writer, kind, payload=b""):
    writer.write(pack(kind,payload))
    await writer.drain()

def encode_state(state):
    return pack(b"S", bytes([UI_STATES.index(state)]))

if __name__ == "__main__":
    print("Example listening frame:", encode_state("listening").hex())
