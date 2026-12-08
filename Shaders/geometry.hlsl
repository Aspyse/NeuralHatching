cbuffer MatrixBuffer : register(b0)
{
    float4x4 worldMatrix;
    float4x4 viewMatrix;
    float4x4 projectionMatrix;
};

cbuffer MaterialBuffer : register(b1)
{
    float4 albedo;
    float roughness;
    uint hasAlbedoTexture;
    uint hasRoughnessTexture;
    float pad;
};

Texture2D albedoTexture : register(t0);
Texture2D roughnessTexture : register(t1);
SamplerState materialSampler : register(s0);

// per pixel confidence is gap / (gap + CONFIDENCE_HALF_GAP) with gap = |k1 - k2| in world units
static const float CONFIDENCE_HALF_GAP = 2.0f;
static const float DEGENERATE_GAP = 1e-6f;

struct VertexInputType
{
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
    float3 curvatureDiagonal : TEXCOORD1;
    float3 curvatureOffDiagonal : TEXCOORD2;
    float reliable : TEXCOORD3;
    float3 normal : NORMAL;
};

struct PixelInputType
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 curvatureDiagonal : TEXCOORD1;
    float3 curvatureOffDiagonal : TEXCOORD2;
    nointerpolation float reliable : TEXCOORD3;
    float3 normal : NORMAL;
};

PixelInputType GeometryVertexShader(VertexInputType input)
{
    PixelInputType output;
    
    float4 pos = float4(input.position, 1);

    output.position = mul(pos, worldMatrix);
    output.position = mul(output.position, viewMatrix);
    output.position = mul(output.position, projectionMatrix);

    output.uv = input.uv;
    output.normal = normalize(input.normal);

    // the tensor is sign free in the principal directions so blending it never cancels v against -v
    output.curvatureDiagonal = input.curvatureDiagonal;
    output.curvatureOffDiagonal = input.curvatureOffDiagonal;

    output.reliable = input.reliable;
    
    return output;
}

struct PixelOutputType
{
    float3 normal : SV_Target0;
    float3 hatch : SV_Target1;
    float3 hatch2 : SV_Target2;
    float reliable : SV_Target3;
    float4 albedo : SV_Target4;
    float roughness : SV_Target5;
    float4 confidence : SV_Target6;
};

struct PrincipalDirections
{
    float3 major;
    float3 minor;
    float gap;
};

// Eigen decomposition of the tensor restricted to the tangent plane of n, all in object space
PrincipalDirections ExtractPrincipalDirections(float3 diagonal, float3 offDiagonal, float3 n)
{
    float3x3 tensor = float3x3(
        diagonal.x, offDiagonal.x, offDiagonal.y,
        offDiagonal.x, diagonal.y, offDiagonal.z,
        offDiagonal.y, offDiagonal.z, diagonal.z);

    float3 axis = abs(n.x) < 0.9f ? float3(1.0f, 0.0f, 0.0f) : float3(0.0f, 1.0f, 0.0f);
    float3 t = normalize(cross(n, axis));
    float3 b = cross(n, t);

    float3 Tt = mul(tensor, t);
    float3 Tb = mul(tensor, b);
    float m00 = dot(t, Tt);
    float m01 = dot(t, Tb);
    float m11 = dot(b, Tb);

    float halfTrace = 0.5f * (m00 + m11);
    float gap = sqrt((m00 - m11) * (m00 - m11) + 4.0f * m01 * m01);
    float angle = gap > DEGENERATE_GAP ? 0.5f * atan2(2.0f * m01, m00 - m11) : 0.0f;

    // first direction has the larger eigenvalue, swap so major has the larger magnitude
    float3 first = cos(angle) * t + sin(angle) * b;
    float3 second = cross(n, first);
    bool firstIsMajor = abs(halfTrace + 0.5f * gap) >= abs(halfTrace - 0.5f * gap);

    PrincipalDirections result;
    result.major = firstIsMajor ? first : second;
    result.minor = firstIsMajor ? second : first;
    result.gap = gap;
    return result;
}

// directions are sign free so pick the one pointing right in view space for readable images
float3 EncodeViewDirection(float3 objectDirection, float3x3 worldView)
{
    float3 viewDirection = normalize(mul(objectDirection, worldView));
    if (viewDirection.x < 0.0f)
        viewDirection = -viewDirection;
    return viewDirection * 0.5f + 0.5f;
}

PixelOutputType GeometryPixelShader(PixelInputType input) : SV_TARGET
{
    PixelOutputType output;
    
    float3x3 worldView = (float3x3) mul(worldMatrix, viewMatrix);

    float3 objectNormal = normalize(input.normal);
    float3 normal = normalize(mul(objectNormal, worldView));
    normal = normal * 0.5f + 0.5f;

    PrincipalDirections principal = ExtractPrincipalDirections(input.curvatureDiagonal, input.curvatureOffDiagonal, objectNormal);
    float confidence = principal.gap / (principal.gap + CONFIDENCE_HALF_GAP);

    float4 materialAlbedo = albedo;
    if (hasAlbedoTexture) {
        materialAlbedo = albedoTexture.Sample(materialSampler, input.uv) * albedo;
    }

    output.normal = normal;
    output.hatch = EncodeViewDirection(principal.major, worldView);
    output.hatch2 = EncodeViewDirection(principal.minor, worldView);
    output.reliable = input.reliable;
    output.albedo = materialAlbedo;
    float rough = roughness;
    if (hasRoughnessTexture)
        rough = roughnessTexture.Sample(materialSampler, input.uv).g * roughness;
    output.roughness = rough;
    output.confidence = float4(confidence, confidence, confidence, 1.0f);

    return output;
}
