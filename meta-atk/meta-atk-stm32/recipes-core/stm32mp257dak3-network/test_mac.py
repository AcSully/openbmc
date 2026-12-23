import io
import runpy
import unittest
from pathlib import Path
from unittest.mock import patch

mac = runpy.run_path(str(Path(__file__).parent / "files" / "atk-mac-address"))
PAIR = ["02:01:02:03:04:05", "02:06:07:08:09:0a"]
UID = "00112233445566778899aabb"


def fru(pair):
    header = bytearray([1, 0, 0, 1, 0, 0, 0, 254])
    board = bytearray([1, 0, 0, 0, 0, 0])
    for field in ["ATK", "BMC", "serial", "", ""] + pair:
        board.append(0xc0 + len(field))
        board.extend(field.encode())
    board.append(0xc1)
    board.extend(bytes(7 - len(board) % 8))
    board[1] = (len(board) + 1) // 8
    board.append(-sum(board) % 256)
    return header + board


class MacTests(unittest.TestCase):
    def test_fru(self):
        self.assertEqual(mac["board_macs"](fru([v.upper() for v in PAIR])), PAIR)

    def test_bad_records(self):
        data = fru(PAIR)
        for record in [b"Hello,there", data[:-1], data[1:], data[:-1] + b"\x01",
                       fru(PAIR[:1]), fru([PAIR[0]] * 2),
                       fru(["01:00:00:00:00:01", PAIR[1]]),
                       fru(["00:00:00:00:00:00", PAIR[1]])]:
            with self.assertRaises(ValueError):
                mac["board_macs"](record)

    def test_board_uid(self):
        self.assertEqual(mac["fallback"]({}, "001d00344136501900353059"),
                         ["02:c7:ff:4e:0b:f6", "02:f3:90:0c:59:50"])

    @patch("builtins.open")
    def test_boot_macs(self, opened):
        opened.side_effect = [io.BytesIO(bytes(6)), io.BytesIO(bytes.fromhex("020102030405"))]
        env = {"ethaddr": PAIR[1]}
        boot = mac["boot_macs"](env)
        self.assertEqual(mac["fallback"](boot, UID), PAIR)
        self.assertEqual(env, {"ethaddr": PAIR[1]})
        self.assertEqual(opened.call_count, 2)
        opened.assert_called_with("/sys/class/net/eth0/device/of_node/local-mac-address", "rb")

    @patch("builtins.open", side_effect=FileNotFoundError)
    def test_missing_dt(self, opened):
        self.assertEqual(mac["boot_macs"]({}), {})

    def test_fallback(self):
        pair = mac["fallback"]({}, UID)
        self.assertEqual(pair, mac["fallback"]({}, UID))
        self.assertNotEqual(pair[0], pair[1])
        self.assertTrue(all(v.startswith("02:") for v in pair))
        self.assertEqual(mac["fallback"]({"ethaddr": PAIR[1]}, UID), [pair[0], PAIR[1]])
        with self.assertRaises(ValueError):
            mac["fallback"]({}, "0" * 24)

    @patch("subprocess.check_output")
    @patch("subprocess.run")
    def test_sync_once(self, run, read):
        batch = f"eth1addr={PAIR[0]}\nethaddr={PAIR[1]}\n".encode()
        read.return_value = batch
        mac["sync_env"]({}, PAIR)
        mac["sync_env"](mac["read_env"](), PAIR)
        run.assert_called_once_with(["fw_setenv", "-s", "/dev/stdin"], input=batch, check=True)
        read.return_value = b""
        with self.assertRaises(RuntimeError):
            mac["sync_env"]({}, PAIR)


if __name__ == "__main__":
    unittest.main()
