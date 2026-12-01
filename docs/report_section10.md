# Section 10. Conclusion, limitations and references

## 10.1 Conclusion

The simulator demonstrates MESI and MSI on private L1 caches with a serialized snooping bus. The workload suite reproduced clean sharing, silent exclusive writes, dirty eviction, grant-time upgrade conversion and atomic increments. The injected BusRdX fault produced two Modified owners, which invariant 1 detected. The measured workloads also show how line placement and access order influence traffic, latency and lost updates.

## 10.2 Limitations and future work

Deterministic traces model a selected set of memory operations. The system is limited to four blocking cores, small direct-mapped caches, one atomic bus and fixed latency costs. The tests and runtime checkers exercise specific behaviors at defined events. Extending the workload suite could improve coverage and support fixed-workload scaling experiments. Set-associative caches, split transactions and directory-based coherence are possible extensions to the model.

## 10.3 References

1. Nagarajan, V., Sorin, D. J., Hill, M. D., and Wood, D. A. (2020). [*A Primer on Memory Consistency and Cache Coherence*, 2nd ed.](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf). Morgan & Claypool. Chapters 2, 6 and 7.
2. Papamarcos, M. S., and Patel, J. H. (1984). [A low-overhead coherence solution for multiprocessors with private cache memories](https://dl.acm.org/doi/10.1145/800015.808204). *ISCA*, 348–354.
3. Jouppi, N. P. (1991). [*Cache Write Policies and Performance*](https://archive.computerhistory.org/resources/access/text/2024/09/102749917-05-0002-acc.pdf#page=4). Digital Equipment Corporation, Western Research Laboratory, Research Report 91/12.
4. CS-339 MESI project team (2026). *MESI Cache Coherence (C++): Master Plan*, version 2. Internal project specification.
