#include "Curvature.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace
{
	int failures = 0;

	void Check(bool condition, const std::string& message)
	{
		if (!condition) {
			std::printf("FAIL %s\n", message.c_str());
			failures++;
		}
	}

	struct Mesh
	{
		std::vector<glm::vec3> positions;
		std::vector<uint32_t> indices;
	};

	// Grid over (s t) in [0 1]^2 mapped through surface, optionally sharing the seam column
	Mesh MakeGrid(int columns, int rows, bool wrapColumns, const std::function<glm::vec3(float, float)>& surface)
	{
		Mesh mesh;
		for (int r = 0; r <= rows; r++)
			for (int c = 0; c <= columns; c++)
				mesh.positions.push_back(surface(float(c) / columns, float(r) / rows));

		auto at = [&](int c, int r) { return uint32_t(r * (columns + 1) + (wrapColumns ? c % columns : c)); };
		for (int r = 0; r < rows; r++)
			for (int c = 0; c < columns; c++) {
				mesh.indices.insert(mesh.indices.end(), { at(c, r), at(c + 1, r), at(c + 1, r + 1) });
				mesh.indices.insert(mesh.indices.end(), { at(c, r), at(c + 1, r + 1), at(c, r + 1) });
			}
		return mesh;
	}

	const float PI = 3.14159265f;

	glm::vec3 Cylinder(float s, float t, float radius)
	{
		float angle = 2.0f * PI * s;
		return glm::vec3(radius * std::cos(angle), radius * std::sin(angle), 2.0f * t - 1.0f);
	}

	void TestSphere()
	{
		const float radius = 0.5f;
		Mesh mesh = MakeGrid(64, 48, false, [&](float s, float t) {
			float theta = 2.0f * PI * s, phi = PI * (0.15f + 0.7f * t);
			return radius * glm::vec3(std::sin(phi) * std::cos(theta), std::sin(phi) * std::sin(theta), std::cos(phi));
		});

		auto result = Curvature::Compute(mesh.positions, mesh.indices, 1.0f);
		const CurvatureInfo& mid = result[24 * 65 + 20];
		Check(std::abs(std::abs(mid.kappa1) - 1.0f / radius) < 0.05f / radius, "sphere kappa1 is 1 over radius");
		Check(std::abs(std::abs(mid.kappa2) - 1.0f / radius) < 0.05f / radius, "sphere kappa2 is 1 over radius");
		Check(std::abs(mid.kappa1 - mid.kappa2) < 0.1f / radius, "sphere is umbilic");
	}

	void TestCylinderAndScale()
	{
		const float radius = 0.25f;
		const float worldScale = 2.0f;
		Mesh mesh = MakeGrid(48, 40, true, [&](float s, float t) { return Cylinder(s, t, radius); });

		auto result = Curvature::Compute(mesh.positions, mesh.indices, worldScale);
		const CurvatureInfo& mid = result[20 * 49 + 7];
		float expected = 1.0f / (radius * worldScale);
		Check(std::abs(std::abs(mid.kappa1) - expected) < 0.05f * expected, "cylinder kappa1 is 1 over world radius");
		Check(std::abs(mid.kappa2) < 0.05f * expected, "cylinder kappa2 is zero");
		Check(std::abs(mid.dir2.z) > 0.99f, "cylinder minor direction follows the axis");
		Check(std::abs(mid.dir1.z) < 0.05f, "cylinder major direction goes around");
	}

	void TestSeamWelding()
	{
		const float radius = 0.25f;
		Mesh welded = MakeGrid(48, 40, true, [&](float s, float t) { return Cylinder(s, t, radius); });
		// unwrapped grid duplicates the seam column at s = 1, like a UV seam split
		Mesh split = MakeGrid(48, 40, false, [&](float s, float t) { return Cylinder(s == 1.0f ? 0.0f : s, t, radius); });

		auto weldedResult = Curvature::Compute(welded.positions, welded.indices, 1.0f);
		auto splitResult = Curvature::Compute(split.positions, split.indices, 1.0f);

		const uint32_t seamStart = 20 * 49;
		const uint32_t seamEnd = 20 * 49 + 48;
		Check(std::abs(splitResult[seamStart].kappa1 - weldedResult[seamStart].kappa1) < 1e-3f, "seam start matches welded mesh");
		Check(std::abs(splitResult[seamEnd].kappa1 - splitResult[seamStart].kappa1) < 1e-6f, "both seam copies agree");
		Check(std::abs(std::abs(splitResult[seamEnd].kappa1) - 1.0f / radius) < 0.05f / radius, "seam copy has cylinder curvature");
	}

	void TestDegenerateInputs()
	{
		Mesh triangle{ { glm::vec3(0, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0) }, { 0, 1, 2 } };
		auto result = Curvature::Compute(triangle.positions, triangle.indices, 1.0f);
		bool allUnreliable = true;
		for (const auto& info : result)
			allUnreliable = allUnreliable && !info.reliable && info.kappa1 == 0.0f && info.kappa2 == 0.0f;
		Check(allUnreliable, "fewer than three neighbours stay unreliable");

		Mesh flat = MakeGrid(8, 8, false, [](float s, float t) { return glm::vec3(s, t, 0.0f); });
		auto flatResult = Curvature::Compute(flat.positions, flat.indices, 1.0f);
		const CurvatureInfo& center = flatResult[4 * 9 + 4];
		Check(std::abs(center.kappa1) < 1e-4f && !center.reliable, "plane has zero curvature");

		Check(Curvature::Compute({}, {}, 1.0f).empty(), "empty mesh");
	}

	void TestReliabilityIsNotScaleDependentAcrossCalls()
	{
		const float radius = 0.01f;
		Mesh mesh = MakeGrid(48, 40, true, [&](float s, float t) { return Cylinder(s, 0.02f * t, radius); });
		auto first = Curvature::Compute(mesh.positions, mesh.indices, 1.0f);
		auto second = Curvature::Compute(mesh.positions, mesh.indices, 1.0f);
		const uint32_t mid = 20 * 49 + 7;
		Check(first[mid].reliable == second[mid].reliable, "threshold does not accumulate across calls");
		Check(first[mid].reliable, "sharp cylinder is reliable");
	}

	void TestWideFitResistsNoise()
	{
		// dense noisy cylinder, noise near 10 pct of the edge length like a scan
		const float radius = 0.25f;
		uint32_t seed = 12345;
		auto jitter = [&]() {
			seed = seed * 1664525u + 1013904223u;
			return (float(seed >> 8) / float(1u << 24) - 0.5f) * 0.0016f;
		};
		Mesh mesh = MakeGrid(240, 160, true, [&](float s, float t) { return Cylinder(s, t, radius); });
		for (auto& p : mesh.positions)
			p += glm::vec3(jitter(), jitter(), jitter());

		auto result = Curvature::Compute(mesh.positions, mesh.indices, 1.0f);
		int aligned = 0, total = 0;
		for (int r = 40; r < 120; r++)
			for (int c = 0; c < 240; c += 7) {
				total++;
				aligned += std::abs(result[r * 241 + c].dir2.z) > 0.98f ? 1 : 0;
			}
		Check(aligned > total * 9 / 10, "noisy cylinder keeps its axis direction");
	}

	void TestTensorIsSignFree()
	{
		CurvatureInfo info;
		info.kappa1 = 3.0f;
		info.kappa2 = -1.0f;
		info.dir1 = glm::vec3(1, 0, 0);
		info.dir2 = glm::vec3(0, 1, 0);
		CurvatureInfo flipped = info;
		flipped.dir1 = -info.dir1;
		flipped.dir2 = -info.dir2;

		glm::mat3 a = Curvature::Tensor(info), b = Curvature::Tensor(flipped);
		bool equal = true;
		for (int c = 0; c < 3; c++)
			for (int r = 0; r < 3; r++)
				equal = equal && a[c][r] == b[c][r];
		Check(equal, "tensor ignores direction signs");
		Check(a[0][0] == 3.0f && a[1][1] == -1.0f, "tensor keeps eigenvalues");
	}
}

int main()
{
	TestSphere();
	TestCylinderAndScale();
	TestSeamWelding();
	TestDegenerateInputs();
	TestReliabilityIsNotScaleDependentAcrossCalls();
	TestWideFitResistsNoise();
	TestTensorIsSignFree();

	if (failures == 0)
		std::printf("all curvature tests passed\n");
	return failures == 0 ? 0 : 1;
}
