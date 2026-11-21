#pragma once

#include "drivers/fixed_function/render_context.h"

#include <vector>

class TestFixedFunctionTextureAdaptation {
	friend class TestFixedFunctionSceneCPU;
	class FFTextureCapsScope {
		FixedFunctionGraphicsDevice::FFCapabilities &_caps;
		FixedFunctionGraphicsDevice::FFCapabilities _saved;

	public:
		explicit FFTextureCapsScope(FixedFunctionGraphicsDevice &p_device);
		~FFTextureCapsScope();
	};
	static bool _draw(FixedFunctionGraphicsDevice &p_device, const RID p_texture, const bool p_repeat, std::vector<uint32_t> &r_pixels);
	static bool _targets(FixedFunctionGraphicsDevice &p_device, std::vector<uint32_t> &r_pixels);
	static bool _compressed(FixedFunctionTextureStorage &p_storage, FixedFunctionGraphicsDevice &p_device, std::vector<uint32_t> &r_pixels);
	static bool _matches_data(const Ref<Image> &p_image, const Vector<uint8_t> &p_data);

public:
	static bool test(FixedFunctionRenderContext &p_context, FixedFunctionGraphicsDevice &p_device, std::vector<uint32_t> &r_pixels);
};
