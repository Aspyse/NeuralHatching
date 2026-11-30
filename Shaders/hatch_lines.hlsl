struct LineVertex
{
    float2 pos;
    float active;
    float padding;
};

StructuredBuffer<LineVertex> LineVertices : register(t0);

cbuffer HatchLineBuffer : register(b0)
{
    float2 ScreenSize;
    float LineWidthPx;
    int StepsPerSeed;

    float3 LineColor;
    float pad;
};

struct PixelInputType
{
    float4 position : SV_POSITION;
    float coverageDist : TEXCOORD0;
};

float4 UVToClip(float2 uv)
{
    float2 ndc = uv * 2.0 - 1.0;
    ndc.y = -ndc.y;
    return float4(ndc, 0.0, 1.0);
}

PixelInputType HatchLineVertexShader(uint vertexID : SV_VertexID)
{
    PixelInputType output;

    uint quadVert = vertexID % 6;
    uint segmentID = vertexID / 6;
    uint seedID = segmentID / StepsPerSeed;
    uint stepID = segmentID % StepsPerSeed;

    uint vertsPerSeed = StepsPerSeed + 1;
    LineVertex a = LineVertices[seedID * vertsPerSeed + stepID];
    LineVertex b = LineVertices[seedID * vertsPerSeed + stepID + 1];

    if (a.active < 0.5 || b.active < 0.5)
    {
        output.position = float4(0, 0, 0, 1);
        output.coverageDist = 0.0;
        return output;
    }

    float2 pixelA = (UVToClip(a.pos).xy * 0.5 + 0.5) * ScreenSize;
    float2 pixelB = (UVToClip(b.pos).xy * 0.5 + 0.5) * ScreenSize;

    float2 dir = normalize(pixelB - pixelA);
    float2 normal = float2(-dir.y, dir.x);

    float halfWidth = LineWidthPx * 0.5 + 1.0;

    float2 corner;
    float side;
    if (quadVert == 0)      { corner = pixelA; side = -1.0; }
    else if (quadVert == 1) { corner = pixelA; side =  1.0; }
    else if (quadVert == 2) { corner = pixelB; side = -1.0; }
    else if (quadVert == 3) { corner = pixelA; side =  1.0; }
    else if (quadVert == 4) { corner = pixelB; side =  1.0; }
    else                    { corner = pixelB; side = -1.0; }

    float2 pixelPos = corner + normal * halfWidth * side;

    float2 clipPos = pixelPos / ScreenSize * 2.0 - 1.0;

    output.position = float4(clipPos, 0.0, 1.0);
    output.coverageDist = halfWidth * side;

    return output;
}

float4 HatchLinePixelShader(PixelInputType input) : SV_TARGET
{
    float aa = fwidth(input.coverageDist);
    float coverage = 1.0 - saturate((abs(input.coverageDist) - LineWidthPx * 0.5) / max(aa, 1e-5));

    if (coverage <= 0.001)
        discard;

    return float4(LineColor, coverage);
}
