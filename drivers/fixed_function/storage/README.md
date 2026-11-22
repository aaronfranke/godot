# Fixed Function resource storage

This folder owns CPU-side rendering resources and their dependencies. Accepted CPU data remains authoritative when GPU uploads are deferred; upload copies can be resized, converted, or rebuilt for device capabilities without changing the source data. Material interpretation lives in [materials](../materials/), while rendering-server API adapters live in [engine](../engine/).
