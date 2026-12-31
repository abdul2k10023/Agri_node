# Moisture-node product intent

**Current.** An operator places a probe in the growing medium and uses a Pi to follow changes in its charge time. The always-awake node joins an existing Thread network as a child. Once the collector opens a session, the node sends a first batch and then measures at 20-minute intervals. An open USB terminal is optional.

**Current.** The node provides ten raw times in acquisition order, including failed samples. The operator can capture dry and wet references with the button. A compatible collector logs the references from the handshake. The Pi display uses the references for its percentage view and can show raw readings without them. The collector's publisher handles PC database delivery.

**Agreed.** The operator wants distinct valid batches, including late arrivals, kept in the PC database even if the PC was offline when the Pi acknowledged them. The [requirements](requirements.md) identify which part of this behavior belongs to the receiver.
