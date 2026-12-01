Texture2D<float2> CurvatureField : register(t0);
SamplerState LinearSampler : register(s0);

struct LineVertex
{
    float2 pos;
    float active;
    float padding;
};

RWStructuredBuffer<LineVertex> OutputBuffer : register(u0);
RWTexture2D<uint> OccupancyGrid : register(u1);

cbuffer TraceParams : register(b0)
{
    int MaxSteps;
    float StepSize;
    float2 BoundsMin;
    float2 BoundsMax;
    int TotalSeeds;
    int OccGridWidth;
    int OccGridHeight;
    int Perpendicular;
    float2 pad;
};

StructuredBuffer<float2> SeedPoints : register(t1);

[numthreads(64, 1, 1)]
void CSMain(uint3 DTid : SV_DispatchThreadID)
{
    uint id = DTid.x;
    if (id >= TotalSeeds)
        return;
    
    float2 currentPos = SeedPoints[id];
    uint offset = id * MaxSteps;
    bool isAlive = true;
    
    if (any(currentPos < BoundsMin) || any(currentPos > BoundsMax))
    {
        isAlive = false;
    }

    float2 uv = (currentPos - BoundsMin) / (BoundsMax - BoundsMin);
    float2 prevVelocity = float2(1.0f, 0.0f);
    
    if (isAlive)
    {
        prevVelocity = CurvatureField.SampleLevel(LinearSampler, uv, 0).xy * 2.0f - 1.0f;
        if (Perpendicular)
            prevVelocity = float2(-prevVelocity.y, prevVelocity.x);
        if (dot(prevVelocity, prevVelocity) > 1.01f)
        {
            isAlive = false;
        }
    }

    int2 prevGridPos = int2(-1, -1);

    for (int i = 0; i < MaxSteps; i++)
    {
        OutputBuffer[offset + i].pos = currentPos;
        OutputBuffer[offset + i].active = isAlive ? 1.0 : 0.0;
        
        if (!isAlive)
            continue;

        uv = (currentPos - BoundsMin) / (BoundsMax - BoundsMin);
        
        int2 gridPos = int2(uv.x * OccGridWidth, uv.y * OccGridHeight);
        
        if (gridPos.x != prevGridPos.x || gridPos.y != prevGridPos.y)
        {
            if (gridPos.x >= 0 && gridPos.x < OccGridWidth &&
                gridPos.y >= 0 && gridPos.y < OccGridHeight)
            {
                uint cellCount;
                InterlockedAdd(OccupancyGrid[gridPos], 1, cellCount);
            
                if (cellCount > 0)
                {
                    isAlive = false;
                    continue;
                }
            }
            prevGridPos = gridPos;
        }

        float2 newVelocity = CurvatureField.SampleLevel(LinearSampler, uv, 0).xy * 2.0f - 1.0f;
        if (Perpendicular)
            newVelocity = float2(-newVelocity.y, newVelocity.x);

        if (dot(prevVelocity, newVelocity) < 0.0f)
            newVelocity = -newVelocity;
        
        float2 lastPos = currentPos;
        float2 midPos = currentPos + newVelocity * StepSize * 0.5f;
        float2 midUV = (midPos - BoundsMin) / (BoundsMax - BoundsMin);
        float2 midVelocity = CurvatureField.SampleLevel(LinearSampler, midUV, 0).xy * 2.0f - 1.0f;
        if (Perpendicular)
            midVelocity = float2(-midVelocity.y, midVelocity.x);
        
        if (dot(prevVelocity, midVelocity) < 0.0f)
            midVelocity = -midVelocity;
        
        if (dot(midVelocity, midVelocity) > 1.01f)
        {
            isAlive = false;
            continue;
        }
        
        currentPos += midVelocity * StepSize;
        prevVelocity = midVelocity;

        if (any(currentPos < BoundsMin) || any(currentPos > BoundsMax))
        {
            currentPos = lastPos;
            isAlive = false;
        }
    }
}
