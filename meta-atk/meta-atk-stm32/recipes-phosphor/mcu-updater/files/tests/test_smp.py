"""Host-side unit tests for the ATK MCU SMP update client."""

import hashlib
import os
import tempfile
import unittest

try:
    import cbor2
except ImportError:  # The target recipe depends on python3-cbor2.
    cbor2 = None

from atk_mcu_updater.smp import (
    IMAGE_GROUP,
    IMAGE_STATE,
    IMAGE_UPLOAD,
    OP_READ,
    OP_WRITE,
    OS_GROUP,
    OS_RESET,
    SMP_HEADER,
    SmpClient,
    SmpError,
)


class FakeTransport:
    def __init__(self):
        self.requests = []
        self.confirmed_hash = None
        self.rollback = False

    def close(self):
        pass

    def exchange(self, request):
        op, _flags, length, group, seq, command = SMP_HEADER.unpack_from(request)
        payload = cbor2.loads(request[SMP_HEADER.size:SMP_HEADER.size + length])
        self.requests.append((op, group, command, payload))

        if group == IMAGE_GROUP and command == IMAGE_UPLOAD:
            response = {"off": payload["off"] + len(payload["data"])}
            if response["off"] == payload.get("len"):
                self.confirmed_hash = payload["sha"]
        elif group == IMAGE_GROUP and command == IMAGE_STATE and op == OP_READ:
            response = {"images": [{"hash": self.confirmed_hash or bytes(32),
                                     "active": self.confirmed_hash is not None,
                                     "confirmed": self.confirmed_hash is not None,
                                     "atk_state": "ROLLED_BACK" if self.rollback else "CONFIRMED"}]}
        elif group == IMAGE_GROUP and command == IMAGE_STATE:
            self.confirmed_hash = payload["hash"]
            response = {"images": [{"hash": self.confirmed_hash,
                                     "active": payload["confirm"],
                                     "pending": not payload["confirm"],
                                     "confirmed": payload["confirm"]}]}
        elif group == OS_GROUP and command == OS_RESET:
            response = {}
        else:
            response = {"err": {"group": group, "rc": 8}}

        encoded = cbor2.dumps(response)
        return SMP_HEADER.pack(op + 1, 0, len(encoded), group, seq, command) + encoded


@unittest.skipIf(cbor2 is None, "python3-cbor2 is required")
class SmpClientTests(unittest.TestCase):
    def setUp(self):
        self.transport = FakeTransport()
        self.client = SmpClient(self.transport)

    def image_file(self, data):
        handle = tempfile.NamedTemporaryFile(delete=False)
        handle.write(data)
        handle.close()
        self.addCleanup(lambda: os.path.exists(handle.name) and os.unlink(handle.name))
        return handle.name

    def test_upload_uses_first_chunk_metadata_and_advances_offset(self):
        data = bytes(range(251))
        self.client.upload(self.image_file(data), chunk_size=80)

        uploads = [entry[3] for entry in self.transport.requests
                   if entry[1:3] == (IMAGE_GROUP, IMAGE_UPLOAD)]
        self.assertEqual([p["off"] for p in uploads], [0, 80, 160, 240])
        self.assertEqual(uploads[0]["len"], len(data))
        self.assertEqual(uploads[0]["sha"], hashlib.sha256(data).digest())
        self.assertNotIn("sha", uploads[1])
        self.assertEqual(b"".join(p["data"] for p in uploads), data)

    def test_activation_marks_test_then_resets_and_waits_for_confirmation(self):
        image_hash = hashlib.sha256(b"candidate").digest()
        self.client.activate_and_wait(image_hash, timeout=1.0, poll_interval=0)

        self.assertEqual(self.transport.requests[0][1:4],
                         (IMAGE_GROUP, IMAGE_STATE,
                          {"hash": image_hash, "confirm": False}))
        self.assertEqual(self.transport.requests[1][1:3], (OS_GROUP, OS_RESET))
        self.assertEqual(self.transport.requests[2][0:3],
                         (OP_READ, IMAGE_GROUP, IMAGE_STATE))

    def test_state_read_uses_read_operation(self):
        state = self.client.image_state()
        self.assertEqual(self.transport.requests[0][0:3],
                         (OP_READ, IMAGE_GROUP, IMAGE_STATE))
        self.assertEqual(len(state), 1)

    def test_confirm_uses_matching_hash_and_confirm_true(self):
        image_hash = bytes(range(32))
        self.client.confirm(image_hash)
        self.assertEqual(self.transport.requests[0][3],
                         {"hash": image_hash, "confirm": True})

    def test_activation_fails_if_mcu_reports_rollback(self):
        self.transport.rollback = True
        with self.assertRaisesRegex(SmpError, "rolled back"):
            self.client.activate_and_wait(bytes(range(32)), timeout=1.0, poll_interval=0)

    def test_rejects_invalid_image_hash(self):
        with self.assertRaises(ValueError):
            self.client.set_pending(b"short")


if __name__ == "__main__":
    unittest.main()
