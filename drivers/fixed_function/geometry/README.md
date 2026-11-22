# Fixed Function geometry uploads

This folder builds and caches derived geometry for backend submission. Source meshes remain authoritative in [storage](../storage/), while upload packing, batching, and cached variants adapt copies to device requirements. Backend vertex and index limits apply to submitted batches, not to the complexity of the source mesh.
