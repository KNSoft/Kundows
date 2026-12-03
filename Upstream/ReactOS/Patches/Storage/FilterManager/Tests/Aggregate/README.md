# Single-frame mixed inventory

[RunHost.py](RunHost.py) uses a private MSVC/Ninja build's generated DDK. It binds the pin's filesystem notification registration, unregistration and enumeration bodies and `fltmc`'s actual `ListFilters` class choice. [AggregateHost.c](AggregateHost.c) includes the existing [management tests](../Management/ManagementHost.c); use this runner for the seven-layer build. The sealed amd64 run passed 1,688 assertions including 376 management checks.

Separate tests exercise a legacy peer above and below a mini frame, empty and nonempty lists, short/exact buffers and release of references after retry, allocation failure and removal. These are controlled host objects; legacy participation in a *guest* is measured by the [serial guest fixture](Guest/README.md). See [the implementation comparison](../../Analysis/Aggregate.md) and [host build commands](../RC2/README.md).
