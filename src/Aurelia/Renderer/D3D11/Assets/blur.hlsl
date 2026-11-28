// Separable blur, Shader Model 5.0. ImDrawList handles compositing and masking.
Texture2D<float4> Source : register(t0);
SamplerState ClampLinear : register(s0);
cbuffer BlurConstants : register(b0)
{
    float4 TexelAndAxis; // xy = 1/texture dimensions, zw = horizontal or vertical unit axis
    float4 Weights0123;  // normalized center / distance 1, 2, 3 weights
    float4 Weights4;     // x = distance 4 weight; remaining lanes reserved
};

struct VSOutput { float4 position : SV_Position; float2 uv : TEXCOORD0; };
VSOutput FullscreenVS(uint vertexID : SV_VertexID)
{
    VSOutput output;
    output.uv = float2((vertexID << 1) & 2, vertexID & 2);
    output.position = float4(output.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return output;
}
float4 CopyPS(VSOutput input) : SV_Target { return Source.Sample(ClampLinear, input.uv); }
float4 BlurPS(VSOutput input) : SV_Target
{
    float2 stepUV = TexelAndAxis.xy * TexelAndAxis.zw;
    float4 color = Source.Sample(ClampLinear, input.uv) * Weights0123.x;
    [unroll] for (int offset = 1; offset <= 4; ++offset) {
        float weight = offset == 1 ? Weights0123.y :
                       offset == 2 ? Weights0123.z :
                       offset == 3 ? Weights0123.w : Weights4.x;
        float2 delta = stepUV * float(offset);
        color += (Source.Sample(ClampLinear, input.uv + delta) +
                  Source.Sample(ClampLinear, input.uv - delta)) * weight;
    }
    return color;
}
