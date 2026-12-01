# Section 2. Background

## 2.1 Cache coherence and ownership

Private caches can retain several copies of a shared physical cache line. A store in one cache can make the other copies stale unless the system coordinates reads and writes. A coherence protocol maintains a consistent order of writes to each location and ensures readers see the appropriate value for that order. A memory consistency model also specifies which orderings are visible across different locations. Coherence of individual accesses alone cannot make a software load-add-store sequence atomic. [Nagarajan et al., Chapters 2 and 6](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf)

## 2.2 Write-back and write-allocate

A write-back cache modifies its local line and delays updating backing memory. The line is dirty when the cache has a newer version than memory. An eviction or a coherence event can require that data to be written back. Write-allocate describes a separate decision: a write miss allocates space for the line in the cache. Fetching the old line on a write miss is another policy choice. This simulator uses write-back and write-allocate with fetch on write miss, preserving the other words when a store changes only one word of a line. [Jouppi, *Cache Write Policies and Performance*](https://archive.computerhistory.org/resources/access/text/2024/09/102749917-05-0002-acc.pdf#page=4)

## 2.3 Broadcast snooping and MSI/MESI

In a snooping design, peer caches observe a coherence request on a shared interconnect, consult their local tags, and respond or change their state. A shared bus provides a common request order. A write-invalidate protocol first acquires write permission by invalidating any peer copies. The permission applies to a line, so writes by different cores to different words in one line can still compete for ownership. [Nagarajan et al., Chapters 2 and 7](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf)

MSI uses Modified, Shared and Invalid states. MESI adds Exclusive to record that a clean line is held by exactly one cache. When that cache subsequently writes the line, it transitions to Modified locally. The optimization is useful for data first read and then written by the same core. The Illinois protocol is an early example of this approach on a time-shared bus. [Papamarcos and Patel, ISCA 1984](https://dl.acm.org/doi/10.1145/800015.808204) · [Nagarajan et al., §7.5](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf#page=145)
