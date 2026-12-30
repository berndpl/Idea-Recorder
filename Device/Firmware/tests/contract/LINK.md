# The simulated Bluetooth link

One TCP connection to 127.0.0.1 stands for one phone or Mac near the device. It carries the same bytes, packet
sizes and encryption state as the radio would. No Bluetooth service of the Mac is touched.

Every frame: one letter, the length of the rest as 16-bit little-endian, the rest. A characteristic is named by the
last byte of its first group: `AA` network, `AB` status, `AC` nearby, `AD` commands, `AE` replies, `AF` extension.

| From the phone | Rest | Answer |
|---|---|---|
| `I` identity | A name of the phone, first frame of all. A bonded one is encrypted at once. | `E` |
| `P` pair | One byte: 1 agrees, 0 breaks the pairing off | `p` and a byte: 0 paired, 1 refused, 2 failed; then `E` |
| `M` packet size | Wanted MTU, 16 bit | `m` and the agreed one (23 to 517) |
| `W` write | Characteristic, value. Longer than a packet is allowed, up to 512 bytes. | `w`, characteristic, ATT status |
| `R` read | Characteristic | `r`, characteristic, ATT status, value |
| `C` subscribe | Characteristic, 1 or 0 | `c`, characteristic, ATT status |
| `Z` freeze | 1: the phone is out of range, nothing arrives any more; 0: back again | none |

| From the device, at any time | Rest |
|---|---|
| `A` advertisement | One byte: which address it uses. Then its name. Sent first. |
| `E` encryption | 1 if the link is encrypted and paired, else 0 |
| `N` notification | Characteristic, value: at most MTU minus 3, never above 512 |
| `T` trace | Text: the device asked for `mtu` or `phy`. Allowed only after pairing. |

ATT status: 0 done, 3 not permitted, 5 not paired, 13 wrong length. Closing the socket is a lost link.
