# AGG: distinguish legacy registration from minifilter membership

The two WDK minis stay registered while `QAAGPEER` alone registers for filesystem notifications. [Peer.c](Peer.c) creates no device or instance. It registers and unregisters the same callback and driver object. Each phase starts a fresh public probe. The legacy Basic arm contains a counted name, not a frame, altitude or instance count.

Use the [fixture build and serial procedure](../../RC2/README.md). [RunAgg.cmd](RunAgg.cmd) runs only in the matching installed ReactOS test guest; `CANDIDATE` and the verified installer hash are required. The tested order was pre (two minis), mixed (add peer), post (stop only peer), final (remove fixtures). Keeping the peer service and file present during the post scan distinguishes live registration from installed configuration.

[CheckAgg.py](CheckAgg.py) checks the two global scans, peer discriminator, row order, required lengths, retry, exhaustion, closes and mini-only CLI fallback. An unsupported class or an empty CLI line is not a pass. In the [historical RC2 guest](../../../Analysis/RC2Guest.md), Full/Basic counts were **2/2, 2/3, 2/2, 0/0**. On an interrupted run use only this fixture's `UNDO` with the same media and installer hash, or restore the disposable guest. Do not remove unrelated drivers.
