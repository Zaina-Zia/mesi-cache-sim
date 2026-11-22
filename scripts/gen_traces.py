#!/usr/bin/env python3
"""
gen_traces.py - Generates the six core test directories T1 to T6 (owner: Hiba).
Reference: MESI Master Plan v2, Section 8 (Task H1A.5).
"""

import os
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
TRACES_DIR = BASE_DIR / "traces"


def write_test(test_name, core0_ops, core1_ops, expect_lines):
    d = TRACES_DIR / test_name
    d.mkdir(parents=True, exist_ok=True)

    with open(d / "core0.trace", "w") as f:
        f.write("\n".join(core0_ops) + "\n")

    with open(d / "core1.trace", "w") as f:
        f.write("\n".join(core1_ops) + "\n")

    with open(d / "expect.txt", "w") as f:
        f.write("\n".join(expect_lines) + "\n")


def gen_t1_private_data():
    """T1: private_data
    Core 0 works on 0x1000..0x103C (16 words, 4 lines).
    Core 1 works on 0x2000..0x203C.
    Each core: LOAD all 16 words, STORE all 16, LOAD all 16.
    """
    c0 = ["# T1: Core 0 private data (16 words from 0x1000 to 0x103C)"]
    c1 = ["# T1: Core 1 private data (16 words from 0x2000 to 0x203C)"]
    exp = ["# T1 expect.txt: verify stored values"]

    # Initial LOADs
    for i in range(16):
        addr0 = 0x1000 + i * 4
        c0.append(f"0 LOAD 0x{addr0:X} -")
        addr1 = 0x2000 + i * 4
        c1.append(f"0 LOAD 0x{addr1:X} -")

    # STOREs
    for i in range(16):
        addr0 = 0x1000 + i * 4
        val0 = 100 + i
        c0.append(f"0 STORE 0x{addr0:X} {val0}")

        addr1 = 0x2000 + i * 4
        val1 = 200 + i
        c1.append(f"0 STORE 0x{addr1:X} {val1}")

    # Final LOADs with expected value verification
    for i in range(16):
        addr0 = 0x1000 + i * 4
        val0 = 100 + i
        c0.append(f"0 LOAD 0x{addr0:X} {val0}")
        exp.append(f"VALUE 0x{addr0:X} {val0}")

        addr1 = 0x2000 + i * 4
        val1 = 200 + i
        c1.append(f"0 LOAD 0x{addr1:X} {val1}")
        exp.append(f"VALUE 0x{addr1:X} {val1}")

    write_test("private_data", c0, c1, exp)


def gen_t2_read_sharing():
    """T2: read_sharing
    Core 0: cycle 0 LOAD 0x100. Core 1: cycle 50 LOAD 0x100.
    """
    c0 = ["# T2: Core 0 reads 0x100 at cycle 0", "0 LOAD 0x100 -"]
    c1 = ["# T2: Core 1 reads 0x100 at cycle 50", "50 LOAD 0x100 -"]
    exp = [
        "# Both cores end in Shared state (Plan Section 8)",
        "STATE 0 0x100 S",
        "STATE 1 0x100 S",
    ]
    write_test("read_sharing", c0, c1, exp)


def gen_t3_shared_counter():
    """T3: shared_counter
    Both cores: 100 x INC 0x100, starting at cycle 0.
    """
    c0 = ["# T3: Core 0 atomic increments (100x)"] + ["0 INC 0x100 -" for _ in range(100)]
    c1 = ["# T3: Core 1 atomic increments (100x)"] + ["0 INC 0x100 -" for _ in range(100)]
    exp = ["# Final counter value must equal 200 exactly", "VALUE 0x100 200"]
    write_test("shared_counter", c0, c1, exp)


def gen_t4_producer_consumer():
    """T4: producer_consumer
    Core 0: STORE 0x300 42, then STORE 0x410 1 (flag).
    Core 1: WAIT 0x410 1, then LOAD 0x300 expecting 42.
    """
    c0 = [
        "# T4: Producer writes data, then signals flag",
        "0 STORE 0x300 42",
        "0 STORE 0x410 1",
    ]
    c1 = [
        "# T4: Consumer spins on flag, then reads data",
        "0 WAIT 0x410 1",
        "0 LOAD 0x300 42",
    ]
    exp = ["VALUE 0x300 42", "VALUE 0x410 1"]
    write_test("producer_consumer", c0, c1, exp)


def gen_t5_eviction_writeback():
    """T5: eviction_writeback
    Core 0 only: STORE 0x100 7, STORE 0x200 9, LOAD 0x100 expecting 7.
    All three map to the same cache index (bits 7:4 == 0).
    """
    c0 = [
        "# T5: Colliding addresses forcing eviction and writeback",
        "0 STORE 0x100 7",
        "0 STORE 0x200 9",
        "0 LOAD 0x100 7",
    ]
    c1 = ["# Core 1 idle in T5"]
    exp = ["VALUE 0x100 7", "VALUE 0x200 9"]
    write_test("eviction_writeback", c0, c1, exp)


def gen_t6_upgrade_race():
    """T6: upgrade_race
    Core 0: cycle 0 LOAD 0x100. Core 1: cycle 50 LOAD 0x100.
    Then both at cycle 100: Core 0 STORE 0x100 7, Core 1 STORE 0x100 9.
    """
    c0 = [
        "# T6: Core 0 reads at cycle 0, stores at cycle 100",
        "0 LOAD 0x100 -",
        "100 STORE 0x100 7",
    ]
    c1 = [
        "# T6: Core 1 reads at cycle 50, stores at cycle 100",
        "50 LOAD 0x100 -",
        "100 STORE 0x100 9",
    ]
    exp = [
        "VALUE 0x100 9",
        "STATE 1 0x100 M",
        "STATE 0 0x100 I",
    ]
    write_test("upgrade_race", c0, c1, exp)


def main():
    print("Generating six core test directories (T1 to T6) under traces/ ...")
    gen_t1_private_data()
    gen_t2_read_sharing()
    gen_t3_shared_counter()
    gen_t4_producer_consumer()
    gen_t5_eviction_writeback()
    gen_t6_upgrade_race()
    print("T1 to T6 generated successfully.")


if __name__ == "__main__":
    main()
