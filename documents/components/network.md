# Network

`source/shared/systems/network`

`http://`, `https://` and `tcp://`, for the esp32 component. A thread does the requests, so the machine carries on meanwhile. On the board it is on core 1.

## Usage

```c
NETInitialise();                                            // Starts the board's Ethernet. It doesn't wait
NETREQUEST *r = NETAsk(NET_OPEN,0,"tcp://host:23",0);
while (!NETIsDone(r)) { ... }
int connection = r->result;                                 // or an error, NETERR_
NETForget(r);                                               // Always. If it isn't done, its result is thrown away
```

`NET_READ`, `NET_WRITE` and `NET_CLOSE` use the connection. `NETGetState()` and `NETGetAddress()` are for the menu, and `NETSetOn()` turns it off or on.

## On the board

The Ethernet is an IP101 : MDC 31, MDIO 52, reset 51, clock 50, address 1. (These are from Olimex's schematic, Rev D.) A task on core 1 starts it. `http` uses ESP-IDF's client and its certificates, and the clock is set from pool.ntp.org.

## On the PC

`source/shared/runtime/source/network` has the PC's versions : `http` uses libcurl, and the network is always there.

`source/tests/network/network.py` tests it against small servers of its own.

## Files

| File | |
| --- | --- |
| `include/network_module.h` | The interface |
| `src/network.c` | The thread, the requests, and `tcp://` |
| `src/http.c` | The board's `http://` and `https://` |
| `src/ethernet.c` | The board's Ethernet |
| `src/clock.c` | The board's clock, and time zones |
