#pragma once

#include <d3d11.h>
#include <fastgltf/core.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>
#include <string>
#include <wrl/client.h>
#include <vector>
#include "Curvature.h"

using Microsoft::WRL::ComPtr;

class Model
{
private:
	struct Vertex
	{
		glm::vec3 position;
		glm::vec2 uv;
		// curvature tensor split into (xx yy zz) and (xy xz yz), interpolated by the geometry shader
		glm::vec3 curvatureDiagonal;
		glm::vec3 curvatureOffDiagonal;
		float reliability;
		glm::vec3 normal;
		//glm::vec4 tangent;
	};

public:
	struct MeshPart
	{
		UINT indexOffset = 0;
		UINT indexCount = 0;
		bool opaque = true;
		glm::vec4 albedo = glm::vec4(2.0f);
		float roughness = 0.2f;
		ComPtr<ID3D11ShaderResourceView> albedoTexture;
		ComPtr<ID3D11ShaderResourceView> roughnessTexture;
	};

	Model();
	~Model();

	void Initialize(uint64_t uid);
	bool Load(ID3D11Device* device, ID3D11DeviceContext* deviceContext, const char* filename);
	
	void Render(ID3D11DeviceContext* context);
	
	int GetIndexCount();
	const std::vector<MeshPart>& GetMeshParts();
	glm::vec3 GetPosition();
	glm::vec3 GetRotation();
	glm::vec3 GetScale();
	glm::mat4 GetWorldMatrix();

	void SetPosition(glm::vec3 newPos);
	void SetRotation(glm::vec3 newRot);
	void SetScale(glm::vec3 newScl);

	std::wstring GetName();
	uint64_t GetUID();

private:
	void CalculateNormals();
	void CalculateCrossField();
	bool CreateBuffers(ID3D11Device* device);

	void Autonormalize(float diameter = 1.0f);

	bool LoadPLY(const char* filename);
	bool LoadOBJ(const char* filename);
	bool LoadGLB(ID3D11Device* device, ID3D11DeviceContext* deviceContext, const char* filename);

private:
	uint64_t m_uid = 0;

	glm::vec3 m_position = glm::vec3();
	glm::vec3 m_rotation = glm::vec3();
	glm::vec3 m_scale = glm::vec3(1);
	//glm::mat4 m_worldMatrix = glm::mat4(1.0f);

	std::wstring m_name;
	uint32_t m_vertexCount = 0;
	ComPtr<ID3D11Buffer> m_vertexBuffer;
	ComPtr<ID3D11Buffer> m_indexBuffer;
	std::vector<Vertex> m_vertices;
	std::vector<uint32_t> m_indices;
	std::vector<MeshPart> m_meshParts;

	std::vector<CurvatureInfo> m_curvatures;
	glm::vec4 m_tangent = glm::vec4();
};
