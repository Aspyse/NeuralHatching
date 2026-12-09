#include "Scene.h"

Scene::Scene() {}
Scene::~Scene() {}

bool Scene::LoadModel(ID3D11Device* device, ID3D11DeviceContext* deviceContext, const char* filename)
{
	Model model;
	model.Initialize(m_nextUID);
	// a failed load used to be added anyway as an empty, invisible model
	if (!model.Load(device, deviceContext, filename))
		return false;
	m_models[m_nextUID++] = std::make_unique<Model>(std::move(model));
	return true;
}

void Scene::DeleteModel(uint64_t uid)
{
	m_models.erase(uid);
}

const std::unordered_map<uint64_t, std::unique_ptr<Model>>& Scene::GetModels() const
{
	return m_models;
}
