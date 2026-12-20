"""Decode end-of-cycle snapshots from the simulator's VCD dialect."""

import re
from dataclasses import dataclass
from pathlib import Path

STATES = {0: "Invalid", 1: "Shared", 2: "Exclusive", 3: "Modified"}
BUS_TYPES = {0: "Idle", 1: "BusRd", 2: "BusRdX", 3: "BusUpgr", 4: "Writeback"}
BASE_SIGNALS = ("clk", "cycle", "bus_busy", "bus_owner", "bus_type", "bus_addr")
Value = int | None


@dataclass(frozen=True)
class Sample:
    time: int
    cycle: int
    busy: Value
    owner: Value
    kind: Value
    address: Value
    states: tuple[Value, ...]
    requests: tuple[Value, ...]

    @property
    def transaction(self):
        if self.busy == 1:
            return self.owner, self.kind, self.address
        return None


@dataclass
class Waveform:
    timescale: str
    line: Value
    widths: dict[str, int]
    changes: dict[str, list[tuple[int, Value]]]
    samples: tuple[Sample, ...]
    end_time: int


def _decode(bits: str) -> Value:
    return None if any(bit in "xz" for bit in bits.lower()) else int(bits, 2)


def parse_vcd(path: Path) -> Waveform:
    """Keep the raw clock and signal transitions alongside rising-edge samples."""
    widths: dict[str, int] = {}
    identifiers: dict[str, list[str]] = {}
    changes: dict[str, list[tuple[int, Value]]] = {}
    values: dict[str, Value] = {}
    samples = []
    clock_before = None
    time = 0
    timescale = ""
    line = None
    state_names = []
    request_names = []

    def sample():
        if clock_before != 0 or values["clk"] != 1:
            return
        cycle = values["cycle"]
        if cycle is None:
            return
        if samples and cycle != samples[-1].cycle + 1:
            raise ValueError(f"Unexpected cycle sequence at timestamp {time}")
        samples.append(Sample(
            time, cycle, values["bus_busy"], values["bus_owner"], values["bus_type"],
            values["bus_addr"], tuple(values[name] for name in state_names),
            tuple(values[name] for name in request_names),
        ))

    with path.open(encoding="ascii") as source:
        # Header directives can span lines. The simulator emits one directive
        # per line, with the value records beginning after enddefinitions.
        for raw in source:
            entry = raw.strip()
            if not entry:
                continue
            while not entry.endswith("$end"):
                continuation = next(source, None)
                if continuation is None:
                    raise ValueError("Incomplete VCD header")
                entry += " " + continuation.strip()
            fields = entry.split()
            if fields[0] == "$var":
                if len(fields) < 6 or fields[4] in widths:
                    raise ValueError("Invalid or duplicate VCD declaration")
                width, identifier, name = int(fields[2]), fields[3], fields[4]
                widths[name] = width
                identifiers.setdefault(identifier, []).append(name)
            elif fields[0] == "$timescale":
                timescale = "".join(fields[1:-1])
            elif fields[0] == "$comment":
                match = re.search(r"Observed cache line (\d+)", entry)
                if match:
                    line = int(match[1])
            elif fields[0] == "$enddefinitions":
                break

        state_names = sorted(name for name in widths if re.fullmatch(r"c[0-3]_state", name))
        count = len(state_names)
        request_names = [f"c{i}_request_valid" for i in range(count)]
        required = (*BASE_SIGNALS, *state_names, *request_names)
        if (not timescale or not count or state_names != [f"c{i}_state" for i in range(count)]
                or any(name not in widths for name in required)):
            raise ValueError("VCD is missing the simulator timescale or required signals")

        values = dict.fromkeys(widths)
        changes = {name: [(0, None)] for name in widths}
        for raw in source:
            entry = raw.strip()
            if not entry or entry.startswith("$"):
                continue
            if entry.startswith("#"):
                next_time = int(entry[1:])
                if next_time < time:
                    raise ValueError("VCD timestamps run backwards")
                if next_time != time:
                    sample()
                    clock_before = values["clk"]
                    time = next_time
                continue
            if entry[0] in "bB":
                bits, identifier = entry[1:].split()
            else:
                bits, identifier = entry[0], entry[1:].strip()
            if identifier not in identifiers or not re.fullmatch("[01xXzZ]+", bits):
                raise ValueError(f"Invalid VCD change at timestamp {time}")
            value = _decode(bits)
            for name in identifiers[identifier]:
                if value != values[name]:
                    values[name] = value
                    if changes[name][-1][0] == time:
                        changes[name][-1] = (time, value)
                    else:
                        changes[name].append((time, value))
        sample()
    return Waveform(timescale, line, widths, changes, tuple(samples), time)


@dataclass(frozen=True)
class Event:
    recorded: str
    interpretation: str = ""


def derive_events(wave: Waveform) -> dict[int, tuple[Event, ...]]:
    events = {}
    previous = None
    for sample in wave.samples:
        current = []
        old = previous.transaction if previous else None
        new = sample.transaction
        if old != new:
            if old is not None:
                current.append(Event(
                    f"Previous bus tuple last visible at cycle {previous.cycle}.",
                    f"{BUS_TYPES.get(old[1], 'Unknown')} ended by that cycle boundary.",
                ))
            if new is not None:
                owner, kind, address = new
                addr = f"0x{address:04X}" if address is not None else "unknown address"
                start = "Transaction first seen in the capture." if previous is None else "New transaction visible at this sample."
                current.append(Event(f"Bus busy · owner {owner} · {BUS_TYPES.get(kind, 'Unknown')} · {addr}", start))
        if previous and previous.owner != sample.owner:
            def owner_label(value):
                return "Idle" if value == 7 else "Unknown" if value is None else f"Core {value}"
            current.append(Event(f"Bus owner · {owner_label(previous.owner)} → {owner_label(sample.owner)}"))
        if previous:
            for core, (before, after) in enumerate(zip(previous.states, sample.states)):
                if before != after:
                    explanation = ""
                    if before in (1, 2, 3) and after == 0:
                        explanation = "The observed copy became Invalid. A snoop or local replacement can cause this transition."
                    elif before == 2 and after == 3:
                        explanation = "Exclusive ownership permits the first local write to proceed without a bus upgrade."
                    current.append(Event(
                        f"Core {core} · {STATES.get(before, 'Unknown')} → {STATES.get(after, 'Unknown')}",
                        explanation,
                    ))
            for core, (before, after) in enumerate(zip(previous.requests, sample.requests)):
                if before != after:
                    current.append(Event(f"Core {core} request-valid · {before if before is not None else 'X'} → {after if after is not None else 'X'}"))
        else:
            current.append(Event("First end-of-cycle sample."))
        if current:
            events[sample.cycle] = tuple(current)
        previous = sample
    return events
