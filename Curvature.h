#pragma once

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

struct CurvatureInfo
{
	bool reliable = false;
	// kappa1 has the larger magnitude, both in world units
	float kappa1 = 0.0f;
	float kappa2 = 0.0f;
	glm::vec3 dir1 = glm::vec3(0.0f);
	glm::vec3 dir2 = glm::vec3(0.0f);
};

class Curvature
{
public:
	// worldScale converts object units to world units so thresholds and curvatures stay in world space
	static std::vector<CurvatureInfo> Compute(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, float worldScale);

	// k1 d1 d1^T + k2 d2 d2^T, sign free in the directions so it can be interpolated
	static glm::mat3 Tensor(const CurvatureInfo& info);

	static constexpr float RELIABLE_RATIO = 0.6f;
	static constexpr float CURVATURE_THRESHOLD = 30.0f;
	static constexpr int MIN_FIT_POINTS = 12;
	static constexpr int MAX_RINGS = 3;
};
