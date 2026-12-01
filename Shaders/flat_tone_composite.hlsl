Texture2D albedoTexture : register(t0);
Texture2D edgeTexture : register(t1);
Texture2D neuralHatchTexture : register(t2);
Texture2D perpendicularHatchTexture : register(t3);
Texture2D toneTexture : register(t4);
Texture2D depthTexture : register(t5);

cbuffer ToneThresholdBuffer : register(b0)
{
    float primaryHatchThreshold;
    float perpendicularHatchThreshold;
    float2 toneThresholdPadding;
};

struct PixelInputType
{
    float2 uv : TEXCOORD0;
    float4 position : SV_POSITION;
};

float4 FlatToneCompositePixelShader(PixelInputType input) : SV_TARGET
{
    int2 pixel = int2(input.position.xy);
    if (depthTexture.Load(int3(pixel, 0)).r >= 0.99999f)
        return float4(0.3f, 0.3f, 0.3f, 1.0f);

    float3 albedo = albedoTexture.Load(int3(pixel, 0)).rgb;
    float edge = edgeTexture.Load(int3(pixel, 0)).r;
    float neuralHatch = neuralHatchTexture.Load(int3(pixel, 0)).r;
    float perpendicularHatch = perpendicularHatchTexture.Load(int3(pixel, 0)).r;
    float tone = toneTexture.Load(int3(pixel, 0)).r;

    float darkHatch = tone <= primaryHatchThreshold ? neuralHatch : 1.0f;
    float perpendicularInk = tone <= perpendicularHatchThreshold ? perpendicularHatch : 1.0f;
    float ink = min(edge, min(darkHatch, perpendicularInk));
    return float4(albedo * ink, 1);
}
