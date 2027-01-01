# Wi-Fi support status

NwOS currently detects Realtek RTL8822BE/CE PCIe adapters and can enable the PCI function, map its MMIO BAR, and make a best-effort read of the device registers. This is device discovery only; it is **not** a working Wi-Fi driver.

The current `rtl8822_send()` deliberately returns an error and `rtl8822_recv()` does not receive frames. The system does not include the matching Realtek firmware, 802.11 management/data-frame handling, scanning, association/authentication, WPA2 key negotiation, or a wireless DHCP path. Therefore the desktop must not report the adapter as connected or offer a fake network list.

The Network panel now distinguishes a detected RTL8822 adapter from an active Ethernet link and reports the missing driver layers. Actual wireless networking requires a firmware loader and a chipset-specific RTL8822 driver/firmware pair, followed by 802.11 management and WPA2 support and integration with the existing IP/DHCP stack.
