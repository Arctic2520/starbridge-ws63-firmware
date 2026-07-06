# Communication Protocol

## UART Transport

SS928 and the master controller exchange one JSON object per line.

```text
JSON payload + LF
```

The UART operates at 115200 baud, 8 data bits, no parity and 1 stop bit.

## Start Sequence

SS928 sends `sequence_start` with:

- `task_id`
- target node list
- LED period
- LED on-time
- sequence duration
- start delay

The master controller validates the command, creates an SLE packet and sends `LED_SEQ_START` to the remote node.

## Stop Sequence

SS928 sends `sequence_stop`. The master controller forwards `LED_SEQ_STOP`, returns the LED to the off state and reports the stop event.

## SLE Packet Types

| Packet | Direction | Purpose |
|---|---|---|
| `LED_SEQ_START` | Master → Remote | Start a timed LED sequence |
| `LED_SEQ_STOP` | Master → Remote | Stop the LED sequence |
| `ACK` | Remote → Master | Confirm command execution |
| `STATUS` | Remote → Master | Report node and sensor status |

## Data Integrity

- Command sequence numbers associate commands with acknowledgements.
- A task hash associates SLE frames with the current task.
- CRC16-CCITT protects the binary SLE frame.
- The master node registry maintains node presence, LED state and acknowledgement state.

