# Section 10: Conclusion, Future Work, and References

**Author:** Hiba Rafique (501846)  
**Reviewer:** Zaina Zia (501113)  
**Date:** 30 November 2026 (Milestone D9)  
**Course:** CS-339 Computer Architecture  

---

## 10.1 Conclusion

This project successfully designed, implemented, and verified a cycle-accurate C++17 simulator modeling the **MESI cache coherence protocol** across multi-core private L1 caches connected via a shared atomic snooping bus.

Through modular separation of concerns—trace-replay cores and statistics collection, direct-mapped MESI cache controllers, and a round-robin bus arbiter with multi-cycle memory latency—the simulator accurately captures critical microarchitectural behaviors:
- **Zero-Traffic Private Writes:** Verified via Test T1, where the `Exclusive` (`E`) state enabled silent `E -> M` transitions and achieved a 91.7% cache hit rate with zero coherence overhead.
- **Race-Free Serialization:** Demonstrated in Test T6, where grant-time state evaluation (`onGrant()`) dynamically resolved concurrent upgrade races by converting invalidated `BusUpgr` requests into `BusRdX`.
- **Formal Invariant Enforcement:** Every cycle of every benchmark passed three continuous hardware invariants (Single Writer, Shadow Memory Latest-Write, and Clean Copy Equality), guaranteeing complete protocol correctness.
- **Empirical Workload Insights:** Stretch experiments quantified the 3.33x performance penalty of unpadded false sharing (T7), the lost-update hazard of non-atomic increments (T8), and the 99.9% bus saturation bottleneck when scaling contended workloads from 2 to 4 cores.

---

## 10.2 Future Work

While the current simulator models a complete snooping MESI architecture, several natural extensions can further broaden its architectural scope:
1. **Set-Associative L1 Caches & Replacement Policies:** Extending the 16-line direct-mapped cache array to 2-way or 4-way set-associative caches with LRU/PLRU replacement policies to study conflict miss reductions.
2. **Split-Transaction (Pipelined) Bus:** Replacing the atomic single-transaction bus with a split-transaction bus that decouples address/snoop phases from data-transfer phases, allowing multiple requests in flight simultaneously.
3. **Directory-Based Coherence & Mesh NoC:** Transitioning beyond shared-bus snooping (which saturated at 99.9% utilization with 4 cores in T3/T7) to a scalable directory-based coherence protocol over a 2D Mesh Network-on-Chip for 16+ cores.
4. **Out-of-Order Core & Store Buffers:** Modeling non-blocking caches with Miss Status Holding Registers (MSHRs) and store buffers to explore memory consistency models (TSO / Weak Ordering) alongside coherence.

---

## 10.3 References

1. Hennessy, J. L., & Patterson, D. A. (2017). *Computer Architecture: A Quantitative Approach* (6th ed.). Morgan Kaufmann. (Chapter 5: Thread-Level Parallelism & Snooping Cache Coherence).
2. Sorin, D. J., Hill, M. D., & Wood, D. A. (2011). *A Primer on Memory Consistency and Cache Coherence*. Synthesis Lectures on Computer Architecture, Morgan & Claypool Publishers.
3. Papamarcos, M. S., & Patel, J. H. (1984). *A Low-Overhead Coherence Solution for Multiprocessors with Private Cache Memories*. Proceedings of the 11th Annual International Symposium on Computer Architecture (ISCA '84), pp. 348–354. (Original introduction of the Illinois / MESI protocol).
4. Culler, D. E., Singh, J. P., & Gupta, A. (1999). *Parallel Computer Architecture: A Hardware/Software Approach*. Morgan Kaufmann. (Chapter 5: Shared Memory Multiprocessors).
