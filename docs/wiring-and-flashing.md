# Wiring and Flashing

## SS928 to Master Controller

Use a CH340 USB-to-UART bridge between SS928 and the WS63 master controller.

```text
SS928 USB / CH340 TX  → WS63 GPIO7  (UART2 RX)
SS928 USB / CH340 RX  → WS63 GPIO8  (UART2 TX)
SS928 USB / CH340 GND → WS63 GND
```

UART parameters: `115200 8N1`.

## Master Controller Debug UART

```text
WS63 UART0 TX/RX → onboard CH340N → development computer
```

Use 115200 baud for development logs.

## Remote Node LED Output

The remote node uses GPIO12 to control the infrared LED driver input.

```text
WS63 GPIO12 → TPS92512 PDIM
WS63 GND    → LED driver GND
```

## SLE Addresses

| Device | Address |
|---|---|
| Master controller | `11:22:33:44:55:67` |
| Remote node | `11:22:33:44:55:68` |

## Flashing Procedure

1. Connect the master-controller board to the development computer.
2. Select `master_controller` in the WS63 project configuration.
3. Build and flash the firmware.
4. Connect the remote-node board.
5. Select `remote_node`.
6. Build and flash the firmware.
7. Power both boards.
8. Observe the master-controller UART until the SLE connection is established.
9. Send a status query from SS928 and confirm that `node_001` appears in `remote_nodes`.

