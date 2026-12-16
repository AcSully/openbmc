"""MCUmgr SMP client for an image upload and trial-boot update lifecycle."""

import hashlib
import struct
import time

from .transport import TransportError


SMP_HEADER = struct.Struct(">BBHHBB")
OP_WRITE = 2
OP_READ = 0
OP_WRITE_RESPONSE = 3
OS_GROUP = 0
IMAGE_GROUP = 1
IMAGE_STATE = 0
IMAGE_UPLOAD = 1
OS_RESET = 5


class SmpError(RuntimeError):
    pass


class SmpClient:
    def __init__(self, transport):
        self.transport = transport
        self.sequence = 0

    def _request(self, group: int, command: int, payload: dict, op: int) -> dict:
        import cbor2

        sequence = self.sequence
        self.sequence = (self.sequence + 1) & 0xFF
        encoded = cbor2.dumps(payload)
        request = SMP_HEADER.pack(op, 0, len(encoded), group, sequence, command) + encoded
        response = self.transport.exchange(request)
        if len(response) < SMP_HEADER.size:
            raise SmpError("Short SMP response")
        rsp_op, _flags, length, rsp_group, rsp_seq, rsp_command = SMP_HEADER.unpack_from(response)
        expected_op = op + 1
        if rsp_op != expected_op or rsp_seq != sequence or rsp_group != group or rsp_command != command:
            raise SmpError("SMP response does not match the request")
        if len(response) != SMP_HEADER.size + length:
            raise SmpError("SMP response payload length is invalid")
        result = cbor2.loads(response[SMP_HEADER.size:])
        if not isinstance(result, dict):
            raise SmpError("SMP response is not a CBOR map")
        if result.get("rc", 0) != 0 or "err" in result:
            raise SmpError(f"MCUmgr returned an error: {result.get('err', result.get('rc'))}")
        return result

    def image_state(self) -> list[dict]:
        """Read Image Management state, returning its standard images list."""
        result = self._request(IMAGE_GROUP, IMAGE_STATE, {}, OP_READ)
        images = result.get("images")
        if not isinstance(images, list) or not all(isinstance(item, dict) for item in images):
            raise SmpError("MCU returned an invalid image state")
        return images

    def set_pending(self, image_hash: bytes) -> None:
        if len(image_hash) != 32:
            raise ValueError("image hash must be 32 bytes")
        result = self._request(IMAGE_GROUP, IMAGE_STATE,
                               {"hash": image_hash, "confirm": False}, OP_WRITE)
        images = result.get("images", [])
        if not any(item.get("hash") == image_hash and item.get("pending") is True
                   for item in images if isinstance(item, dict)):
            raise SmpError("MCU did not report the candidate as pending")

    def confirm(self, image_hash: bytes) -> None:
        if len(image_hash) != 32:
            raise ValueError("image hash must be 32 bytes")
        result = self._request(IMAGE_GROUP, IMAGE_STATE,
                               {"hash": image_hash, "confirm": True}, OP_WRITE)
        images = result.get("images", [])
        if not any(item.get("hash") == image_hash and item.get("confirmed") is True
                   for item in images if isinstance(item, dict)):
            raise SmpError("MCU did not report the image as confirmed")

    def reset(self) -> None:
        self._request(OS_GROUP, OS_RESET, {}, OP_WRITE)

    def activate_and_wait(self, image_hash: bytes, timeout: float = 90.0,
                          poll_interval: float = 1.0) -> None:
        """Request test boot, reset the MCU, and wait for confirmed state."""
        self.set_pending(image_hash)
        self.reset()
        deadline = time.monotonic() + timeout
        last_error = None
        while time.monotonic() < deadline:
            time.sleep(poll_interval)
            try:
                images = self.image_state()
            except (SmpError, TransportError, OSError) as exc:
                last_error = exc
                continue
            for image in images:
                if image.get("atk_state") == "ROLLED_BACK":
                    raise SmpError("MCU rolled back the candidate image")
                if (image.get("hash") == image_hash and image.get("active") is True
                        and image.get("confirmed") is True):
                    return
        detail = f"; last communication error: {last_error}" if last_error else ""
        raise SmpError(f"MCU did not confirm the new image before timeout{detail}")

    def upload(self, image_path: str, chunk_size: int = 96, progress=None) -> None:
        if chunk_size < 16:
            raise ValueError("chunk size must be at least 16 bytes")
        digest = hashlib.sha256()
        total = 0
        with open(image_path, "rb") as image:
            while block := image.read(1024 * 1024):
                digest.update(block)
                total += len(block)
        if total == 0:
            raise ValueError("firmware image is empty")

        offset = 0
        with open(image_path, "rb") as image:
            while offset < total:
                data = image.read(min(chunk_size, total - offset))
                payload = {"off": offset, "data": data}
                if offset == 0:
                    payload.update({"len": total, "sha": digest.digest()})
                response = self._request(IMAGE_GROUP, IMAGE_UPLOAD, payload, OP_WRITE)
                next_offset = response.get("off")
                if not isinstance(next_offset, int) or next_offset <= offset or next_offset > total:
                    raise SmpError(f"MCUmgr returned invalid upload offset: {next_offset!r}")
                offset = next_offset
                image.seek(offset)
                if progress:
                    progress(offset, total)
