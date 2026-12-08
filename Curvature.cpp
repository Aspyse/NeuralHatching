#include "Curvature.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <Eigen/Dense>

#include "Logging.h"

namespace
{
	struct PositionKey
	{
		uint32_t x, y, z;
		bool operator==(const PositionKey& other) const { return x == other.x && y == other.y && z == other.z; }
	};

	struct PositionKeyHash
	{
		size_t operator()(const PositionKey& key) const
		{
			size_t h = key.x;
			h = h * 0x9E3779B97F4A7C15ull ^ key.y;
			h = h * 0x9E3779B97F4A7C15ull ^ key.z;
			return h;
		}
	};

	uint32_t FloatBits(float value)
	{
		// adding zero folds -0 into +0 so both weld together
		value += 0.0f;
		uint32_t bits = 0;
		std::memcpy(&bits, &value, sizeof(bits));
		return bits;
	}

	// Maps every vertex to the first vertex at the same position so seam splits share one neighbourhood
	std::vector<uint32_t> WeldByPosition(const std::vector<glm::vec3>& positions)
	{
		std::unordered_map<PositionKey, uint32_t, PositionKeyHash> firstAt;
		firstAt.reserve(positions.size());
		std::vector<uint32_t> weld(positions.size());
		for (uint32_t i = 0; i < positions.size(); i++) {
			PositionKey key{ FloatBits(positions[i].x), FloatBits(positions[i].y), FloatBits(positions[i].z) };
			weld[i] = firstAt.try_emplace(key, i).first->second;
		}
		return weld;
	}

	struct WeldedMesh
	{
		std::vector<std::vector<uint32_t>> neighbors;
		std::vector<glm::dvec3> areaNormals;
	};

	WeldedMesh BuildWeldedMesh(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, const std::vector<uint32_t>& weld)
	{
		WeldedMesh mesh;
		mesh.neighbors.resize(positions.size());
		mesh.areaNormals.assign(positions.size(), glm::dvec3(0.0));

		for (size_t f = 0; f + 2 < indices.size(); f += 3) {
			uint32_t a = weld[indices[f]], b = weld[indices[f + 1]], c = weld[indices[f + 2]];
			if (a == b || b == c || a == c)
				continue;

			glm::dvec3 pa = positions[a], pb = positions[b], pc = positions[c];
			glm::dvec3 faceNormal = glm::cross(pb - pa, pc - pa);
			mesh.areaNormals[a] += faceNormal;
			mesh.areaNormals[b] += faceNormal;
			mesh.areaNormals[c] += faceNormal;

			mesh.neighbors[a].push_back(b);
			mesh.neighbors[a].push_back(c);
			mesh.neighbors[b].push_back(a);
			mesh.neighbors[b].push_back(c);
			mesh.neighbors[c].push_back(a);
			mesh.neighbors[c].push_back(b);
		}

		for (auto& list : mesh.neighbors) {
			std::sort(list.begin(), list.end());
			list.erase(std::unique(list.begin(), list.end()), list.end());
		}
		return mesh;
	}

	// Breadth first rings around center, at least two rings and more until MIN_FIT_POINTS or MAX_RINGS
	void GatherNeighborhood(uint32_t center, const WeldedMesh& mesh, std::vector<uint32_t>& out, std::unordered_map<uint32_t, int>& visited)
	{
		out.clear();
		visited.clear();
		visited[center] = 0;
		std::vector<uint32_t> frontier{ center };

		for (int ring = 1; ring <= Curvature::MAX_RINGS; ring++) {
			std::vector<uint32_t> next;
			for (uint32_t v : frontier)
				for (uint32_t n : mesh.neighbors[v])
					if (visited.try_emplace(n, ring).second)
						next.push_back(n);

			out.insert(out.end(), next.begin(), next.end());
			frontier.swap(next);
			if (frontier.empty() || (ring >= 2 && out.size() >= Curvature::MIN_FIT_POINTS))
				break;
		}
	}

