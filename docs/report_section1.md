# Section 1. Introduction and objectives

Private L1 caches allow cores to reuse nearby data with low latency. When several cores cache the same physical line, a write in one cache can leave obsolete copies elsewhere. A snooping coherence protocol coordinates the copies by broadcasting line requests on a shared interconnect.

This project implements a cycle-stepped C++17 model of MESI and MSI. Up to four in-order cores replay memory traces against private direct-mapped L1 caches. A shared round-robin bus serializes requests, moves data, and exposes transaction latency. The simulator checks ownership and data at defined events, then tests final word values and line states where the workload supplies expectations.

The experiments isolate silent private writes, shared reads, atomic increments, WAIT synchronization, dirty evictions and competing upgrades. Additional traces compare padded and unpadded layouts and show why atomic read-modify-write matters even in a coherent system. The deliberate BusRdX fault demonstrates that the checker detects a specific protocol violation.
