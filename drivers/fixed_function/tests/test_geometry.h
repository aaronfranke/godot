#ifndef TEST_FIXED_FUNCTION_GEOMETRY_H
#define TEST_FIXED_FUNCTION_GEOMETRY_H

#include "drivers/fixed_function/core/graphics_device.h"

#include <vector>

class TestFixedFunctionGeometry {
	static void _triangles(FixedFunctionVertex *const r_vertices);

public:
	static bool partition();
	static bool create(FixedFunctionGraphicsDevice &p_device, RID &r_geometry, const bool p_dense = false);
	static bool create_nonindexed(FixedFunctionGraphicsDevice &p_device, RID &r_geometry);
	static bool draw(FixedFunctionGraphicsDevice &p_device, const RID p_geometry, const bool p_reference, std::vector<uint32_t> &r_pixels, const RID p_texture = RID());
	static bool benchmark(FixedFunctionGraphicsDevice &p_device, const char *const p_path);
};

#endif // TEST_FIXED_FUNCTION_GEOMETRY_H
