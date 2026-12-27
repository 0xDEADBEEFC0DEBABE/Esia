#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct gFxData
{
    float4 _data[1];
};

struct WgtFrame
{
    float4 gXform;
    float4 gTarget;
    float4 gDisplay;
    float4 gTime;
    float4 gLevel[6];
    float4 gText;
    float4 gConv;
};

struct WgtDraw
{
    float4 gFade;
    float4 gDrawInfo;
};

struct esia_main_out
{
    float4 _entryPointOutput_col [[user(locn0)]];
    float2 _entryPointOutput_uv [[user(locn1)]];
    float4 gl_Position [[position]];
};

vertex esia_main_out esia_main(constant WgtFrame& _51 [[buffer(0)]], constant WgtDraw& _174 [[buffer(2)]], const device gFxData& gFxData_1 [[buffer(10)]], uint gl_VertexIndex [[vertex_id]], uint gl_InstanceIndex [[instance_id]])
{
    esia_main_out out = {};
    uint _315 = gl_InstanceIndex + uint(_174.gDrawInfo.x);
    uint _370 = uint(_51.gConv.w) + (_315 * 2u);
    uint _384 = (uint(_51.gConv.w) + (_315 * 2u)) + 1u;
    bool _323 = (gl_VertexIndex & 1u) != 0u;
    bool _327 = (gl_VertexIndex & 2u) != 0u;
    float _395 = floor(gFxData_1._data[_384].z * 1.52587890625e-05);
    float _402 = floor((gFxData_1._data[_384].z - (_395 * 65536.0)) * 0.00390625);
    float2 _564;
    do
    {
        if (gFxData_1._data[_384].x >= 16777216.0)
        {
            float _456 = (gFxData_1._data[_384].x - 16777216.0) * 0.5;
            _564 = select(float2(_456 - 4097.0, 4096.0), float2(4096.0, _456), bool2(_456 <= 4096.0));
            break;
        }
        float _469 = floor(gFxData_1._data[_384].x * 0.000244140625);
        _564 = float2(gFxData_1._data[_384].x - (_469 * 4096.0), _469);
        break;
    } while(false);
    float2 _565;
    do
    {
        if (gFxData_1._data[_384].y >= 16777216.0)
        {
            float _490 = (gFxData_1._data[_384].y - 16777216.0) * 0.5;
            _565 = select(float2(_490 - 4097.0, 4096.0), float2(4096.0, _490), bool2(_490 <= 4096.0));
            break;
        }
        float _503 = floor(gFxData_1._data[_384].y * 0.000244140625);
        _565 = float2(gFxData_1._data[_384].y - (_503 * 4096.0), _503);
        break;
    } while(false);
    out.gl_Position = float4((float2(_323 ? gFxData_1._data[_370].z : gFxData_1._data[_370].x, _327 ? gFxData_1._data[_370].w : gFxData_1._data[_370].y) * _51.gXform.xy) + _51.gXform.zw, 0.0, 1.0);
    out._entryPointOutput_col = float4((gFxData_1._data[_384].z - (_395 * 65536.0)) - (_402 * 256.0), _402, _395, gFxData_1._data[_384].w) * float4(0.0039215688593685626983642578125);
    out._entryPointOutput_uv = (_564 + float2(_323 ? _565.x : 0.0, _327 ? _565.y : 0.0)) * float2(0.000244140625);
    return out;
}

