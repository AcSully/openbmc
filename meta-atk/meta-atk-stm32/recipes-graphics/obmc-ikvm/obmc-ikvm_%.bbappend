# The ATK board lacks a configured video capture and USB HID gadget path.
# Keep the daemon available for bring-up without starting it at boot.
SYSTEMD_AUTO_ENABLE:atk-stm32mp257d = "disable"