	glm::dvec3 AnyPerpendicular(const glm::dvec3& n)
	{
		glm::dvec3 axis = std::abs(n.x) < 0.9 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 1, 0);
		return glm::normalize(glm::cross(n, axis));
	}

	struct QuadricFit
	{
		double kappaMajor = 0.0;
		double kappaMinor = 0.0;
		glm::dvec3 dirMajor = glm::dvec3(0.0);
		glm::dvec3 dirMinor = glm::dvec3(0.0);
	};

	// Least squares height field z = a x^2 + b xy + c y^2 + d x + e y in the vertex frame
	// Principal curvatures come from the fitted surface at the vertex itself
	bool FitQuadric(const glm::dvec3& origin, const glm::dvec3& normal, const std::vector<glm::vec3>& positions,
		const std::vector<uint32_t>& neighborhood, QuadricFit& fit)
	{
		const glm::dvec3 u = AnyPerpendicular(normal);
		const glm::dvec3 v = glm::cross(normal, u);

		const int count = static_cast<int>(neighborhood.size());
		double meanSquared = 0.0;
		for (uint32_t i : neighborhood) {
			glm::dvec3 d = glm::dvec3(positions[i]) - origin;
			meanSquared += glm::dot(d, d);
		}
		// fit in units of the neighbourhood radius to keep the system well conditioned
		const double h = std::sqrt(meanSquared / count);
		if (!(h > 0.0))
			return false;

		const bool withSlope = count >= 5;
		const int unknowns = withSlope ? 5 : 3;
		Eigen::MatrixXd A(count, unknowns);
		Eigen::VectorXd z(count);
		for (int r = 0; r < count; r++) {
			glm::dvec3 d = (glm::dvec3(positions[neighborhood[r]]) - origin) / h;
			double x = glm::dot(d, u), y = glm::dot(d, v);
			A(r, 0) = x * x;
			A(r, 1) = x * y;
			A(r, 2) = y * y;
			if (withSlope) {
				A(r, 3) = x;
				A(r, 4) = y;
			}
			z(r) = glm::dot(d, normal);
		}

		Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(A);
		if (qr.rank() < unknowns)
			return false;
		Eigen::VectorXd c = qr.solve(z);
		if (!c.allFinite())
			return false;

		const double fx = withSlope ? c(3) : 0.0;
		const double fy = withSlope ? c(4) : 0.0;
		const double w = std::sqrt(1.0 + fx * fx + fy * fy);

		Eigen::Matrix2d first;
		first << 1.0 + fx * fx, fx * fy,
			fx * fy, 1.0 + fy * fy;
		Eigen::Matrix2d second;
		second << 2.0 * c(0) / w, c(1) / w,
			c(1) / w, 2.0 * c(2) / w;

		Eigen::GeneralizedSelfAdjointEigenSolver<Eigen::Matrix2d> solver(second, first);
		if (solver.info() != Eigen::Success)
			return false;

		const glm::dvec3 tangentX = u + fx * normal;
		const glm::dvec3 tangentY = v + fy * normal;
		auto toObjectSpace = [&](int column) {
			Eigen::Vector2d e = solver.eigenvectors().col(column);
			return glm::normalize(e(0) * tangentX + e(1) * tangentY);
		};

		// eigenvalues come out ascending, major is the one with the larger magnitude
		const int major = std::abs(solver.eigenvalues()(1)) >= std::abs(solver.eigenvalues()(0)) ? 1 : 0;
		fit.kappaMajor = solver.eigenvalues()(major) / h;
		fit.kappaMinor = solver.eigenvalues()(1 - major) / h;
		fit.dirMajor = toObjectSpace(major);
		fit.dirMinor = toObjectSpace(1 - major);

		auto finite = [](const glm::dvec3& d) { return std::isfinite(d.x) && std::isfinite(d.y) && std::isfinite(d.z); };
		return std::isfinite(fit.kappaMajor) && std::isfinite(fit.kappaMinor) && finite(fit.dirMajor) && finite(fit.dirMinor);
	}
}

std::vector<CurvatureInfo> Curvature::Compute(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, float worldScale)
{
	std::vector<CurvatureInfo> curvatures(positions.size());
	if (positions.empty() || !(worldScale > 0.0f))
		return curvatures;

	const std::vector<uint32_t> weld = WeldByPosition(positions);
	const WeldedMesh mesh = BuildWeldedMesh(positions, indices, weld);

	Logging::DEBUG_LOG(L"FITTING CURVATURE...");
	Logging::DEBUG_START();

	std::vector<uint32_t> neighborhood;
	std::unordered_map<uint32_t, int> visited;
	for (uint32_t i = 0; i < positions.size(); i++) {
		Logging::DEBUG_BAR(i, positions.size());

		// welded copies come later than their representative so it is already solved
		if (weld[i] != i) {
			curvatures[i] = curvatures[weld[i]];
			continue;
		}

		// unsolved vertices stay unreliable with zero curvature
		const double normalLength = glm::length(mesh.areaNormals[i]);
		if (mesh.neighbors[i].size() < 3 || !(normalLength > 0.0))
			continue;

		GatherNeighborhood(i, mesh, neighborhood, visited);

		QuadricFit fit;
		const glm::dvec3 normal = mesh.areaNormals[i] / normalLength;
		if (!FitQuadric(glm::dvec3(positions[i]), normal, positions, neighborhood, fit))
			continue;

		CurvatureInfo& info = curvatures[i];
		info.kappa1 = static_cast<float>(fit.kappaMajor / worldScale);
		info.kappa2 = static_cast<float>(fit.kappaMinor / worldScale);
		info.dir1 = glm::vec3(fit.dirMajor);
		info.dir2 = glm::vec3(fit.dirMinor);
		info.reliable = std::abs(info.kappa1) >= CURVATURE_THRESHOLD &&
			std::abs(info.kappa2) <= RELIABLE_RATIO * std::abs(info.kappa1);
	}

	return curvatures;
}

glm::mat3 Curvature::Tensor(const CurvatureInfo& info)
{
	return info.kappa1 * glm::outerProduct(info.dir1, info.dir1) + info.kappa2 * glm::outerProduct(info.dir2, info.dir2);
}
